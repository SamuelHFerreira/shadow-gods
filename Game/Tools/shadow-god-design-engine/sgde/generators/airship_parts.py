"""Geometry helpers for the airship and harbour generators (no generator kind lives here).

These extend the SGDE kernel without touching it, for assemblies of thousands of small parts:
- sweep(): one constant profile swept along many polylines at once (planks, ropes, tapes,
  rails, truss members), with smooth or flat profile normals and caps; vectorised, so a
  thousand ropes cost one call;
- grid(): a surface from a (rows, cols, 3) point grid with finite-difference normals (hull
  shells, envelopes, membranes);
- instance(): one part copied under many 4x4 transforms (rivets, stanchions, deadeyes);
- boxes(): many oriented boxes in one mesh;
- curve(), catenary(), frame(), look_rotation(): small maths;
- bake_colors(): vertex AO at two radii, convexity wear, per-part variation and grime for
  ship-sized meshes.

Conventions follow sgde/mesh.py: centimetres, Unreal axes (X forward, Y right, Z up), a
triangle (a, b, c) faces (b - a) x (c - a), UVs in centimetres. Along a path the section frame
is (T, N, B) with N x B = T: profile u runs along N and v along B, and a profile drawn
counter-clockwise in (u, v) faces outward (the kernel's rule).
"""
import math

import numpy as np
from scipy.interpolate import PchipInterpolator

from .. import parametric as pm
from ..mesh import Mesh, merge, smoothstep

UP = np.array([0.0, 0.0, 1.0])


# ------------------------------------------------------------------------------------- maths

def curve(keys):
    """A monotone cubic (PCHIP) through [[t, value], ...]; clamped outside the keys."""
    k = np.asarray(keys, np.float64).reshape(-1, 2)
    if len(k) == 1:
        value = float(k[0, 1])
        return lambda t: np.full(np.shape(t), value) if np.ndim(t) else value
    f = PchipInterpolator(k[:, 0], k[:, 1], extrapolate=False)
    lo, hi = float(k[0, 0]), float(k[-1, 0])

    def g(t):
        out = f(np.clip(np.asarray(t, np.float64), lo, hi))
        return out if np.ndim(out) else float(out)
    return g


def unit(v, eps=1e-12):
    v = np.asarray(v, np.float64)
    n = np.linalg.norm(v, axis=-1, keepdims=True)
    return v / np.maximum(n, eps)


def frame(x_axis, up_hint=UP):
    """A rotation matrix whose columns are (X, Y, Z) with X along x_axis and Z as close to
    up_hint as possible."""
    x = unit(x_axis)
    up = np.asarray(up_hint, np.float64)
    if abs(float(np.dot(x, unit(up)))) > 0.999:
        up = np.array([1.0, 0.0, 0.0]) if abs(x[0]) < 0.9 else np.array([0.0, 1.0, 0.0])
    y = unit(np.cross(up, x))
    z = np.cross(x, y)
    return np.stack([x, y, z], axis=1)


def z_to(direction, roll_hint=(1.0, 0.0, 0.0)):
    """A rotation matrix taking +Z to direction (X stays as close to roll_hint as possible)."""
    z = unit(direction)
    hint = np.asarray(roll_hint, np.float64)
    if abs(float(np.dot(z, unit(hint)))) > 0.999:
        hint = np.array([0.0, 1.0, 0.0]) if abs(z[1]) < 0.9 else np.array([1.0, 0.0, 0.0])
    x = unit(hint - np.dot(hint, z) * z)
    y = np.cross(z, x)
    return np.stack([x, y, z], axis=1)


def matrix(translate=(0.0, 0.0, 0.0), rotate=None, scale=1.0):
    """4x4: scale, then rotate (3x3), then translate."""
    m = np.eye(4)
    r = np.eye(3) if rotate is None else np.asarray(rotate, np.float64)
    m[:3, :3] = r @ np.diag(np.broadcast_to(np.asarray(scale, np.float64), (3,)))
    m[:3, 3] = translate
    return m


def rot(axis, degrees):
    from ..mesh import rotation_matrix
    return rotation_matrix(axis, degrees)


def rotator_from_matrix(r):
    """Unreal FRotator (pitch, yaw, roll in degrees) of a rotation matrix whose columns are the
    rotated X, Y, Z axes (Unreal's convention: yaw about Z, pitch about Y (nose up positive),
    roll about X)."""
    x, y = r[:, 0], r[:, 1]
    yaw = math.degrees(math.atan2(x[1], x[0]))
    pitch = math.degrees(math.atan2(x[2], math.hypot(x[0], x[1])))
    # Roll: angle of the rotated Y around X, measured against the Y a zero-roll frame would have.
    zero_roll = frame(x, UP)
    y0, z0 = zero_roll[:, 1], zero_roll[:, 2]
    roll = math.degrees(math.atan2(float(np.dot(y, z0)), float(np.dot(y, y0))))
    return [round(pitch, 4), round(yaw, 4), round(roll, 4)]


def catenary(p0, p1, sag, count=16):
    """count points from p0 to p1 hanging by sag x span (a parabola, close to a catenary for
    the 1-3 % sags rigging uses)."""
    p0, p1 = np.asarray(p0, np.float64), np.asarray(p1, np.float64)
    t = np.linspace(0.0, 1.0, count)[:, None]
    pts = p0 * (1 - t) + p1 * t
    span = float(np.linalg.norm(p1 - p0))
    pts[:, 2] -= 4.0 * sag * span * (t[:, 0] * (1.0 - t[:, 0]))
    return pts


def resample(points, count):
    return pm.resample_polyline(np.asarray(points, np.float64), count, closed=False)


def arc_length(points, axis=0):
    d = np.linalg.norm(np.diff(points, axis=axis), axis=-1)
    pad = [(0, 0)] * d.ndim
    pad[axis] = (1, 0)
    return np.cumsum(np.pad(d, pad), axis=axis)


# ---------------------------------------------------------------------------------- profiles

def rect_profile(width, height, chamfer=0.0):
    """A width x height rectangle (u across, v up) centred on the origin, counter-clockwise,
    optionally chamfered."""
    w, h, c = width / 2.0, height / 2.0, min(chamfer, width / 2.0 - 1e-3, height / 2.0 - 1e-3)
    if c <= 0:
        return np.array([[w, -h], [w, h], [-w, h], [-w, -h]])
    return np.array([[w, -h + c], [w, h - c], [w - c, h], [-w + c, h], [-w, h - c], [-w, -h + c],
                     [-w + c, -h], [w - c, -h]])


def circle_profile(radius, sides=8, phase=0.0):
    t = phase + np.linspace(0.0, 2.0 * np.pi, sides, endpoint=False)
    return np.stack([radius * np.cos(t), radius * np.sin(t)], 1)


def half_round_profile(width, height, segments=6):
    """A half-round moulding: flat base on v = 0, rounded top (wales, rails)."""
    t = np.linspace(0.0, np.pi, segments + 1)
    top = np.stack([width / 2.0 * np.cos(t), height * np.sin(t)], 1)
    return np.vstack([top, [[-width / 2.0, -0.4], [width / 2.0, -0.4]]])


def i_beam_profile(depth, flange, web, thickness):
    d, f, w, t = depth / 2.0, flange / 2.0, web / 2.0, thickness
    pts = [[f, -d], [f, -d + t], [w, -d + t], [w, d - t], [f, d - t], [f, d], [-f, d], [-f, d - t],
           [-w, d - t], [-w, -d + t], [-f, -d + t], [-f, -d]]
    return np.array(pts, np.float64)


# ------------------------------------------------------------------------------------ meshes

def _frames(paths, up, closed=False):
    """Per-sample frames (T, N, B) for paths (M, P, 3); up is (3,), (M, 3) or (M, P, 3)."""
    if closed:
        t = np.roll(paths, -1, axis=1) - np.roll(paths, 1, axis=1)
    else:
        t = np.gradient(paths, axis=1) if paths.shape[1] > 1 else np.zeros_like(paths) + [1.0, 0.0, 0.0]
    t = unit(t)
    up = np.asarray(up, np.float64)
    if up.ndim == 2:
        up = up[:, None, :]
    up = np.broadcast_to(up, paths.shape)
    n = np.cross(up, t)
    bad = np.linalg.norm(n, axis=-1) < 1e-6
    if bad.any():
        alt = np.where(np.abs(t[..., :1]) < 0.9, np.array([1.0, 0.0, 0.0]), np.array([0.0, 1.0, 0.0]))
        n = np.where(bad[..., None], np.cross(alt, t), n)
    n = unit(n)
    b = np.cross(t, n)
    return t, n, b


def _profile_normals(prof, closed):
    """Outward 2D normals per profile vertex (averaged) and per edge, for a CCW profile."""
    p = np.asarray(prof, np.float64)
    nxt = np.roll(p, -1, axis=0) if closed else np.vstack([p[1:], 2 * p[-1:] - p[-2:-1]])
    d = unit(nxt - p)
    edge = np.stack([d[:, 1], -d[:, 0]], 1)
    prev_edge = np.roll(edge, 1, axis=0) if closed else np.vstack([edge[:1], edge[:-1]])
    vert = unit(edge + prev_edge)
    return vert, edge


def sweep(paths, profile, up=UP, slot="Default", closed_path=False, closed_profile=True, caps=True,
          flat=False, scale=None, uv_offset=None, two_sided=False, values=None):
    """Sweep one 2D profile along many paths at once.

    paths     (M, P, 3) or (P, 3) points; all paths share the sample count P.
    profile   (K, 2) points in (u, v); counter-clockwise when closed.
    up        the B hint: (3,), (M, 3) or (M, P, 3) (a surface normal lays strips flat on it).
    flat      one normal per profile edge (hard edges) instead of smooth ones.
    scale     per-sample section scale: (M, P), (M,) or a scalar.
    uv_offset (M, 2) added to each path's UVs (per-plank UV islands).
    values    (M,) colour B per path (per-part variation).
    UVs: U = arc length round the profile (cm), V = -arc length along the path (cm)."""
    paths = np.asarray(paths, np.float64)
    if paths.ndim == 2:
        paths = paths[None]
    m_count, p_count, _ = paths.shape
    prof = np.asarray(profile, np.float64)
    k = len(prof)
    t, n, b = _frames(paths, up, closed_path)
    if scale is None:
        s = np.ones((m_count, p_count))
    else:
        sc = np.asarray(scale, np.float64)
        s = np.broadcast_to(sc[:, None] if sc.ndim == 1 else sc, (m_count, p_count))
    vnorm, enorm = _profile_normals(prof, closed_profile)
    if flat:
        edges = k if closed_profile else k - 1
        idx_a = np.arange(edges)
        idx_b = (idx_a + 1) % k
        cols_uv = np.stack([prof[idx_a], prof[idx_b]], 1).reshape(-1, 2)
        cols_n = np.repeat(enorm[:edges], 2, axis=0)
        quad_cols = np.arange(0, 2 * edges, 2)
    else:
        order = np.r_[np.arange(k), 0] if closed_profile else np.arange(k)
        cols_uv = prof[order]
        cols_n = vnorm[order]
        quad_cols = np.arange(len(order) - 1)
    c_count = len(cols_uv)
    # Positions (M, P, C, 3).
    u = cols_uv[None, None, :, 0] * s[..., None]
    v = cols_uv[None, None, :, 1] * s[..., None]
    pos = paths[:, :, None, :] + u[..., None] * n[:, :, None, :] + v[..., None] * b[:, :, None, :]
    nrm = cols_n[None, None, :, 0, None] * n[:, :, None, :] + cols_n[None, None, :, 1, None] * b[:, :, None, :]
    # UVs.
    seg = np.linalg.norm(np.diff(cols_uv, axis=0), axis=1)
    if flat:
        seg = np.where(np.arange(len(seg)) % 2 == 0, seg, 0.0)
    around = np.concatenate([[0.0], np.cumsum(seg)])
    along = arc_length(paths, axis=1)
    uv = np.stack([np.broadcast_to(around[None, None, :] * s[..., None], (m_count, p_count, c_count)),
                   -np.broadcast_to(along[:, :, None], (m_count, p_count, c_count))], axis=-1)
    if uv_offset is not None:
        uv = uv + np.asarray(uv_offset, np.float64).reshape(m_count, 1, 1, 2)
    rows = p_count
    if closed_path:
        pos = np.concatenate([pos, pos[:, :1]], axis=1)
        nrm = np.concatenate([nrm, nrm[:, :1]], axis=1)
        last = along[:, -1] + np.linalg.norm(paths[:, 0] - paths[:, -1], axis=1)
        wrap_uv = uv[:, :1].copy()
        wrap_uv[..., 1] = -last[:, None, None]
        uv = np.concatenate([uv, wrap_uv], axis=1)
        rows += 1
    i, c = np.meshgrid(np.arange(rows - 1), quad_cols, indexing="ij")
    i, c = i.ravel(), c.ravel()
    a = i * c_count + c
    bq = i * c_count + c + 1
    cq = (i + 1) * c_count + c
    dq = (i + 1) * c_count + c + 1
    base_faces = np.concatenate([np.stack([a, bq, cq], 1), np.stack([bq, dq, cq], 1)])
    per = rows * c_count
    faces = (base_faces[None] + (np.arange(m_count) * per)[:, None, None]).reshape(-1, 3)
    parts = [Mesh(pos.reshape(-1, 3), faces, normals=unit(nrm.reshape(-1, 3)), uvs=uv.reshape(-1, 2), slot=slot)]
    if values is not None:
        parts[0].colors[:, 2] = np.repeat(np.asarray(values, np.float64), per)
    if caps and closed_profile and not closed_path:
        tris = pm.triangulate_polygon(prof)
        if len(tris):
            for end, sign in ((0, -1.0), (p_count - 1, 1.0)):
                cp = paths[:, end, None, :] + (prof[None, :, 0, None] * s[:, end, None, None]) * n[:, end, None, :] \
                    + (prof[None, :, 1, None] * s[:, end, None, None]) * b[:, end, None, :]
                cn = np.broadcast_to(t[:, end, None, :] * sign, cp.shape)
                ct = tris if sign > 0 else tris[:, ::-1]
                cf = (ct[None] + (np.arange(m_count) * k)[:, None, None]).reshape(-1, 3)
                cuv = np.broadcast_to(prof[None] * [1.0, -1.0], (m_count, k, 2))
                cap = Mesh(cp.reshape(-1, 3), cf, normals=cn.reshape(-1, 3), uvs=cuv.reshape(-1, 2), slot=slot)
                if values is not None:
                    cap.colors[:, 2] = np.repeat(np.asarray(values, np.float64), k)
                parts.append(cap)
    mesh = merge(parts) if len(parts) > 1 else parts[0]
    if two_sided:
        mesh = merge([mesh, mesh.copy().flip()])
    return mesh.remove_degenerate(1e-9)


def tubes(paths, radius, sides=6, slot="Default", caps=True, up=UP, scale=None):
    """Round tubes (ropes, rods, rails) along many paths of equal sample count."""
    return sweep(paths, circle_profile(radius, sides), up=up, slot=slot, caps=caps, scale=scale)


def tube(points, radius, sides=8, slot="Default", smooth=0, caps=True, scale=None):
    """One tube, optionally Catmull-Rom smoothed (smooth = samples per segment)."""
    pts = np.asarray(points, np.float64)
    if smooth:
        pts = pm.catmull_rom(pts, smooth)
    return tubes(pts[None], radius, sides, slot, caps, scale=None if scale is None else np.asarray(scale)[None])


def grid(points, slot="Default", wrap=False, uvs=None, flip=False, normals=None):
    """A surface over a (R, C, 3) grid; faces are wound along (d col) x (d row) (flip reverses).
    wrap joins the last column to the first. Normals: finite differences (or given (R, C, 3));
    degenerate rows (poles) borrow their neighbour's. UVs: arc lengths in cm unless given."""
    p = np.asarray(points, np.float64)
    r_count, c_count, _ = p.shape
    if normals is None:
        if wrap:
            dc = np.roll(p, -1, axis=1) - np.roll(p, 1, axis=1)
        else:
            dc = np.gradient(p, axis=1)
        dr = np.gradient(p, axis=0) if r_count > 1 else np.zeros_like(p)
        nrm = np.cross(dc, dr)
        length = np.linalg.norm(nrm, axis=-1)
        bad = length < 1e-9 * max(1.0, float(np.abs(p).max()))
        if bad.any():
            row_ok = ~bad.all(axis=1)
            if row_ok.any():
                idx = np.arange(r_count)
                good = idx[row_ok]
                nearest = good[np.abs(idx[:, None] - good[None, :]).argmin(axis=1)]
                nrm = np.where(bad[..., None], nrm[nearest], nrm)
        nrm = unit(nrm)
        if flip:
            nrm = -nrm
    else:
        nrm = unit(np.asarray(normals, np.float64))
    if wrap:
        p = np.concatenate([p, p[:, :1]], axis=1)
        nrm = np.concatenate([nrm, nrm[:, :1]], axis=1)
        c_count += 1
    if uvs is None:
        u = arc_length(p, axis=1)
        v = arc_length(p, axis=0)
        uv = np.stack([u, -v], axis=-1)
    else:
        uv = np.asarray(uvs, np.float64)
        if wrap and uv.shape[1] == c_count - 1:
            extra = uv[:, :1].copy()
            extra[..., 0] = uv[:, -1, 0] + (uv[:, -1, 0] - uv[:, -2, 0])
            uv = np.concatenate([uv, extra], axis=1)
    faces = pm._grid_faces(r_count, c_count)
    if flip:
        faces = faces[:, ::-1]
    flat_p = p.reshape(-1, 3)
    flat_n = nrm.reshape(-1, 3)
    weak = np.linalg.norm(flat_n, axis=1) < 0.5
    if weak.any():
        # Vertices on collapsed rows or columns: area-weighted face normals instead.
        fa = flat_p[faces]
        fn = np.cross(fa[:, 1] - fa[:, 0], fa[:, 2] - fa[:, 0])
        acc = np.zeros_like(flat_p)
        for k in range(3):
            np.add.at(acc, faces[:, k], fn)
        acc = unit(acc)
        flat_n = np.where(weak[:, None], acc, flat_n)
        still = np.linalg.norm(flat_n, axis=1) < 0.5
        flat_n[still] = [0.0, 0.0, 1.0]
    mesh = Mesh(flat_p, faces, normals=flat_n, uvs=uv.reshape(-1, 2), slot=slot)
    return mesh.remove_degenerate(1e-9)


def grids(points, slot="Default", values=None, two_sided=False):
    """Many small surfaces of one grid shape at once: points (M, R, C, 3), faces along
    (d col) x (d row), finite-difference normals, UVs in cm, colour B per patch from values."""
    p = np.asarray(points, np.float64)
    m_count, r_count, c_count, _ = p.shape
    dc = np.gradient(p, axis=2)
    dr = np.gradient(p, axis=1)
    nrm = unit(np.cross(dc, dr))
    u = arc_length(p, axis=2)
    v = arc_length(p, axis=1)
    uv = np.stack([u, -v], axis=-1)
    base = pm._grid_faces(r_count, c_count)
    per = r_count * c_count
    faces = (base[None] + (np.arange(m_count) * per)[:, None, None]).reshape(-1, 3)
    mesh = Mesh(p.reshape(-1, 3), faces, normals=nrm.reshape(-1, 3), uvs=uv.reshape(-1, 2), slot=slot)
    if values is not None:
        mesh.colors[:, 2] = np.repeat(np.asarray(values, np.float64), per)
    mesh.remove_degenerate(1e-9)
    if two_sided:
        mesh = merge([mesh, mesh.copy().flip()])
    return mesh


def instance(mesh, matrices, variation=None, rng=None):
    """Copies of mesh under (n, 4, 4) transforms in one mesh. variation: None keeps colour B,
    'random' gives each copy its own random B (rng required)."""
    mats = np.asarray(matrices, np.float64).reshape(-1, 4, 4)
    n = len(mats)
    if n == 0 or mesh.n_faces == 0:
        return Mesh.empty(mesh.slot_names[0])
    lin = mats[:, :3, :3]
    pos = np.einsum("nij,vj->nvi", lin, mesh.positions) + mats[:, None, :3, 3]
    nmat = np.transpose(np.linalg.inv(lin), (0, 2, 1))
    nrm = unit(np.einsum("nij,vj->nvi", nmat, mesh.normals))
    det = np.linalg.det(lin)
    v_count = mesh.n_vertices
    faces = np.broadcast_to(mesh.faces[None], (n,) + mesh.faces.shape).copy()
    faces[det < 0] = faces[det < 0][:, :, ::-1]
    faces = faces + (np.arange(n) * v_count)[:, None, None]
    colors = np.broadcast_to(mesh.colors[None], (n,) + mesh.colors.shape).copy()
    if variation == "random":
        colors[:, :, 2] = (rng.random(n) if rng is not None else np.linspace(0, 1, n))[:, None]
    out = Mesh(pos.reshape(-1, 3), faces.reshape(-1, 3), nrm.reshape(-1, 3),
               np.broadcast_to(mesh.uvs[None], (n,) + mesh.uvs.shape).reshape(-1, 2), colors.reshape(-1, 4),
               np.broadcast_to(mesh.face_slots[None], (n, mesh.n_faces)).reshape(-1), mesh.slot_names)
    return out


_UNIT_BOX = None


def _unit_box():
    global _UNIT_BOX
    if _UNIT_BOX is None:
        _UNIT_BOX = pm.bevel_box((1.0, 1.0, 1.0), radius=0.0, segments=1)
    return _UNIT_BOX


def boxes(centers, sizes, rotations=None, slot="Default", rng=None, uv="box"):
    """Oriented boxes: centers (n, 3), sizes (n, 3) or (3,), rotations (n, 3, 3) or None."""
    c = np.asarray(centers, np.float64).reshape(-1, 3)
    n = len(c)
    sz = np.broadcast_to(np.asarray(sizes, np.float64), (n, 3))
    r = np.broadcast_to(np.eye(3), (n, 3, 3)) if rotations is None else np.asarray(rotations, np.float64).reshape(n, 3, 3)
    mats = np.zeros((n, 4, 4))
    mats[:, :3, :3] = r * sz[:, None, :]
    mats[:, :3, 3] = c
    mats[:, 3, 3] = 1.0
    out = instance(_unit_box().copy().set_slot(slot), mats, "random" if rng is not None else None, rng)
    if uv == "box":
        out.box_uvs()
    return out


def bevel_slabs(centers, sizes, rotations, radius, slot="Default", rng=None):
    """Bevelled boxes of one common size class: instanced from a template per distinct size."""
    c = np.asarray(centers, np.float64).reshape(-1, 3)
    sz = np.broadcast_to(np.asarray(sizes, np.float64), (len(c), 3))
    keys = np.round(sz, 2)
    parts = []
    for key in np.unique(keys, axis=0):
        sel = np.all(keys == key, axis=1)
        template = pm.bevel_box(tuple(key), radius=min(radius, float(key.min()) * 0.45), segments=2, slot=slot)
        mats = np.zeros((int(sel.sum()), 4, 4))
        mats[:, :3, :3] = np.asarray(rotations, np.float64).reshape(-1, 3, 3)[sel] if rotations is not None else np.eye(3)
        mats[:, :3, 3] = c[sel]
        mats[:, 3, 3] = 1.0
        parts.append(instance(template, mats, "random" if rng is not None else None, rng))
    return merge(parts)


def lathe(profile_rz, segments=16, slot="Default", crease=50.0):
    return pm.lathe(np.asarray(profile_rz, np.float64), segments, slot=slot, crease_deg=crease)


def place(mesh, origin, rotation=None, scale=1.0):
    return mesh.transform(matrix(origin, rotation, scale))


def set_b(mesh, value):
    mesh.colors[:, 2] = value
    return mesh


def polygon_cap(points3, normal, slot="Default"):
    """A flat cap over a planar polygon given in 3D (any winding): faces point along normal."""
    p = np.asarray(points3, np.float64)
    nrm = unit(normal)
    # Local 2D coordinates in the plane (X, Y of a frame whose Z is the normal).
    basis = z_to(nrm)
    uv2 = (p - p.mean(axis=0)) @ basis[:, :2]
    tris = pm.triangulate_polygon(uv2)   # counter-clockwise in the plane whatever the input order
    mesh = Mesh(p, tris, normals=np.broadcast_to(nrm, p.shape), uvs=uv2 * [1, -1], slot=slot)
    return mesh.remove_degenerate(1e-9)


# ----------------------------------------------------------------------------- colour bake

def bake_colors(mesh, seed, ao_small=35.0, ao_large=320.0, wear_gain=1.0, grime=None, large_samples=600_000, cavity_gain=0.8):
    """Vertex colours for a ship-sized assembly.

    R: ambient occlusion, the product of a fine pass (crevices, plank seams, under fittings) and
       a coarse one (under the envelope, inside the gap, under castles), from the kernel's
       normal-offset distance AO.
    G: edge wear from the kernel's convexity, scaled so 1-3 cm bevels and rivet domes read and
       large curved hulls do not.
    B: kept (per-part variation, set while building).
    A: grime: cavities (1 - fine AO) plus anything the generator passed in `grime` (0..1)."""
    if not mesh.n_faces:
        return mesh
    ao1 = mesh.ambient_occlusion(ao_small, steps=4, strength=1.1)
    ao2 = mesh.ambient_occlusion(ao_large, steps=5, strength=0.9, surface_samples=large_samples)
    ao = np.clip(ao1 * (0.35 + 0.65 * ao2), 0.0, 1.0)
    convex = mesh.convexity(smoothing=1)
    wear = smoothstep(0.08, 0.55, convex * wear_gain)
    cav = 1.0 - ao1
    a = np.clip(cavity_gain * cav, 0.0, 1.0)
    if grime is not None:
        a = np.clip(np.maximum(a, grime), 0.0, 1.0)
    mesh.colors[:, 0] = ao
    mesh.colors[:, 1] = np.clip(wear, 0.0, 1.0)
    mesh.colors[:, 3] = a
    return mesh
