"""kind "rock": boulders, slabs, spires and outcrops from signed distance fields.

The form: a superellipsoid base with a random tilt and a low-frequency warp, cut by fracture
planes (smoothly intersected, so the facets meet in chipped edges, not knife edges), then
weathered: domain-warped fBm, ridged cracks pressed into the surface and optional strata
ledges along a dipping bedding plane. The base is cut flat `sink` below z = 0, so the rock
sits in the ground with its origin at ground level (pivot "base").

Vertex colours: R = ambient occlusion (field samples along the normal, darker towards the
ground line), G = convexity (edges and ridges, for edge wear), B = moss and lichen cover
(upward-facing, sheltered, patchy), A = mineral banding (along the bedding, for tint variation).

Variety comes from the seed: proportions, tilt, fracture planes and every noise field.
"""
import math

import numpy as np

from .. import mesher, sdf
from ..mesh import rotation_matrix, smoothstep
from ..noise import Noise
from . import Asset, generator

SHAPES = {
    #            size (cm, x y z)         exponents   facets  sink  strata joints
    "boulder": ((220.0, 170.0, 130.0), (0.62, 0.7), 9, 0.18, 0.0, 2),
    "slab": ((260.0, 190.0, 70.0), (0.4, 0.6), 9, 0.25, 1.0, 2),
    "spire": ((120.0, 110.0, 340.0), (0.55, 0.6), 12, 0.10, 0.6, 3),
    "outcrop": ((480.0, 300.0, 170.0), (0.45, 0.65), 14, 0.35, 1.0, 3),
    "pebble": ((40.0, 32.0, 24.0), (0.85, 0.85), 6, 0.15, 0.0, 0),
}

DEFAULTS = {
    "shape": "boulder",
    "size_cm": None,            # [x, y, z]; default per shape
    "size_jitter": 0.12,        # random proportion change per axis
    "target_triangles": 260000, # Nanite: dense is fine
    "voxel_cm": None,           # overrides target_triangles
    "facets": None,             # fracture planes (default per shape)
    "facet_depth": [0.12, 0.4],  # how far planes cut in (fraction of the radius along their normal)
    "chip_radius": 0.022,       # facet edge rounding (fraction of the smallest size)
    "conchoidal": 0.012,        # curvature of fracture faces (fraction of the smallest size)
    "warp": 0.05,               # low-frequency shape warp (fraction of size)
    "weathering": 0.024,        # fBm amplitude (fraction of the smallest size)
    "detail": 0.005,            # fine fBm amplitude
    "joints": None,             # open fissures (default per shape)
    "joint_width_cm": 3.0,      # open width at the surface (at least ~2 voxels)
    "joint_depth": 0.16,        # fissure depth (fraction of the smallest size)
    "strata": None,             # bedding ledge depth, 0..1 (default per shape)
    "strata_spacing_cm": 22.0,
    "dip_deg": 10.0,            # bedding tilt
    "sink": None,               # fraction of the height below ground (default per shape)
    "moss": 0.6,                # 0..1 moss and lichen amount (B)
    "slot": "Stone_Rock",
    "nanite": True,
    "collision": "simple",
}


def _rock_sdf(params, seed):
    """(full SDF, coarse SDF without surface detail, info). The coarse field drives AO and edge
    wear: cheap to sample and free of voxel-scale noise."""
    rng = np.random.default_rng(seed)
    shape_key = params["shape"]
    base_size, (e1, e2), facets_default, sink_default, strata_default, joints_default = SHAPES[shape_key]
    size = np.asarray(params["size_cm"] or base_size, np.float64)
    size = size * (1.0 + params["size_jitter"] * (rng.random(3) * 2.0 - 1.0))
    radii = size / 2.0
    smallest = float(radii.min()) * 2.0
    e1 = float(np.clip(e1 + rng.normal(0, 0.07), 0.3, 1.2))
    e2 = float(np.clip(e2 + rng.normal(0, 0.07), 0.3, 1.2))
    sink = float(params["sink"] if params["sink"] is not None else sink_default)
    strata = float(params["strata"] if params["strata"] is not None else strata_default)
    facets = int(params["facets"] if params["facets"] is not None else facets_default)
    joints = int(params["joints"] if params["joints"] is not None else joints_default)

    center = np.array([0.0, 0.0, radii[2] * (1.0 - 2.0 * sink)])
    body = sdf.superellipsoid(radii, e1, e2, center)
    tilt = rotation_matrix("z", rng.uniform(0, 360)) @ rotation_matrix("x", rng.normal(0, 5)) @ rotation_matrix("y", rng.normal(0, 5))
    body = body.translate(-center).rotate(tilt).translate(center)

    # Fracture planes, spread around the sides and top; each face bows slightly (conchoidal).
    planes = []
    d0, d1 = params["facet_depth"]
    golden = math.pi * (3.0 - math.sqrt(5.0))
    offset = rng.uniform(0, 2 * math.pi)
    for i in range(facets):
        z = 1.0 - (i + 0.5) / facets * (1.25 if shape_key != "spire" else 1.4)
        z = float(np.clip(z + rng.normal(0, 0.08), -0.45, 0.97))
        theta = offset + i * golden + rng.normal(0, 0.25)
        n = np.array([math.cos(theta) * math.sqrt(1 - z * z), math.sin(theta) * math.sqrt(1 - z * z), z])
        reach = float(np.sqrt(np.sum((n * radii) ** 2)))
        planes.append((n, float(n @ center) + reach * (1.0 - rng.uniform(d0, d1))))
    bow = Noise(seed + 5)
    bow_amp = params["conchoidal"] * smallest

    def cut(p):
        d = None
        for n, o in planes:
            dp = p @ n - o
            d = dp if d is None else np.maximum(d, dp)
        return d + bow_amp * bow.fbm3(p, 1.0 / (smallest * 0.8), 2)
    lo, hi = body.bounds
    cutter = sdf.SDF(cut, (lo - smallest, hi + smallest))
    chip = params["chip_radius"] * smallest
    shape = sdf.intersect(body, cutter, k=chip) if planes else body

    warp_noise = Noise(seed + 11)
    warp_amp = params["warp"] * smallest
    wavelength = float(size.max()) * 0.9

    lo_b, hi_b = body.bounds
    offset = sdf.baked(lambda q: warp_noise.warp3(q, warp_amp, 1.0 / wavelength, 2) - q,
                       lo_b - 0.2 * smallest, hi_b + 0.2 * smallest, cells=40, order=1)

    def warp(p):
        return p + offset(p)
    shape = shape.warp(warp, warp_amp)
    coarse = shape

    # Open joints: planar fissures that taper shut a few decimetres in.
    joint_planes = []
    for _ in range(joints):
        theta = rng.uniform(0, 2 * math.pi)
        z = rng.normal(0, 0.25)
        n = np.array([math.cos(theta), math.sin(theta), z])
        n /= np.linalg.norm(n)
        joint_planes.append((n, float(n @ center) + rng.normal(0, 0.18) * float(np.abs(n) @ radii)))
    j_noise = Noise(seed + 13)
    j_width = params["joint_width_cm"]
    j_depth = params["joint_depth"] * smallest

    n_big = Noise(seed + 21)
    n_fine = Noise(seed + 22)
    n_band = Noise(seed + 24)
    w_amp = params["weathering"] * smallest
    d_amp = params["detail"] * smallest
    s_amp = strata * 0.02 * smallest
    spacing = params["strata_spacing_cm"] * (smallest / 130.0) ** 0.5
    dip = math.radians(params["dip_deg"])
    dip_dir = rng.uniform(0, 2 * math.pi)
    bedding = np.array([math.sin(dip) * math.cos(dip_dir), math.sin(dip) * math.sin(dip_dir), math.cos(dip)])
    base_fn = shape.fn

    def detailed(p):
        d = base_fn(p)
        near = np.abs(d) < (w_amp + d_amp + s_amp + j_depth + 4.0 * j_width)
        if not near.any():
            return d
        q = p[near]
        dd = d[near]
        dd = dd + w_amp * n_big.fbm3(q, 1.0 / (smallest * 0.4), 4, 2.1, 0.5)
        dd = dd + d_amp * n_fine.fbm3(q, 1.0 / (smallest * 0.06), 3, 2.2, 0.55)
        if s_amp > 0:
            h = q @ bedding + 0.3 * spacing * n_band.fbm3(q, 1.0 / (smallest * 0.5), 2)
            frac = h / spacing - np.floor(h / spacing)
            # A sloping tread and a rounded riser: ledges that read at a distance.
            dd = dd + s_amp * (smoothstep(0.0, 0.7, frac) - smoothstep(0.7, 1.0, frac))
        for index, (n, o) in enumerate(joint_planes):
            dist = np.abs(q @ n - o + 0.035 * smallest * j_noise.fbm3(q, 1.0 / (smallest * 0.3), 2))
            near_joint = dist < 2.0 * j_width
            if not near_joint.any():
                continue
            qj = q[near_joint]
            dj = dd[near_joint]
            depth_t = np.clip(1.0 + dj / j_depth, 0.0, 1.0)  # 1 at the surface, 0 at full depth
            # Joints open and close along their length, so they never slice the rock cleanly.
            run = smoothstep(-0.15, 0.25, j_noise.fbm3(qj + 37.0 * (index + 1), 1.0 / (smallest * 0.55), 3))
            width = j_width * (0.45 + 0.55 * depth_t) * run
            groove = width - dist[near_joint]
            # Narrow stretches are shallow too, so closing joints end as scratches, not slits.
            carved = np.maximum(dj, np.minimum(groove, j_depth * run + dj))
            dd[near_joint] = np.where((depth_t > 0.0) & (width > 0.08 * j_width), carved, dj)
        d = d.copy()
        d[near] = dd
        return d
    lo, hi = shape.bounds
    pad = w_amp + d_amp + s_amp
    shape = sdf.SDF(detailed, (lo - pad, hi + pad))

    ground = -sink * size[2]
    floor = sdf.plane((0, 0, -1), -ground)
    shape = sdf.intersect(shape, floor)
    coarse = sdf.intersect(coarse, floor)
    info = {"size": size, "smallest": smallest, "ground": ground, "bedding": bedding, "spacing": spacing,
            "band_noise": n_band}
    return shape, coarse, info


@generator("rock", DEFAULTS, "SDF rocks: boulder, slab, spire, outcrop, pebble (fractured, weathered, sunk)")
def build_rock(spec, params):
    if params["shape"] not in SHAPES:
        raise ValueError(f"rock shape must be one of {sorted(SHAPES)}")
    seed = spec.seed
    shape, coarse, info = _rock_sdf(params, seed)
    lo, hi = shape.bounds
    lo = np.maximum(lo, [-info["size"][0], -info["size"][1], info["ground"] - 2.0])
    # The bounding-ellipsoid area estimate overshoots a fractured rock's: 0.78 lands near the target.
    voxel = params["voxel_cm"] or 0.78 * mesher.voxel_for_triangles(coarse, params["target_triangles"], (lo, hi))
    voxel = max(voxel, float(np.max(hi - lo)) / 400.0)
    mesh = mesher.mesh_sdf(shape, voxel, (lo, hi), slot=params["slot"], max_cells=420)

    p, n = mesh.positions, mesh.normals
    smallest = info["smallest"]
    # R: occlusion from the coarse form (large-scale) times crevice darkening from the full field.
    ao = sdf.ambient_occlusion(coarse, p, n, smallest * 0.2, steps=4, strength=1.1)
    fine = shape.fn(p + n * voxel * 2.5)
    crevice = smoothstep(0.2, 1.0, fine / (voxel * 2.5))
    ground_line = smoothstep(-0.05 * smallest, 0.25 * smallest, p[:, 2])
    ao = ao * (0.6 + 0.4 * crevice) * (0.55 + 0.45 * ground_line)
    # G: convexity of the coarse form at chip scale, so worn edges follow the facets.
    lap = sdf.convexity(coarse, p, max(voxel * 2.0, params["chip_radius"] * smallest * 0.6))
    convex = smoothstep(0.15, 1.2, lap * smallest * 0.05)
    up = np.clip(n[:, 2], 0.0, 1.0)
    patches = Noise(seed + 31).fbm3(p, 1.0 / (smallest * 0.35), 4)
    moss = smoothstep(0.35, 0.85, up) * smoothstep(-0.25, 0.25, patches + 0.25 * (1.0 - convex)) * params["moss"]
    moss = np.maximum(moss, 0.6 * params["moss"] * (1.0 - ground_line) * smoothstep(-0.2, 0.3, patches))
    band_h = p @ info["bedding"] / max(info["spacing"], 1e-6)
    bands = 0.5 + 0.35 * np.sin(band_h * 1.7 + 2.0 * info["band_noise"].fbm3(p, 1.0 / (smallest * 0.8), 2)) + \
        0.15 * Noise(seed + 32).fbm3(p, 1.0 / (smallest * 0.2), 3)
    mesh.colors = np.clip(np.stack([ao, convex, moss, bands], axis=1), 0.0, 1.0)
    extras = {"shape": params["shape"], "voxel_cm": round(voxel, 3), "size_cm": [round(float(x), 1) for x in info["size"]],
              "ground_z_cm": 0.0, "sink_cm": round(-info["ground"], 1)}
    return [Asset(spec.name, mesh, nanite=params["nanite"], collision=params["collision"], pivot="base", extras=extras)]
