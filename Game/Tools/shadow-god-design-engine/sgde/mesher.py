"""Surface nets: SDF -> smooth triangle mesh.

Naive surface nets on a regular lattice: one vertex per cell the surface crosses (the mean of
the edge crossings), one quad per lattice edge with a sign change. Vertices are then projected
onto the surface along the field gradient and normals come from the gradient, so organic forms
stay smooth without faceting. Evaluation is narrow-band (sdf.evaluate_narrow_band), so cost
follows the surface area, not the volume.
"""
import math

import numpy as np

from . import sdf as sdf_mod
from .mesh import Mesh

# The 12 cube edges as (corner a, corner b); corners are (dx, dy, dz) bits.
_CORNERS = np.array([[x, y, z] for z in (0, 1) for y in (0, 1) for x in (0, 1)])
_EDGES = [(a, b) for a in range(8) for b in range(a + 1, 8) if np.abs(_CORNERS[a] - _CORNERS[b]).sum() == 1]


def surface_nets(values, origin, voxel):
    """Mesh the zero level of a sampled field values[i, j, k] at origin + (i, j, k) * voxel.
    Returns (positions (N, 3), faces (M, 3)) wound by the mesh.py rule (normals point to
    positive values, i.e. outward)."""
    v = values
    nx, ny, nz = v.shape
    inside = v < 0
    # Cells (nx-1, ny-1, nz-1): active when their 8 corners don't share one sign.
    any_in = np.zeros((nx - 1, ny - 1, nz - 1), bool)
    all_in = np.ones((nx - 1, ny - 1, nz - 1), bool)
    for dx, dy, dz in _CORNERS:
        c = inside[dx:nx - 1 + dx, dy:ny - 1 + dy, dz:nz - 1 + dz]
        any_in |= c
        all_in &= c
    active = any_in & ~all_in
    ci, cj, ck = np.nonzero(active)
    count = len(ci)
    if count == 0:
        return np.zeros((0, 3)), np.zeros((0, 3), np.int64)
    acc = np.zeros((count, 3))
    hits = np.zeros(count)
    corner_values = [v[ci + dx, cj + dy, ck + dz].astype(np.float64) for dx, dy, dz in _CORNERS]
    for a, b in _EDGES:
        va, vb = corner_values[a], corner_values[b]
        crossing = (va < 0) != (vb < 0)
        if not crossing.any():
            continue
        t = np.where(crossing, va / np.where(crossing, va - vb, 1.0), 0.0)
        pa = _CORNERS[a]
        pb = _CORNERS[b]
        point = pa[None, :] + t[:, None] * (pb - pa)[None, :]
        acc[crossing] += point[crossing]
        hits[crossing] += 1
    local = acc / np.maximum(hits, 1)[:, None]
    positions = (np.stack([ci, cj, ck], 1) + local) * voxel + np.asarray(origin, np.float64)
    vid = np.full(active.shape, -1, np.int64)
    vid[ci, cj, ck] = np.arange(count)

    quads = []
    # Edges along X between lattice points (i, j, k) and (i+1, j, k); the four cells around it
    # are (i, j-1..j, k-1..k). Orientation: inside at the low end -> the surface faces +X.
    s = inside
    e = s[:-1, 1:-1, 1:-1] != s[1:, 1:-1, 1:-1]
    i, j, k = np.nonzero(e)
    j, k = j + 1, k + 1
    flip = ~s[i, j, k]  # inside at the high end: faces -X
    q = np.stack([vid[i, j - 1, k - 1], vid[i, j, k - 1], vid[i, j, k], vid[i, j - 1, k]], 1)
    quads.append(np.where(flip[:, None], q[:, ::-1], q))
    # Edges along Y: cells (i-1..i, j, k-1..k); the (z, x) plane order gives +Y.
    e = s[1:-1, :-1, 1:-1] != s[1:-1, 1:, 1:-1]
    i, j, k = np.nonzero(e)
    i, k = i + 1, k + 1
    flip = ~s[i, j, k]
    q = np.stack([vid[i - 1, j, k - 1], vid[i - 1, j, k], vid[i, j, k], vid[i, j, k - 1]], 1)
    quads.append(np.where(flip[:, None], q[:, ::-1], q))
    # Edges along Z: cells (i-1..i, j-1..j, k); the (x, y) plane order gives +Z.
    e = s[1:-1, 1:-1, :-1] != s[1:-1, 1:-1, 1:]
    i, j, k = np.nonzero(e)
    i, j = i + 1, j + 1
    flip = ~s[i, j, k]
    q = np.stack([vid[i - 1, j - 1, k], vid[i, j - 1, k], vid[i, j, k], vid[i - 1, j, k]], 1)
    quads.append(np.where(flip[:, None], q[:, ::-1], q))
    quads = np.concatenate(quads)
    quads = quads[(quads >= 0).all(axis=1)]
    return positions, _split_quads(positions, quads)


def _split_quads(positions, quads):
    """Two triangles per quad along the shorter diagonal."""
    p = positions
    d02 = np.einsum("ij,ij->i", p[quads[:, 0]] - p[quads[:, 2]], p[quads[:, 0]] - p[quads[:, 2]])
    d13 = np.einsum("ij,ij->i", p[quads[:, 1]] - p[quads[:, 3]], p[quads[:, 1]] - p[quads[:, 3]])
    use02 = d02 <= d13
    t02 = np.concatenate([quads[use02][:, [0, 1, 2]], quads[use02][:, [0, 2, 3]]])
    t13 = np.concatenate([quads[~use02][:, [0, 1, 3]], quads[~use02][:, [1, 2, 3]]])
    return np.concatenate([t02, t13])


def mesh_sdf(shape, voxel, bounds=None, padding=2, project_steps=1, narrow_band=True, slot="Default",
             uv_mode="box", max_cells=420):
    """Mesh an SDF with surface nets at the given voxel size (cm).

    bounds       (lo, hi) in cm; defaults to shape.bounds.
    project_steps  Newton steps that pull vertices onto the zero level along the gradient.
    uv_mode      "box" (local box projection in cm) or None.
    max_cells    refuses grids larger than this per axis (raise voxel instead).
    Normals come from the field gradient."""
    lo, hi = (shape.bounds if bounds is None else bounds)
    lo = np.asarray(lo, np.float64) - padding * voxel
    hi = np.asarray(hi, np.float64) + padding * voxel
    dims = tuple(int(math.ceil((h - l) / voxel)) + 1 for l, h in zip(lo, hi))
    if max(dims) > max_cells:
        raise ValueError(f"grid {dims} exceeds {max_cells} cells per axis; use a voxel above {max((hi - lo) / max_cells):.2f} cm")
    if narrow_band:
        values, _ = sdf_mod.evaluate_narrow_band(shape, lo, voxel, dims)
    else:
        values = sdf_mod.evaluate_grid(shape, lo, voxel, dims)
    positions, faces = surface_nets(values, lo, voxel)
    del values
    if not len(faces):
        return Mesh.empty(slot)
    h = voxel * 0.25
    for _ in range(project_steps):
        d = shape.fn(positions)
        g = sdf_mod.gradient(shape, positions, h)
        g2 = np.maximum(np.einsum("ij,ij->i", g, g), 1e-12)
        step = (d / g2)[:, None] * g
        length = np.linalg.norm(step, axis=1, keepdims=True)
        step *= np.minimum(1.0, 0.6 * voxel / np.maximum(length, 1e-12))
        positions = positions - step
    g = sdf_mod.gradient(shape, positions, h)
    normals = g / np.maximum(np.linalg.norm(g, axis=1, keepdims=True), 1e-12)
    mesh = Mesh(positions, faces, normals=normals, slot=slot)
    mesh.remove_degenerate(voxel * voxel * 1e-6)
    mesh.remove_unused()
    if uv_mode == "box":
        mesh.box_uvs()
    return mesh


def voxel_for_triangles(shape, target_triangles, bounds=None):
    """A voxel size giving roughly target_triangles for this shape (surface nets makes about
    2 triangles per surface cell; the area is estimated from the bounding ellipsoid)."""
    lo, hi = shape.bounds if bounds is None else bounds
    a, b, c = (np.asarray(hi) - np.asarray(lo)) / 2.0
    p = 1.6075
    area = 4.0 * math.pi * (((a * b) ** p + (a * c) ** p + (b * c) ** p) / 3.0) ** (1.0 / p)
    return math.sqrt(2.0 * area * 1.15 / max(target_triangles, 100))
