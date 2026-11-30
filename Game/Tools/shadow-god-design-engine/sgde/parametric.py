"""Parametric modelling: lofts, lathes, sweeps, bevelled extrusions, rounded boxes and plank layouts.

All sizes are centimetres in Unreal axes (X forward, Y right, Z up); UVs are centimetres.
Every builder returns a Mesh with normals, UVs and the default vertex colour, faces wound by
the mesh.py rule (outward = (b - a) x (c - a)).

Profiles are 2D point lists in a section's (u, v) plane. Along a path the section frame is
(T, N, B) with N x B = T: u runs along N ("right" of the path) and v along B ("up"), so a
profile drawn counter-clockwise in (u, v) faces outward.
"""
import math

import numpy as np

from .mesh import Mesh, merge, smoothstep


# --------------------------------------------------------------------------------- profiles

class Profile:
    """A 2D polyline in a section plane; closed profiles join the last point to the first."""

    def __init__(self, points, closed=True):
        self.points = np.asarray(points, np.float64).reshape(-1, 2)
        self.closed = bool(closed)
        if self.closed and len(self.points) > 2 and signed_area(self.points) < 0:
            self.points = self.points[::-1].copy()

    def __len__(self):
        return len(self.points)

    def scaled(self, sx, sy=None):
        return Profile(self.points * np.array([sx, sx if sy is None else sy]), self.closed)

    def resampled(self, count):
        return Profile(resample_polyline(self.points, count, self.closed), self.closed)


def signed_area(points):
    x, y = points[:, 0], points[:, 1]
    return 0.5 * float(np.sum(x * np.roll(y, -1) - np.roll(x, -1) * y))


def superellipse(a, b, exponent=2.0, count=32):
    """|u/a|^n + |v/b|^n = 1, counter-clockwise; n = 2 is an ellipse, larger n squarer."""
    t = np.linspace(0.0, 2.0 * np.pi, count, endpoint=False)
    c, s = np.cos(t), np.sin(t)
    e = 2.0 / exponent
    return Profile(np.stack([a * np.sign(c) * np.abs(c) ** e, b * np.sign(s) * np.abs(s) ** e], axis=1), True)


def circle(radius, count=24):
    return superellipse(radius, radius, 2.0, count)


def rounded_rect(width, height, radius, corner_segments=4):
    """Rectangle centred on the origin with rounded corners (radius 0 gives sharp corners)."""
    w, h = width / 2.0, height / 2.0
    r = min(radius, w, h)
    if r <= 0:
        return Profile([[w, -h], [w, h], [-w, h], [-w, -h]], True)
    pts = []
    for cx, cy, a0 in ((w - r, -h + r, -90.0), (w - r, h - r, 0.0), (-w + r, h - r, 90.0), (-w + r, -h + r, 180.0)):
        for i in range(corner_segments + 1):
            a = math.radians(a0 + 90.0 * i / corner_segments)
            pts.append([cx + r * math.cos(a), cy + r * math.sin(a)])
    return Profile(pts, True)


def resample_polyline(points, count, closed=False):
    """count points evenly spaced by arc length."""
    p = np.asarray(points, np.float64)
    if closed:
        p = np.vstack([p, p[:1]])
    seg = np.linalg.norm(np.diff(p, axis=0), axis=1)
    s = np.concatenate([[0.0], np.cumsum(seg)])
    targets = np.linspace(0.0, s[-1], count, endpoint=not closed)
    return np.stack([np.interp(targets, s, p[:, k]) for k in range(p.shape[1])], axis=1)


def catmull_rom(points, samples=8, alpha=0.5, closed=False):
    """Centripetal Catmull-Rom spline through points (any dimension), samples per segment."""
    p = np.asarray(points, np.float64)
    if len(p) < 2:
        return p.copy()
    if closed:
        ext = np.vstack([p[-1:], p, p[:2]])
    else:
        ext = np.vstack([2 * p[0] - p[1], p, 2 * p[-1] - p[-2]])
    out = []
    segments = len(p) if closed else len(p) - 1
    for i in range(segments):
        p0, p1, p2, p3 = ext[i], ext[i + 1], ext[i + 2], ext[i + 3]
        t0 = 0.0
        t1 = t0 + max(np.linalg.norm(p1 - p0), 1e-9) ** alpha
        t2 = t1 + max(np.linalg.norm(p2 - p1), 1e-9) ** alpha
        t3 = t2 + max(np.linalg.norm(p3 - p2), 1e-9) ** alpha
        last = (i == segments - 1) and not closed
        t = np.linspace(t1, t2, samples + 1 if last else samples, endpoint=last)[:, None]
        a1 = (t1 - t) / (t1 - t0) * p0 + (t - t0) / (t1 - t0) * p1
        a2 = (t2 - t) / (t2 - t1) * p1 + (t - t1) / (t2 - t1) * p2
        a3 = (t3 - t) / (t3 - t2) * p2 + (t - t2) / (t3 - t2) * p3
        b1 = (t2 - t) / (t2 - t0) * a1 + (t - t0) / (t2 - t0) * a2
        b2 = (t3 - t) / (t3 - t1) * a2 + (t - t1) / (t3 - t1) * a3
        out.append((t2 - t) / (t2 - t1) * b1 + (t - t1) / (t2 - t1) * b2)
    return np.vstack(out)


def triangulate_polygon(points):
    """Ear clipping of a simple polygon (K, 2); returns (M, 3) indices wound counter-clockwise."""
    pts = np.asarray(points, np.float64)
    n = len(pts)
    if n < 3:
        return np.zeros((0, 3), np.int64)
    idx = list(range(n))
    if signed_area(pts) < 0:
        idx.reverse()
    tris = []

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])

    guard = 0
    while len(idx) > 3 and guard < 10 * n * n:
        guard += 1
        m = len(idx)
        clipped = False
        for k in range(m):
            i0, i1, i2 = idx[(k - 1) % m], idx[k], idx[(k + 1) % m]
            a, b, c = pts[i0], pts[i1], pts[i2]
            if cross(a, b, c) <= 1e-12:
                continue
            inside = False
            for j in idx:
                if j in (i0, i1, i2):
                    continue
                p = pts[j]
                if cross(a, b, p) >= 0 and cross(b, c, p) >= 0 and cross(c, a, p) >= 0:
                    inside = True
                    break
            if inside:
                continue
            tris.append((i0, i1, i2))
            idx.pop(k)
            clipped = True
            break
        if not clipped:
            break
    if len(idx) == 3:
        tris.append(tuple(idx))
    return np.asarray(tris, np.int64).reshape(-1, 3)


def offset_polygon(points, distance):
    """Miter offset of a counter-clockwise polygon; positive distance moves inward."""
    p = np.asarray(points, np.float64)
    prev = np.roll(p, 1, axis=0)
    nxt = np.roll(p, -1, axis=0)
    e1 = p - prev
    e2 = nxt - p
    e1 /= np.maximum(np.linalg.norm(e1, axis=1, keepdims=True), 1e-12)
    e2 /= np.maximum(np.linalg.norm(e2, axis=1, keepdims=True), 1e-12)
    # Inward normals of a CCW polygon: rotate the edge direction by +90 degrees.
    n1 = np.stack([-e1[:, 1], e1[:, 0]], axis=1)
    n2 = np.stack([-e2[:, 1], e2[:, 0]], axis=1)
    bis = n1 + n2
    bis /= np.maximum(np.linalg.norm(bis, axis=1, keepdims=True), 1e-12)
    cos_half = np.einsum("ij,ij->i", bis, n1)
    scale = distance / np.maximum(cos_half, 0.25)
    return p + bis * scale[:, None]


# ----------------------------------------------------------------------------------- frames

def path_frames(path, up=(0.0, 0.0, 1.0), closed=False):
    """Rotation-minimising frames (double reflection, Wang et al. 2008) along a polyline.
    Returns T, N, B (each (P, 3)) with N x B = T and B as close to `up` as the path allows."""
    x = np.asarray(path, np.float64)
    count = len(x)
    if closed:
        t = np.roll(x, -1, axis=0) - np.roll(x, 1, axis=0)
    else:
        t = np.gradient(x, axis=0)
    t /= np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-12)
    up = np.asarray(up, np.float64)
    b0 = up - np.dot(up, t[0]) * t[0]
    if np.linalg.norm(b0) < 1e-6:
        alt = np.array([1.0, 0.0, 0.0]) if abs(t[0][0]) < 0.9 else np.array([0.0, 1.0, 0.0])
        b0 = alt - np.dot(alt, t[0]) * t[0]
    b0 /= np.linalg.norm(b0)
    n = np.zeros_like(x)
    n[0] = np.cross(b0, t[0])
    for i in range(count - 1):
        v1 = x[i + 1] - x[i]
        c1 = np.dot(v1, v1)
        if c1 < 1e-18:
            n[i + 1] = n[i]
            continue
        r_l = n[i] - (2.0 / c1) * np.dot(v1, n[i]) * v1
        t_l = t[i] - (2.0 / c1) * np.dot(v1, t[i]) * v1
        v2 = t[i + 1] - t_l
        c2 = np.dot(v2, v2)
        n[i + 1] = r_l if c2 < 1e-18 else r_l - (2.0 / c2) * np.dot(v2, r_l) * v2
    if closed and count > 2:
        # Spread the closing twist evenly so the ring joins without a seam.
        v1 = x[0] - x[-1]
        c1 = max(np.dot(v1, v1), 1e-18)
        r_l = n[-1] - (2.0 / c1) * np.dot(v1, n[-1]) * v1
        t_l = t[-1] - (2.0 / c1) * np.dot(v1, t[-1]) * v1
        v2 = t[0] - t_l
        c2 = np.dot(v2, v2)
        n_end = r_l if c2 < 1e-18 else r_l - (2.0 / c2) * np.dot(v2, r_l) * v2
        angle = math.atan2(np.dot(np.cross(n_end, n[0]), t[0]), np.dot(n_end, n[0]))
        for i in range(count):
            a = angle * i / count
            ca, sa = math.cos(a), math.sin(a)
            b_i = np.cross(t[i], n[i])
            n[i] = ca * n[i] + sa * b_i
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    b = np.cross(t, n)
    return t, n, b


# ------------------------------------------------------------------------------------- loft

def _grid_faces(rows, cols, wrap_cols=False):
    """Quads between consecutive rows of a (rows x cols) vertex grid. A quad (i, k) uses vertex
    (i, k), (i, k+1), (i+1, k) and (i+1, k+1); triangles (i,k)-(i,k+1)-(i+1,k) and
    (i,k+1)-(i+1,k+1)-(i+1,k) face along (dk) x (di)."""
    ncols = cols if wrap_cols else cols - 1
    i, k = np.meshgrid(np.arange(rows - 1), np.arange(ncols), indexing="ij")
    i = i.reshape(-1)
    k = k.reshape(-1)
    k1 = (k + 1) % cols
    a = i * cols + k
    b = i * cols + k1
    c = (i + 1) * cols + k
    d = (i + 1) * cols + k1
    return np.concatenate([np.stack([a, b, c], 1), np.stack([b, d, c], 1)])


def loft(path, profile, scale=None, twist_deg=None, closed_path=False, caps=True, up=(0.0, 0.0, 1.0),
         slot="Default", crease_deg=60.0, frames=None):
    """Sweep cross-sections along a path.

    path        (P, 3) points (cm).
    profile     a Profile, or a list of P Profiles with equal point counts (a section each).
    scale       per-section scale: scalar, (P,) or (P, 2) for (u, v).
    twist_deg   per-section rotation of the profile about the path (scalar or (P,)).
    caps        close both ends of a closed profile on an open path with flat caps.
    UVs: U = arc length around the section (cm), V = arc length along the path (cm).
    """
    path = np.asarray(path, np.float64)
    count = len(path)
    profiles = profile if isinstance(profile, (list, tuple)) else [profile] * count
    closed_profile = profiles[0].closed
    k = len(profiles[0])
    t, n, b = frames if frames is not None else path_frames(path, up, closed_path)
    sc = np.ones((count, 2))
    if scale is not None:
        s = np.asarray(scale, np.float64)
        sc = np.broadcast_to(s[:, None] if s.ndim == 1 else s, (count, 2)) if s.ndim else np.full((count, 2), float(s))
    tw = np.zeros(count) if twist_deg is None else np.broadcast_to(np.radians(np.asarray(twist_deg, np.float64)), (count,))

    cols = k + 1 if closed_profile else k
    pos = np.zeros((count, cols, 3))
    local = np.zeros((count, cols, 2))
    for i in range(count):
        pts = profiles[i].points
        if closed_profile:
            pts = np.vstack([pts, pts[:1]])
        u = pts[:, 0] * sc[i, 0]
        v = pts[:, 1] * sc[i, 1]
        c, s_ = math.cos(tw[i]), math.sin(tw[i])
        ur, vr = c * u - s_ * v, s_ * u + c * v
        local[i] = np.stack([ur, vr], 1)
        pos[i] = path[i] + ur[:, None] * n[i] + vr[:, None] * b[i]
    # UVs in cm.
    around = np.concatenate([np.zeros((count, 1)), np.cumsum(np.linalg.norm(np.diff(pos, axis=1), axis=2), axis=1)], axis=1)
    along = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))])
    rows = count + 1 if closed_path else count
    if closed_path:
        pos = np.concatenate([pos, pos[:1]], axis=0)
        around = np.concatenate([around, around[:1]], axis=0)
        along = np.concatenate([along, [along[-1] + np.linalg.norm(path[0] - path[-1])]])
    uv = np.stack([around, np.broadcast_to(along[:, None], around.shape)], axis=2)
    faces = _grid_faces(rows, cols, wrap_cols=False)
    # (dk) x (di) = (along profile) x (along path); for a CCW profile around T that is outward.
    side = Mesh(pos.reshape(-1, 3), faces, uvs=np.stack([uv[..., 0], -uv[..., 1]], 2).reshape(-1, 2), slot=slot)
    parts = [side]
    if caps and closed_profile and not closed_path:
        for end in (0, count - 1):
            pts2 = local[end, :k]
            tris = triangulate_polygon(pts2)  # counter-clockwise in (u, v): faces +T
            cap_pos = pos[end, :k]
            if end == 0:
                tris = tris[:, ::-1]
            parts.append(Mesh(cap_pos, tris, uvs=np.stack([pts2[:, 0], -pts2[:, 1]], 1), slot=slot))
    mesh = merge(parts)
    mesh.remove_degenerate(1e-10)
    return mesh.compute_normals(crease_deg)


def lathe(profile_rz, segments=48, angle_deg=360.0, start_deg=0.0, slot="Default", crease_deg=50.0, modulate=None):
    """Revolve a (radius, z) polyline (bottom to top) about +Z.
    Points with radius 0 close the surface; UVs: U = angle x radius (cm), V = profile length (cm).
    modulate(theta, z, r) -> radius scale (arrays of shape (rows, cols)) shapes the revolution,
    e.g. fluting; it should return 1 at the seam angles so the surface closes."""
    prof = np.asarray(profile_rz, np.float64)
    cols = segments + 1
    theta = np.radians(start_deg) + np.radians(angle_deg) * np.arange(cols) / segments
    r = prof[:, 0][:, None]
    z = prof[:, 1][:, None]
    if modulate is not None:
        tt, zz = np.meshgrid(theta, prof[:, 1], indexing="xy")
        r = r * modulate(tt, zz, np.broadcast_to(r, tt.shape))
    x = r * np.cos(theta)[None, :]
    y = r * np.sin(theta)[None, :]
    pos = np.stack([x, y, np.broadcast_to(z, x.shape)], axis=2)
    length = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(prof, axis=0), axis=1))])
    u = r * (theta - theta[0])[None, :]
    v = np.broadcast_to(length[:, None], u.shape)
    # Rows = profile points (bottom to top), columns = angle. (d angle) x (d up) points outward.
    rows = len(prof)
    faces = _grid_faces(rows, cols, wrap_cols=False)
    # _grid_faces faces along (dk) x (di) = (d angle) x (d profile) = outward for an upward profile.
    mesh = Mesh(pos.reshape(-1, 3), faces, uvs=np.stack([u, -v], 2).reshape(-1, 2), slot=slot)
    # Rows at radius 0 collapse into a pole; their zero-area triangles are dropped.
    mesh.remove_degenerate(1e-10)
    return mesh.compute_normals(crease_deg)


def sweep_tube(points, radius, sides=12, smooth=True, samples=6, radius_scale=None, closed=False, caps=True,
               up=(0.0, 0.0, 1.0), slot="Default", profile=None, twist_per_cm=0.0):
    """A tube (rope, pipe, rail) along a polyline, optionally smoothed with Catmull-Rom.
    profile overrides the circular section; twist_per_cm (degrees) twists it along the length."""
    path = catmull_rom(points, samples, closed=closed) if smooth else np.asarray(points, np.float64)
    prof = profile if profile is not None else circle(radius, sides)
    scale = None
    if radius_scale is not None:
        rs = np.asarray(radius_scale, np.float64)
        scale = np.interp(np.linspace(0, 1, len(path)), np.linspace(0, 1, len(rs)), rs) if rs.ndim else float(rs)
    along = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))])
    twist = along * twist_per_cm if twist_per_cm else None
    return loft(path, prof, scale=scale, twist_deg=twist, closed_path=closed, caps=caps, up=up, slot=slot, crease_deg=70.0)


def rope(points, radius, strands=3, lay_cm=None, sides=None, smooth=True, samples=6, closed=False, slot="Rope_Hemp"):
    """A laid rope: a lobed section (one lobe per strand) twisted along the path, so the strands
    spiral like real cordage. lay_cm is the length of one full twist (default 7 x diameter)."""
    sides = sides or strands * 8
    t = np.linspace(0.0, 2.0 * np.pi, sides, endpoint=False)
    rr = radius * (0.86 + 0.14 * np.abs(np.cos(strands * t / 2.0)) ** 0.6)
    prof = Profile(np.stack([rr * np.cos(t), rr * np.sin(t)], 1), True)
    lay = lay_cm or 14.0 * radius
    return sweep_tube(points, radius, smooth=smooth, samples=samples, closed=closed, slot=slot, profile=prof,
                      twist_per_cm=360.0 / lay)


def ribbon(points, width, smooth=True, samples=6, up=(0.0, 0.0, 1.0), closed=False, two_sided=True, slot="Default"):
    """A flat strip along a path (straps, sail battens, banners); width along the frame's N axis."""
    path = catmull_rom(points, samples, closed=closed) if smooth else np.asarray(points, np.float64)
    prof = Profile([[-width / 2.0, 0.0], [width / 2.0, 0.0]], closed=False)
    mesh = loft(path, prof, closed_path=closed, caps=False, up=up, slot=slot, crease_deg=80.0)
    if two_sided:
        back = mesh.copy().flip()
        mesh = merge([mesh, back])
    return mesh


# ------------------------------------------------------------------------------ extrusions

def extrude(polygon, height, bevel=0.0, bevel_segments=2, cap_bottom=True, slot="Default", crease_deg=40.0):
    """Extrude a 2D polygon (XY, cm) up +Z by height, with a rounded bevel (bevel_segments >= 2)
    or a chamfer (bevel_segments = 1) on the top and bottom edges."""
    poly = np.asarray(polygon, np.float64)
    if signed_area(poly) < 0:
        poly = poly[::-1].copy()
    b = min(bevel, height / 2.0 - 1e-6) if bevel > 0 else 0.0
    levels = []  # (inset, z)
    if b > 0:
        for j in range(bevel_segments + 1):
            phi = (math.pi / 2.0) * j / bevel_segments
            levels.append((b * (1.0 - math.sin(phi)), b * (1.0 - math.cos(phi))))
        for j in range(bevel_segments + 1):
            phi = (math.pi / 2.0) * (bevel_segments - j) / bevel_segments
            levels.append((b * (1.0 - math.sin(phi)), height - b * (1.0 - math.cos(phi))))
    else:
        levels = [(0.0, 0.0), (0.0, height)]
    rings = [offset_polygon(poly, inset) for inset, _ in levels]
    k = len(poly)
    cols = k + 1
    pos = np.zeros((len(levels), cols, 3))
    for i, (ring, (_, z)) in enumerate(zip(rings, levels)):
        closed_ring = np.vstack([ring, ring[:1]])
        pos[i, :, :2] = closed_ring
        pos[i, :, 2] = z
    around = np.concatenate([np.zeros((len(levels), 1)), np.cumsum(np.linalg.norm(np.diff(pos, axis=1), axis=2), axis=1)], axis=1)
    up_len = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(pos[:, 0], axis=0), axis=1))])
    uv = np.stack([around, -np.broadcast_to(up_len[:, None], around.shape)], 2)
    faces = _grid_faces(len(levels), cols)
    # (d around, CCW seen from +Z) x (d up) points outward.
    parts = [Mesh(pos.reshape(-1, 3), faces, uvs=uv.reshape(-1, 2), slot=slot)]
    top = rings[-1]
    tris = triangulate_polygon(top)
    parts.append(Mesh(np.column_stack([top, np.full(k, levels[-1][1])]), tris, uvs=top * [1, -1], slot=slot))
    if cap_bottom:
        bottom = rings[0]
        tris_b = triangulate_polygon(bottom)[:, ::-1]
        parts.append(Mesh(np.column_stack([bottom, np.full(k, levels[0][1])]), tris_b, uvs=bottom.copy(), slot=slot))
    mesh = merge(parts)
    mesh.remove_degenerate(1e-10)
    return mesh.compute_normals(crease_deg)


def bevel_box(size, radius=1.0, segments=3, slot="Default", center=(0.0, 0.0, 0.0), flat_cells=1):
    """A box (full size in cm) with rounded edges and corners of the given radius.

    Each face is a grid whose bevel rows are placed so the rounded band gets evenly spaced
    angles; vertices are pushed onto the rounded surface (inner box + radius x direction), so
    normals are analytic: smooth across the bevel, flat on the faces. segments = rows per 90
    degrees of bevel (1 gives a chamfer-like 45-degree split). flat_cells: grid cells across
    each flat face, an int or one per axis (x, y, z); more cells let the box bend (barrel
    staves warped onto a curve)."""
    return _bevel_box(size, radius, segments, slot, center, flat_cells)


def _bevel_box(size, radius, segments, slot, center, flat_cells):
    half = np.asarray(size, np.float64) / 2.0
    cells = np.broadcast_to(np.asarray(flat_cells, np.int64), (3,))
    r = float(min(radius, half.min() * 0.999))
    inner = half - r
    per_side = max(1, int(math.ceil(segments / 2.0)))
    parts = []
    for axis in range(3):
        for sign in (-1.0, 1.0):
            a1, a2 = [a for a in range(3) if a != axis]

            def coords(a):
                if r <= 0:
                    return np.linspace(-half[a], half[a], int(cells[a]) + 1)
                angles = np.linspace(0.0, math.pi / 4.0, per_side + 1)
                band = inner[a] + r * np.tan(angles)  # from inner to the 45-degree point
                flat = np.linspace(-inner[a], inner[a], int(cells[a]) + 1)
                return np.concatenate([-band[::-1], flat[1:-1], band])

            c1 = coords(a1)
            c2 = coords(a2)
            g1, g2 = np.meshgrid(c1, c2, indexing="ij")
            p = np.zeros(g1.shape + (3,))
            p[..., axis] = sign * half[axis]
            p[..., a1] = g1
            p[..., a2] = g2
            p = p.reshape(-1, 3)
            core = np.clip(p, -inner, inner)
            d = p - core
            dn = d / np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-12)
            if r > 0:
                p = core + dn * r
                normal = dn
            else:
                normal = np.zeros_like(p)
                normal[:, axis] = sign
            rows, cols = len(c1), len(c2)
            f = _grid_faces(rows, cols)
            # Grid faces point along (d a2) x (d a1); flip when that is not +sign along axis.
            e1 = np.zeros(3)
            e1[a1] = 1
            e2 = np.zeros(3)
            e2[a2] = 1
            e = np.cross(e2, e1)
            if e[axis] * sign < 0:
                f = f[:, ::-1]
            # UVs: planar in the face's own axes (cm).
            uv = np.stack([p[:, a1], -p[:, a2]], 1)
            parts.append(Mesh(p, f, normals=normal, uvs=uv, slot=slot))
    mesh = merge(parts)
    mesh.translate(center)
    mesh.remove_degenerate(1e-10)
    return mesh


# ---------------------------------------------------------------------------------- planks

def planks(length, width, board_width=14.0, thickness=3.0, gap=0.5, bevel=0.5, board_length=(90.0, 260.0),
           jitter_height=0.25, jitter_angle=0.35, width_variation=0.12, seed=0, slot="Wood", stagger=True,
           warp=None, end_gap=0.4):
    """Boards laid along +X over a length x width area (corner at the origin, top at z = thickness).

    Rows run across Y; each row is cut into boards of random length with staggered butt joints.
    Every board is a separate bevelled box with a small height and angle jitter, and its vertex
    colour B holds a per-board random value (0..1) for colour variation in the material.
    warp(positions) -> positions bends the finished boards onto a curved surface (normals are
    recomputed with a 35-degree crease)."""
    rng = np.random.default_rng(seed)
    boards = []
    y = 0.0
    row = 0
    while y < width - 1e-6:
        bw = board_width * (1.0 + width_variation * (rng.random() * 2.0 - 1.0))
        bw = min(bw, width - y)
        if bw < board_width * 0.35 and boards:
            break
        x = -rng.random() * board_length[0] * 0.8 if stagger and row else 0.0
        while x < length - 1e-6:
            bl = rng.uniform(*board_length)
            x0 = max(x, 0.0)
            x1 = min(x + bl, length)
            if x1 - x0 > 2.0 * bevel + 1.0:
                bx = x1 - x0 - end_gap
                by = bw - gap
                dz = (rng.random() * 2 - 1) * jitter_height
                box = bevel_box((bx, by, thickness), radius=bevel, segments=2, slot=slot,
                                center=(x0 + bx / 2.0, y + bw / 2.0, thickness / 2.0 + dz))
                box.translate(-np.array([x0 + bx / 2.0, y + bw / 2.0, 0.0]))
                box.rotate("z", (rng.random() * 2 - 1) * jitter_angle)
                box.rotate("x", (rng.random() * 2 - 1) * jitter_angle * 0.5)
                box.translate([x0 + bx / 2.0, y + bw / 2.0, 0.0])
                box.colors[:, 2] = rng.random()
                boards.append(box)
            x += bl
        y += bw
        row += 1
    mesh = merge(boards)
    if warp is not None:
        mesh.positions = warp(mesh.positions)
        mesh.compute_normals(35.0)
    return mesh


def bevel_cylinder(radius, height, bevel=0.5, segments=32, bevel_segments=2, slot="Default"):
    """A cylinder standing on z = 0 with rounded top and bottom edges."""
    t = np.linspace(0.0, 2.0 * np.pi, segments, endpoint=False)
    poly = np.stack([radius * np.cos(t), radius * np.sin(t)], 1)
    return extrude(poly, height, bevel=bevel, bevel_segments=bevel_segments, slot=slot, crease_deg=40.0)


def falloff(x, start, end):
    """Re-export of smoothstep for generators that shape parameters along a path."""
    return smoothstep(start, end, x)
