"""Preview renderer: a vectorised numpy software rasteriser for judging SGDE meshes.

- Perspective camera in Unreal axes (X forward, Y right, Z up), z-buffer, back-face culling
  (front faces follow the mesh.py winding rule).
- Triangles are binned by screen-space bounding-box size and rasterised in batches: every
  candidate pixel of a batch is tested at once, the depth test is a scatter-min, and shading is
  deferred to the visible pixels only. 1-2 million triangles take seconds to tens of seconds.
- Lambert key, fill and rim lights plus a hemispheric ambient, times vertex AO (colour R);
  optional sun shadow map (orthographic depth pass with PCF) and exponential distance fog.
- Slot colours come from the blueprint (palette.py), falling back to grey. "Landform" slots
  are coloured from their vertex masks (G snow, B rock, A forest) so terrain can be judged.
- Supersampled anti-aliasing (render at ss x size, box-filter down). PNG output and a 4-view
  turntable contact sheet with labels.

CLI: sgde preview <glb> [--out PNG] [--size N] [--ss N] [--sheet]
"""
import math
import time
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

from . import palette
from .mesh import merge

LANDFORM_SLOTS = ("Landform",)


# ------------------------------------------------------------------------------------- camera

class Camera:
    def __init__(self, position, target, fov_deg=40.0, up=(0.0, 0.0, 1.0), near=1.0):
        self.position = np.asarray(position, np.float64)
        f = np.asarray(target, np.float64) - self.position
        self.forward = f / np.linalg.norm(f)
        up = np.asarray(up, np.float64)
        r = np.cross(up, self.forward)  # Z x X = +Y: right
        if np.linalg.norm(r) < 1e-9:
            r = np.cross(np.array([1.0, 0.0, 0.0]), self.forward)
        self.right = r / np.linalg.norm(r)
        self.up = np.cross(self.forward, self.right)
        self.fov = math.radians(fov_deg)
        self.near = near

    @classmethod
    def orbit(cls, center, distance, yaw_deg, pitch_deg, fov_deg=35.0):
        """Camera at a bearing yaw (0 = on +X, looking back towards -X: the asset's front) and
        elevation pitch, looking at center."""
        yaw, pitch = math.radians(yaw_deg), math.radians(pitch_deg)
        offset = np.array([math.cos(yaw) * math.cos(pitch), math.sin(yaw) * math.cos(pitch), math.sin(pitch)])
        c = np.asarray(center, np.float64)
        return cls(c + offset * distance, c, fov_deg, near=distance * 0.01)

    @classmethod
    def look(cls, position, bearing_deg, pitch_deg=0.0, fov_deg=60.0, near=10.0):
        """Camera at position looking along a bearing (0 = +X, 90 = +Y) and pitch."""
        b, p = math.radians(bearing_deg), math.radians(pitch_deg)
        d = np.array([math.cos(b) * math.cos(p), math.sin(b) * math.cos(p), math.sin(p)])
        return cls(position, np.asarray(position, np.float64) + d * 1000.0, fov_deg, near=near)


def frame_bounds(lo, hi, yaw_deg, pitch_deg, fov_deg=30.0, margin=1.15):
    """An orbit camera that frames the bounding sphere of (lo, hi)."""
    lo, hi = np.asarray(lo), np.asarray(hi)
    center = (lo + hi) / 2.0
    radius = max(np.linalg.norm(hi - lo) / 2.0, 1.0)
    distance = radius * margin / math.sin(math.radians(fov_deg) / 2.0)
    return Camera.orbit(center, distance, yaw_deg, pitch_deg, fov_deg)


# --------------------------------------------------------------------------------- rasteriser

_BUCKETS = (1, 4, 16, 64, 256, 1024, 4096, 16384)


def rasterize(sx, sy, depth, faces, width, height, perspective=True, chunk=3_000_000, depth_only=False):
    """Z-buffer rasterisation of screen-space triangles.

    sx, sy: pixel coordinates per vertex (x right, y down; pixel centres at +0.5).
    depth:  view depth per vertex (> 0). With perspective=True 1/depth is interpolated.
    Returns (triangle index per pixel (-1 = empty), depth buffer), both (height * width,)."""
    zbuf = np.full(width * height, np.inf, np.float32)
    tbuf = None if depth_only else np.full(width * height, -1, np.int64)
    if not len(faces):
        return tbuf, zbuf
    f = faces
    ax, ay = sx[f[:, 0]], sy[f[:, 0]]
    bx, by = sx[f[:, 1]], sy[f[:, 1]]
    cx, cy = sx[f[:, 2]], sy[f[:, 2]]
    xmin = np.maximum(np.ceil(np.minimum(np.minimum(ax, bx), cx) - 0.5), 0).astype(np.int64)
    xmax = np.minimum(np.floor(np.maximum(np.maximum(ax, bx), cx) - 0.5), width - 1).astype(np.int64)
    ymin = np.maximum(np.ceil(np.minimum(np.minimum(ay, by), cy) - 0.5), 0).astype(np.int64)
    ymax = np.minimum(np.floor(np.maximum(np.maximum(ay, by), cy) - 0.5), height - 1).astype(np.int64)
    w = xmax - xmin + 1
    h = ymax - ymin + 1
    count = np.where((w > 0) & (h > 0), w * h, 0)
    area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)
    keep = (count > 0) & (np.abs(area) > 1e-12)
    za, zb, zc = depth[f[:, 0]], depth[f[:, 1]], depth[f[:, 2]]
    if perspective:
        za, zb, zc = 1.0 / za, 1.0 / zb, 1.0 / zc

    def process(tris, kmax):
        if not len(tris):
            return
        per = max(1, chunk // kmax)
        for s in range(0, len(tris), per):
            t = tris[s:s + per]
            j = np.arange(kmax)
            tw = w[t][:, None]
            valid = j[None, :] < count[t][:, None]
            px = xmin[t][:, None] + j[None, :] % tw
            py = ymin[t][:, None] + j[None, :] // tw
            pxf = px + 0.5
            pyf = py + 0.5
            inv = 1.0 / area[t][:, None]
            w0 = ((bx[t][:, None] - pxf) * (cy[t][:, None] - pyf) - (by[t][:, None] - pyf) * (cx[t][:, None] - pxf)) * inv
            w1 = ((cx[t][:, None] - pxf) * (ay[t][:, None] - pyf) - (cy[t][:, None] - pyf) * (ax[t][:, None] - pxf)) * inv
            w2 = 1.0 - w0 - w1
            inside = valid & (w0 >= -1e-7) & (w1 >= -1e-7) & (w2 >= -1e-7)
            if not inside.any():
                continue
            z = w0 * za[t][:, None] + w1 * zb[t][:, None] + w2 * zc[t][:, None]
            if perspective:
                z = 1.0 / np.maximum(z, 1e-30)
            pix = (py * width + px)[inside]
            zz = z[inside].astype(np.float32)
            np.minimum.at(zbuf, pix, zz)
            if tbuf is not None:
                tri = np.broadcast_to(t[:, None], inside.shape)[inside]
                win = zz <= zbuf[pix]
                tbuf[pix[win]] = tri[win]

    idx = np.nonzero(keep)[0]
    lower = 0
    for kmax in _BUCKETS:
        sel = idx[(count[idx] > lower) & (count[idx] <= kmax)]
        process(sel, kmax)
        lower = kmax
    # Huge triangles: one at a time, in row bands.
    for t in idx[count[idx] > _BUCKETS[-1]]:
        rows_per = max(1, chunk // max(int(w[t]), 1))
        y0, y1 = int(ymin[t]), int(ymax[t])
        for ys in range(y0, y1 + 1, rows_per):
            ye = min(y1, ys + rows_per - 1)
            px, py = np.meshgrid(np.arange(xmin[t], xmax[t] + 1), np.arange(ys, ye + 1))
            px = px.reshape(-1)
            py = py.reshape(-1)
            pxf, pyf = px + 0.5, py + 0.5
            w0 = ((bx[t] - pxf) * (cy[t] - pyf) - (by[t] - pyf) * (cx[t] - pxf)) / area[t]
            w1 = ((cx[t] - pxf) * (ay[t] - pyf) - (cy[t] - pyf) * (ax[t] - pxf)) / area[t]
            w2 = 1.0 - w0 - w1
            inside = (w0 >= -1e-7) & (w1 >= -1e-7) & (w2 >= -1e-7)
            z = w0 * za[t] + w1 * zb[t] + w2 * zc[t]
            if perspective:
                z = 1.0 / np.maximum(z, 1e-30)
            pix = (py * width + px)[inside]
            zz = z[inside].astype(np.float32)
            np.minimum.at(zbuf, pix, zz)
            if tbuf is not None:
                win = zz <= zbuf[pix]
                tbuf[pix[win]] = t
    return tbuf, zbuf


# ---------------------------------------------------------------------------------- lighting

class Lighting:
    """Lights as (direction towards the light, linear colour x intensity)."""

    def __init__(self, key, fill, rim, sky, ground, exposure=1.0, camera_relative=True):
        self.key, self.fill, self.rim = key, fill, rim
        self.sky, self.ground = np.asarray(sky), np.asarray(ground)
        self.exposure = exposure
        self.camera_relative = camera_relative

    @classmethod
    def studio(cls):
        """Three-point studio lighting relative to the camera, so every view is lit alike.
        Directions are (towards the camera, right, up): key from the upper left on the camera
        side, a cool fill from the right, a rim from behind."""
        return cls(key=((0.55, -0.6, 0.75), (1.55, 1.45, 1.3)),
                   fill=((0.45, 0.85, 0.05), (0.2, 0.24, 0.32)),
                   rim=((-0.85, 0.3, 0.45), (0.6, 0.64, 0.7)),
                   sky=(0.2, 0.23, 0.29), ground=(0.07, 0.065, 0.06), exposure=1.0)

    @classmethod
    def outdoor(cls, sun_bearing_deg=200.0, sun_elevation_deg=24.0):
        """A world-space sun (bearing 0 = +X) with a blue sky dome, for landscapes."""
        b, e = math.radians(sun_bearing_deg), math.radians(sun_elevation_deg)
        sun = (math.cos(b) * math.cos(e), math.sin(b) * math.cos(e), math.sin(e))
        return cls(key=(sun, (2.3, 2.15, 1.95)), fill=((-sun[0], -sun[1], 0.35), (0.08, 0.1, 0.13)),
                   rim=((0.0, 0.0, 1.0), (0.0, 0.0, 0.0)),
                   sky=(0.3, 0.37, 0.5), ground=(0.10, 0.09, 0.07), exposure=0.8, camera_relative=False)

    def world_dirs(self, camera):
        out = []
        for direction, color in (self.key, self.fill, self.rim):
            d = np.asarray(direction, np.float64)
            if self.camera_relative:
                d = d[0] * (-camera.forward) + d[1] * camera.right + d[2] * camera.up
            d = d / np.linalg.norm(d)
            out.append((d, np.asarray(color, np.float64)))
        return out


def _clip_near(mesh, camera):
    """Clip triangles that cross the near plane (instead of dropping them), so ground running
    under the camera still renders. Returns the mesh unchanged when nothing crosses."""
    depth = (mesh.positions - camera.position) @ camera.forward - camera.near * 1.01
    f = mesh.faces
    behind = depth[f] < 0
    count = behind.sum(axis=1)
    crossing = (count == 1) | (count == 2)
    if not crossing.any():
        return mesh
    from .mesh import Mesh
    attrs = [mesh.positions, mesh.normals, mesh.uvs, mesh.colors]
    new_attrs = [[] for _ in attrs]
    new_faces, new_slots = [], []
    base = mesh.n_vertices
    nv = 0
    for t in np.nonzero(crossing)[0]:
        idx = f[t]
        d = depth[idx]
        poly = []
        for k in range(3):
            a, b = idx[k], idx[(k + 1) % 3]
            da, db = d[k], d[(k + 1) % 3]
            if da >= 0:
                poly.append(("v", a))
            if (da >= 0) != (db >= 0):
                s = da / (da - db)
                poly.append(("e", a, b, s))
        ids = []
        for item in poly:
            if item[0] == "v":
                ids.append(item[1])
            else:
                _, a, b, s = item
                for store, arr in zip(new_attrs, attrs):
                    store.append(arr[a] * (1 - s) + arr[b] * s)
                ids.append(base + nv)
                nv += 1
        for k in range(1, len(ids) - 1):
            new_faces.append([ids[0], ids[k], ids[k + 1]])
            new_slots.append(mesh.face_slots[t])
    keep = ~crossing
    return Mesh(np.concatenate([mesh.positions, np.array(new_attrs[0]).reshape(-1, 3)]),
                np.concatenate([f[keep], np.array(new_faces, np.int64).reshape(-1, 3)]),
                np.concatenate([mesh.normals, np.array(new_attrs[1]).reshape(-1, 3)]),
                np.concatenate([mesh.uvs, np.array(new_attrs[2]).reshape(-1, 2)]),
                np.concatenate([mesh.colors, np.array(new_attrs[3]).reshape(-1, 4)]),
                np.concatenate([mesh.face_slots[keep], np.array(new_slots, np.int32)]), mesh.slot_names)


def _srgb(linear):
    x = np.clip(linear, 0.0, 1.0)
    return np.where(x <= 0.0031308, 12.92 * x, 1.055 * np.power(x, 1.0 / 2.4) - 0.055)


def _tonemap(x, exposure):
    x = x * exposure
    # A gentle filmic curve (ACES fit, Narkowicz).
    a, b, c, d, e = 2.51, 0.03, 2.43, 0.59, 0.14
    return np.clip((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0)


# -------------------------------------------------------------------------------------- render

def _slot_albedo(mesh, slot_overrides=None):
    colors = []
    for name in mesh.slot_names:
        if slot_overrides and name in slot_overrides:
            colors.append(slot_overrides[name])
        else:
            colors.append(palette.family(name)["base_color"])
    return np.asarray(colors, np.float64)


def _landform_albedo(vc, z_cm, altitude_offset_m):
    grass = np.asarray(palette.landform_layer("Grass"))
    rock = np.asarray(palette.landform_layer("Rock"))
    snow = np.asarray(palette.landform_layer("Snow"))
    spruce = np.asarray(palette.landform_layer("Forest"))
    autumn = np.asarray(palette.landform_layer("Forest_Autumn"))
    larch = np.asarray(palette.landform_layer("Forest_Larch"))
    # Autumn crowns are muted towards their grey at landscape distances (nothing saturated).
    def mute(c, amount):
        grey = float(np.dot(c, (0.2126, 0.7152, 0.0722)))
        return c * (1.0 - amount) + grey * amount
    autumn = mute(autumn, 0.7) * 0.85 + spruce * 0.15
    larch = mute(larch, 0.65)
    asl = z_cm / 100.0 + altitude_offset_m
    # Forest belts by altitude: deciduous below ~900 m, spruce/fir to ~1,500 m, larch to the treeline.
    t1 = np.clip((asl - 800.0) / 200.0, 0, 1)[:, None]
    t2 = np.clip((asl - 1450.0) / 150.0, 0, 1)[:, None]
    forest = autumn * (1 - t1) + spruce * t1
    forest = forest * (1 - t2) + (0.6 * larch + 0.4 * spruce) * t2
    g, b, a = vc[:, 1:2], vc[:, 2:3], vc[:, 3:4]
    col = grass[None, :] * (1 - b) + rock[None, :] * b
    col = col * (1 - a) + forest * a
    return col * (1 - g) + snow[None, :] * g


def render(meshes, camera, width=800, height=800, ss=2, lighting=None, background=((0.055, 0.058, 0.066), (0.13, 0.135, 0.15)),
           fog=None, shadows=False, shadow_resolution=4096, slot_colors=None, altitude_offset_m=0.0, channel=None,
           verbose=False):
    """Render one or more meshes to an RGB uint8 image (height, width, 3).

    fog: None or {"color": (r, g, b) linear, "distance": cm (e-folding), "height_falloff": per cm}.
    background: (top colour, horizon colour), linear.
    shadows: True builds a sun shadow map for this view; a ShadowMap reuses one across views.
    channel: 0-3 shows one vertex-colour channel as grey albedo (mask debugging)."""
    t_start = time.time()
    mesh = merge(meshes) if isinstance(meshes, (list, tuple)) else meshes
    mesh = _clip_near(mesh, camera)
    lighting = lighting or Lighting.studio()
    W, H = width * ss, height * ss
    p = mesh.positions
    rel = p - camera.position
    xc = rel @ camera.right
    yc = rel @ camera.up
    zc = rel @ camera.forward
    fpx = (W / 2.0) / math.tan(camera.fov / 2.0)
    zsafe = np.where(zc > camera.near, zc, camera.near)
    sx = (W / 2.0 + xc / zsafe * fpx).astype(np.float64)
    sy = (H / 2.0 - yc / zsafe * fpx).astype(np.float64)
    f = mesh.faces
    a = p[f[:, 0]]
    fn = np.cross(p[f[:, 1]] - a, p[f[:, 2]] - a)
    front = np.einsum("ij,ij->i", fn, camera.position - a) > 0
    in_front = (zc[f] > camera.near).all(axis=1)
    on_screen = ~(((sx[f] < 0).all(1)) | ((sx[f] >= W).all(1)) | ((sy[f] < 0).all(1)) | ((sy[f] >= H).all(1)))
    visible = np.nonzero(front & in_front & on_screen)[0]
    tbuf, zbuf = rasterize(sx, sy, zc, f[visible], W, H, perspective=True)
    t_raster = time.time()

    # Background gradient.
    top, horizon = (np.asarray(c, np.float64) for c in background)
    # Sky gradient by the elevation of the view ray through each row (centre column).
    ray_up = (H / 2.0 - (np.arange(H) + 0.5)) / fpx
    ray_z = camera.forward[2] + ray_up * camera.up[2]
    elevation = ray_z / np.sqrt(1.0 + ray_up * ray_up)
    tsky = np.clip(elevation * 3.0, 0.0, 1.0)[:, None]
    bg = horizon[None, :] * (1 - tsky) + top[None, :] * tsky
    image = np.broadcast_to(bg[:, None, :], (H, W, 3)).reshape(-1, 3).copy()

    covered = np.nonzero(tbuf >= 0)[0]
    if len(covered):
        tri = visible[tbuf[covered]]
        corners = f[tri]
        px = (covered % W) + 0.5
        py = (covered // W) + 0.5
        X = sx[corners]
        Y = sy[corners]
        ar = (X[:, 1] - X[:, 0]) * (Y[:, 2] - Y[:, 0]) - (Y[:, 1] - Y[:, 0]) * (X[:, 2] - X[:, 0])
        w0 = ((X[:, 1] - px) * (Y[:, 2] - py) - (Y[:, 1] - py) * (X[:, 2] - px)) / ar
        w1 = ((X[:, 2] - px) * (Y[:, 0] - py) - (Y[:, 2] - py) * (X[:, 0] - px)) / ar
        w2 = 1.0 - w0 - w1
        Z = zc[corners]
        bw = np.stack([w0 / Z[:, 0], w1 / Z[:, 1], w2 / Z[:, 2]], 1)
        bw /= bw.sum(axis=1, keepdims=True)
        normal = np.einsum("pk,pkj->pj", bw, mesh.normals[corners])
        normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-12)
        vcol = np.einsum("pk,pkj->pj", bw, mesh.colors[corners])
        world = np.einsum("pk,pkj->pj", bw, p[corners])
        slots = mesh.face_slots[tri]
        albedo = _slot_albedo(mesh, slot_colors)[slots]
        land = np.isin(np.array(mesh.slot_names)[slots], LANDFORM_SLOTS)
        if land.any():
            albedo[land] = _landform_albedo(vcol[land], world[land, 2], altitude_offset_m)
        ao = vcol[:, 0:1]
        if channel is not None:
            albedo = np.repeat(vcol[:, channel:channel + 1], 3, axis=1) * 0.8
            ao = np.ones_like(ao)
        dirs = lighting.world_dirs(camera)
        light = np.zeros_like(albedo)
        shadow = np.ones(len(covered))
        if isinstance(shadows, ShadowMap):
            shadow = shadows.lit(world, normal)
        elif shadows:
            shadow = ShadowMap(mesh, dirs[0][0], shadow_resolution, fit_points=world).lit(world, normal)
        for i, (d, col) in enumerate(dirs):
            ndl = np.clip(normal @ d, 0.0, 1.0)
            if i == 0:
                ndl = ndl * shadow
            light += ndl[:, None] * col[None, :]
        hemi = 0.5 + 0.5 * normal[:, 2:3]
        ambient = lighting.ground[None, :] * (1 - hemi) + lighting.sky[None, :] * hemi
        light += ambient * (0.35 + 0.65 * ao)
        color = albedo * light * (0.55 + 0.45 * ao)
        if fog:
            dist = np.linalg.norm(world - camera.position, axis=1)
            height_term = 1.0
            if fog.get("height_falloff"):
                height_term = np.exp(-np.maximum(world[:, 2] - camera.position[2], 0.0) * fog["height_falloff"])
            amount = (1.0 - np.exp(-dist / fog["distance"])) * height_term
            amount = np.clip(amount, 0.0, fog.get("max", 0.97))[:, None]
            color = color * (1 - amount) + np.asarray(fog["color"])[None, :] * amount
        image[covered] = color
    out = _srgb(_tonemap(image, lighting.exposure)).reshape(H, W, 3)
    if ss > 1:
        out = out.reshape(height, ss, width, ss, 3).mean(axis=(1, 3))
    if verbose:
        print(f"  render {len(visible)}/{len(f)} triangles, raster {t_raster - t_start:.1f}s, total {time.time() - t_start:.1f}s")
    return (np.clip(out, 0, 1) * 255.0 + 0.5).astype(np.uint8)


class ShadowMap:
    """An orthographic depth map of a mesh seen from the sun. Build it once and pass it to
    several render() calls (render(shadows=True) builds one fitted to its own view)."""

    def __init__(self, mesh, sun, resolution=4096, fit_points=None):
        sun = np.asarray(sun, np.float64)
        self.sun = sun / np.linalg.norm(sun)
        self.lf = -self.sun
        helper = np.array([0.0, 0.0, 1.0]) if abs(self.lf[2]) < 0.95 else np.array([1.0, 0.0, 0.0])
        self.lr = np.cross(helper, self.lf)
        self.lr /= np.linalg.norm(self.lr)
        self.lu = np.cross(self.lf, self.lr)
        p = mesh.positions
        u, v, d = p @ self.lr, p @ self.lu, p @ self.lf
        fit = p if fit_points is None else fit_points
        fu, fv = fit @ self.lr, fit @ self.lu
        u0, u1 = np.percentile(fu, 0.05), np.percentile(fu, 99.95)
        v0, v1 = np.percentile(fv, 0.05), np.percentile(fv, 99.95)
        pad_u, pad_v = (u1 - u0) * 0.02 + 1.0, (v1 - v0) * 0.02 + 1.0
        self.u0, self.v1 = u0 - pad_u, v1 + pad_v
        self.texel = max(u1 - u0 + 2 * pad_u, v1 - v0 + 2 * pad_v) / resolution
        self.resolution = resolution
        self.d0 = float(d.min()) - 1.0
        sx = (u - self.u0) / self.texel
        sy = (self.v1 - v) / self.texel
        f = mesh.faces
        a = p[f[:, 0]]
        fn = np.cross(p[f[:, 1]] - a, p[f[:, 2]] - a) @ self.lf
        ok = np.abs(fn) > 1e-12
        faces = np.where((fn[ok] > 0)[:, None], f[ok][:, ::-1], f[ok])
        _, zbuf = rasterize(sx, sy, d - self.d0, faces, resolution, resolution, perspective=False, depth_only=True)
        self.zmap = zbuf.reshape(resolution, resolution)

    def lit(self, world, normal):
        """0..1 per point (1 = lit): 3x3 PCF with a slope-scaled bias."""
        r = self.resolution
        qu = (world @ self.lr - self.u0) / self.texel - 0.5
        qv = (self.v1 - world @ self.lu) / self.texel - 0.5
        qd = world @ self.lf - self.d0
        ndl = np.clip(normal @ self.sun, 0.05, 1.0)
        slope = np.sqrt(np.clip(1.0 - ndl * ndl, 0.0, 1.0)) / ndl
        bias = self.texel * (1.5 + 2.0 * np.minimum(slope, 8.0))
        lit = np.zeros(len(world))
        for du in (-1, 0, 1):
            for dv in (-1, 0, 1):
                iu = np.clip(np.round(qu + du).astype(np.int64), 0, r - 1)
                iv = np.clip(np.round(qv + dv).astype(np.int64), 0, r - 1)
                lit += (qd - bias <= self.zmap[iv, iu]).astype(np.float64)
        return lit / 9.0


# ------------------------------------------------------------------------------ sheets & io

def _font(size):
    try:
        return ImageFont.load_default(size=size)
    except TypeError:
        return ImageFont.load_default()


def channel_sheet(mesh, title, size=384, ss=2, yaw=35.0, pitch=25.0):
    """The four vertex-colour channels side by side (R AO, G wear, B and A per kind)."""
    lo, hi = mesh.bounds()
    cam = frame_bounds(lo, hi, yaw, pitch)
    sheet = Image.new("RGB", (size * 4, size + 28), (20, 21, 24))
    for i, label in enumerate(("R (AO)", "G (wear)", "B", "A")):
        tile = Image.fromarray(render(mesh, cam, size, size, ss, channel=i))
        ImageDraw.Draw(tile).text((8, 6), label, fill=(240, 200, 120), font=_font(16))
        sheet.paste(tile, (i * size, 28))
    ImageDraw.Draw(sheet).text((8, 6), title + " - vertex colour channels", fill=(235, 235, 235), font=_font(16))
    return sheet


def contact_sheet(mesh, title, size=512, ss=2, views=None, lighting=None):
    """Four labelled turntable views (front, right, back, three-quarter from above) in a 2x2 sheet."""
    lo, hi = mesh.bounds()
    views = views or [("Front (+X)", 0.0, 8.0), ("Right (+Y)", 90.0, 8.0), ("Back (-X)", 180.0, 8.0), ("3/4 above", 35.0, 38.0)]
    tiles = []
    for label, yaw, pitch in views:
        cam = frame_bounds(lo, hi, yaw, pitch)
        img = Image.fromarray(render(mesh, cam, size, size, ss, lighting=lighting))
        draw = ImageDraw.Draw(img)
        draw.text((10, 8), label, fill=(225, 225, 225), font=_font(max(12, size // 28)))
        tiles.append(img)
    header = max(28, size // 14)
    sheet = Image.new("RGB", (size * 2, size * 2 + header), (20, 21, 24))
    for i, tile in enumerate(tiles):
        sheet.paste(tile, ((i % 2) * size, header + (i // 2) * size))
    draw = ImageDraw.Draw(sheet)
    stats = mesh.stats()
    dims = np.asarray(stats["bounds_max_cm"]) - np.asarray(stats["bounds_min_cm"])
    text = f"{title}   {stats['triangles']:,} tris   {dims[0]:.0f} x {dims[1]:.0f} x {dims[2]:.0f} cm   slots: {', '.join(mesh.slot_names)}"
    draw.text((10, 6), text, fill=(235, 235, 235), font=_font(max(12, header // 2)))
    return sheet


def save_png(array_or_image, path):
    img = array_or_image if isinstance(array_or_image, Image.Image) else Image.fromarray(array_or_image)
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    img.save(path, optimize=True)
    return path


# ---------------------------------------------------------------------------------------- CLI

def register(subparsers):
    parser = subparsers.add_parser("preview", help="render a .glb to PNG (single view or 4-view contact sheet)")
    parser.add_argument("glb", help="a .glb written by sgde build")
    parser.add_argument("--out", help="output PNG (default: next to the .glb)")
    parser.add_argument("--size", type=int, default=768, help="image size in pixels (per tile for --sheet)")
    parser.add_argument("--ss", type=int, default=2, help="supersampling factor")
    parser.add_argument("--sheet", action="store_true", help="4-view turntable contact sheet")
    parser.add_argument("--yaw", type=float, default=35.0, help="camera bearing for a single view (0 = front, +X)")
    parser.add_argument("--pitch", type=float, default=20.0, help="camera elevation for a single view")
    parser.set_defaults(func=_cli)


def _cli(args):
    from .gltf import read_glb
    path = Path(args.glb)
    mesh, info = read_glb(path)
    title = info.get("name") or path.stem
    t = time.time()
    if args.sheet:
        out = Path(args.out) if args.out else path.with_name(path.stem + "_sheet.png")
        save_png(contact_sheet(mesh, title, args.size, args.ss), out)
    else:
        out = Path(args.out) if args.out else path.with_suffix(".png")
        lo, hi = mesh.bounds()
        save_png(render(mesh, frame_bounds(lo, hi, args.yaw, args.pitch), args.size, args.size, args.ss), out)
    print(f"{out} ({mesh.n_faces:,} triangles, {time.time() - t:.1f}s)")
    return 0
