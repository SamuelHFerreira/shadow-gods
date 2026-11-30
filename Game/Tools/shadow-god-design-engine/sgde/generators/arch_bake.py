"""Vertex colours, sockets and previews shared by the arch_kit pieces (no generator kind here).

Vertex colours for every arch_kit mesh (M_SG_Kit reads them):
- R: ambient occlusion, a fine pass (joints, chamfers, under sills) times a coarse one (reveals,
  under cornices and corbels, the foot of the wall). Tileable bays are baked with a copy of
  themselves on each side, so the ends match the neighbour they will stand against.
- G: edge wear from convexity (chamfered arrises, nosings, mouldings).
- B: per-unit variation (each stone, brick, slate, board or voussoir has its own value).
- A: grime: rising damp and splash at the foot, run-off streaks under sills, cornices, bands
  and ledges, and cavity dirt. A culture's own cue goes here too (Tidemarch's salt tide-line,
  Ashveil's settled ash on top faces) as a per-style "a_mode".
"""
import math

import numpy as np
from scipy.spatial import cKDTree

from ..mesh import merge, smoothstep
from ..noise import Noise


def _ao(mesh, radius, steps, strength, cloud):
    tree = cKDTree(cloud)
    n = mesh.normals / np.maximum(np.linalg.norm(mesh.normals, axis=1, keepdims=True), 1e-12)
    occ = np.zeros(mesh.n_vertices)
    total = 0.0
    for i in range(1, steps + 1):
        h = radius * i / steps
        d, _ = tree.query(mesh.positions + n * h, k=1, workers=-1)
        w = 1.0 / i
        occ += w * np.clip((h - d) / h, 0.0, 1.0)
        total += w
    return np.clip(1.0 - strength * occ / total, 0.0, 1.0)


def bake(mesh, seed, small=5.0, large=60.0, period=None, period_axis=1, ground_z=0.0, streaks=(), a_mode="grime",
         wear_gain=1.0, extra_occluders=None, tide_z=None, samples=400_000):
    """Fill R, G and A (B is kept). period: the piece tiles every `period` cm along period_axis
    (1 = Y), so AO sees copies of it on both sides. streaks: [(y0, y1, z_top, length_cm)] boxes
    under ledges where run-off darkens the wall. a_mode: "grime", "salt" (tide_z: high-water
    line) or "ash" (settled ash on up-facing surfaces)."""
    if not mesh.n_faces:
        return mesh
    cloud_mesh = mesh
    if period:
        shift = np.zeros(3)
        shift[period_axis] = period
        left, right = mesh.copy().translate(-shift), mesh.copy().translate(shift)
        cloud_mesh = merge([mesh, left, right])
    if extra_occluders is not None:
        cloud_mesh = merge([cloud_mesh, extra_occluders])
    cloud_s = cloud_mesh._surface_points(spacing=small / 4.0, limit=samples)
    cloud_l = cloud_mesh._surface_points(spacing=large / 6.0, limit=samples)
    ao = _ao(mesh, small, 3, 1.0, cloud_s) * (0.4 + 0.6 * _ao(mesh, large, 5, 0.9, cloud_l))
    if ground_z is not None:
        hz = np.maximum(mesh.positions[:, 2] - ground_z, 0.0)
        ao *= 0.7 + 0.3 * smoothstep(0.0, 40.0, hz)
    convex = mesh.convexity(smoothing=1)
    wear = smoothstep(0.06, 0.45, convex * wear_gain)
    p = mesh.positions
    noise = Noise(seed + 17)
    if period:
        # Periodic noise along the tiling axis: a cylinder of circumference `period`.
        t = 2.0 * math.pi * p[:, period_axis] / period
        rad = period / (2.0 * math.pi)
        q = np.stack([rad * np.cos(t), rad * np.sin(t), p[:, 2]], 1)
    else:
        q = p
    n1 = noise.fbm3(q, 1.0 / 45.0, 3)
    streak_n = Noise(seed + 23).fbm3(q * np.array([1.0, 1.0, 0.08]), 1.0 / 9.0, 3)
    a = np.zeros(mesh.n_vertices)
    if ground_z is not None:
        a = np.maximum(a, 1.0 - smoothstep(0.0, 55.0 + 25.0 * n1, p[:, 2] - ground_z))
    for y0, y1, z_top, length in streaks:
        inside = smoothstep(y0 - 4.0, y0 + 8.0, p[:, 1]) * (1.0 - smoothstep(y1 - 8.0, y1 + 4.0, p[:, 1]))
        below = z_top - p[:, 2]
        fade = (below > -1.0) * (1.0 - smoothstep(0.0, length * (0.6 + 0.5 * (streak_n + 0.5)), below))
        a = np.maximum(a, inside * fade * smoothstep(-0.15, 0.35, streak_n) * 0.85)
    if a_mode == "salt" and tide_z is not None:
        line = tide_z + 18.0 * n1
        a = np.maximum(a, 1.0 - smoothstep(line - 25.0, line + 6.0, p[:, 2]))
    if a_mode == "ash":
        up = smoothstep(0.55, 0.9, mesh.normals[:, 2])
        a = np.maximum(a, up * smoothstep(-0.3, 0.2, n1) * ao)
    cav = 1.0 - _ao(mesh, small, 2, 1.0, cloud_s)
    a = np.clip(np.maximum(a, 0.6 * cav), 0.0, 1.0)
    mesh.colors[:, 0] = np.clip(ao, 0.0, 1.0)
    mesh.colors[:, 1] = np.clip(wear, 0.0, 1.0)
    mesh.colors[:, 3] = a
    return mesh


def socket(name, position, rotation=(0.0, 0.0, 0.0), tag=""):
    return {"name": name, "position_cm": [round(float(v), 3) for v in position],
            "rotation_deg": [float(v) for v in rotation], "tag": tag}
