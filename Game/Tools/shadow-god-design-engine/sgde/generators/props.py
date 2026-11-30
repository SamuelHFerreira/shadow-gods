"""Hard-surface props: kinds "lathe_prop", "crate" and "barrel".

These are small movable props: each stays well under 50k triangles and is built from bevelled
parts (crisp silhouettes, smooth bevel highlights). Vertex colours, for all three:
R = ambient occlusion (from distances to the prop's own surface, darker near the ground),
G = convexity (edge wear), B = per-part variation (each board, stave or band gets its own
random value; the material tints with it), A = ground dirt (rises from the base with noise).
The pivot is the centre of the footprint at z = 0.
"""
import math

import numpy as np

from .. import parametric as pm
from ..mesh import merge, smoothstep
from ..noise import Noise
from . import Asset, generator


def _finish(mesh, seed, ao_radius, dirt_height, ground=True):
    """Seat the prop on z = 0 (pivot at the base, centred on its footprint) and set the shared
    vertex colours: R AO, G convexity, A ground dirt (B is set per part)."""
    lo, hi = mesh.bounds()
    mesh.translate((-(lo[0] + hi[0]) / 2.0, -(lo[1] + hi[1]) / 2.0, -lo[2]))
    ao = mesh.ambient_occlusion(ao_radius, steps=5, strength=1.2, ground_z=0.0 if ground else None)
    convex = mesh.convexity(smoothing=1)
    span = float(np.max(mesh.bounds()[1] - mesh.bounds()[0]))
    wear = smoothstep(0.02, 0.45, convex * min(3.0, span / 40.0))
    n = Noise(seed + 101).fbm3(mesh.positions, 1.0 / 35.0, 3)
    dirt = 1.0 - smoothstep(0.0, dirt_height, mesh.positions[:, 2] + 0.35 * dirt_height * n)
    mesh.colors[:, 0] = np.clip(ao, 0.0, 1.0)
    mesh.colors[:, 1] = np.clip(wear, 0.0, 1.0)
    mesh.colors[:, 3] = np.clip(dirt * (0.7 + 0.3 * n), 0.0, 1.0)
    return mesh


# ------------------------------------------------------------------------------- lathe_prop

LATHE_DEFAULTS = {
    "profile": [[0, 0], [16, 0], [17, 3], [14, 6], [10, 14], [11, 22], [20, 34], [24, 48], [22, 60], [15, 70],
                [13, 76], [16, 80], [16, 83], [0, 83]],
    "smooth_samples": 6,       # Catmull-Rom samples per profile segment (0 keeps the polyline)
    "segments": 64,
    "crease_deg": 40.0,
    "wall_cm": 0.0,            # > 0 hollows the top into a vessel with this wall
    "fluting": {"count": 0, "depth": 0.04, "z_range": [0, 0]},
    "bands": [],               # [{"z": cm, "height": cm, "proud": cm, "slot": "Metal_BrassPolished"}]
    "slot": "Stone_Limestone",
    "nanite": False,
    "collision": "simple",
}


def _smooth_profile(points, samples):
    pts = np.asarray(points, np.float64)
    if samples <= 1 or len(pts) < 3:
        return pts
    out = pm.catmull_rom(pts, samples)
    out[:, 0] = np.maximum(out[:, 0], 0.0)
    # Keep exact zero radius at the poles so the surface closes.
    if pts[0, 0] == 0:
        out[0, 0] = 0.0
    if pts[-1, 0] == 0:
        out[-1, 0] = 0.0
    return out


def _hollow(profile, wall):
    """Turn an outer silhouette (ending at the rim, r > 0) into a vessel: a rounded lip, then the
    inner wall offset by `wall` going back down to a floor."""
    outer = profile[profile[:, 0] > 0] if profile[-1, 0] == 0 else profile
    outer = np.vstack([profile[:1], outer]) if profile[0, 0] == 0 else outer
    d = np.gradient(outer, axis=0)
    d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)
    inward = np.stack([-d[:, 1], d[:, 0]], 1)  # left of the upward path points into the solid
    inner = outer + inward * wall
    inner = inner[inner[:, 1] >= wall * 1.5]
    inner[:, 0] = np.maximum(inner[:, 0], 0.0)
    rim_outer = outer[-1]
    lip = [rim_outer + [-(wall * 0.5) * (1 - math.cos(a)), wall * 0.5 * math.sin(a)] for a in np.linspace(0, math.pi, 7)[1:-1]]
    floor = [[0.0, inner[0, 1] if len(inner) else wall * 1.5]]
    return np.vstack([outer, lip, inner[::-1], floor])


@generator("lathe_prop", LATHE_DEFAULTS, "turned props from a radius profile: urns, balusters, columns, vessels, finials")
def build_lathe(spec, params):
    rng = np.random.default_rng(spec.seed)
    profile = _smooth_profile(params["profile"], int(params["smooth_samples"]))
    if params["wall_cm"] > 0:
        profile = _hollow(profile, float(params["wall_cm"]))
    flute = params.get("fluting") or {}
    modulate = None
    if flute.get("count", 0) > 0:
        count, depth = int(flute["count"]), float(flute["depth"])
        z0, z1 = flute.get("z_range", [0, 0])

        def fluting(theta, z, r):
            inside = smoothstep(z0, z0 + 3.0, z) * (1.0 - smoothstep(z1 - 3.0, z1, z))
            groove = np.abs(np.sin(theta * count / 2.0)) ** 0.5
            return 1.0 - depth * inside * (1.0 - groove)
        modulate = fluting
    body = pm.lathe(profile, int(params["segments"]), slot=params["slot"], crease_deg=params["crease_deg"], modulate=modulate)
    body.colors[:, 2] = rng.random()
    parts = [body]
    prof = np.asarray(profile)
    for band in params["bands"]:
        z, h, proud = float(band["z"]), float(band["height"]), float(band.get("proud", 0.6))
        zs = np.linspace(z - h / 2.0, z + h / 2.0, 6)
        rs = np.interp(zs, prof[:, 1], prof[:, 0])
        ring = np.vstack([np.column_stack([rs - 0.3, zs])[::1][:1],
                          np.column_stack([rs + proud, zs]),
                          np.column_stack([rs - 0.3, zs])[-1:]])
        ring = np.vstack([ring, ring[:1]])
        band_mesh = pm.lathe(ring, int(params["segments"]), slot=band.get("slot", "Metal_BrassPolished"), crease_deg=50.0)
        band_mesh.colors[:, 2] = rng.random()
        parts.append(band_mesh)
    mesh = merge(parts)
    height = float(prof[:, 1].max())
    _finish(mesh, spec.seed, ao_radius=max(4.0, height * 0.08), dirt_height=max(6.0, height * 0.15))
    return [Asset(spec.name, mesh, nanite=params["nanite"], collision=params["collision"], pivot="base")]


# ------------------------------------------------------------------------------------ barrel

BARREL_DEFAULTS = {
    "height_cm": 92.0,
    "end_radius_cm": 25.0,
    "bulge_radius_cm": 30.0,
    "staves": 18,
    "stave_thickness_cm": 2.2,
    "stave_gap_cm": 0.25,
    "bevel_cm": 0.45,
    "hoops": [0.07, 0.25, 0.75, 0.93],   # height fractions
    "hoop_width_cm": 4.5,
    "hoop_thickness_cm": 0.5,
    "chime_cm": 3.2,                     # how far the heads sit inside the stave ends
    "head_boards": 4,
    "bung": True,
    "jitter": 1.0,                       # 0 = factory-perfect staves
    "wood_slot": "Wood_Tarred",
    "iron_slot": "Metal_IronCast",
    "nanite": False,
    "collision": "simple",
}


def _barrel_radius(z, height, r_end, r_bulge):
    t = 2.0 * z / height - 1.0
    return r_end + (r_bulge - r_end) * (1.0 - t * t)


@generator("barrel", BARREL_DEFAULTS, "coopered barrel: bevelled staves, iron hoops, boarded heads, bung")
def build_barrel(spec, params):
    rng = np.random.default_rng(spec.seed)
    H = float(params["height_cm"])
    r_end, r_bulge = float(params["end_radius_cm"]), float(params["bulge_radius_cm"])
    n = int(params["staves"])
    t = float(params["stave_thickness_cm"])
    jitter = float(params["jitter"])
    parts = []
    step = 2.0 * math.pi / n
    for i in range(n):
        half_angle = (step - params["stave_gap_cm"] / r_bulge) / 2.0 * (1.0 + jitter * rng.normal(0, 0.04))
        width = 2.0 * r_bulge * half_angle
        stave = pm.bevel_box((t, width, H), radius=params["bevel_cm"], segments=4, slot=params["wood_slot"],
                             flat_cells=(1, 2, 18))
        p = stave.positions
        theta0 = i * step + jitter * rng.normal(0, 0.006)
        sink = jitter * rng.normal(0, 0.12)
        z = p[:, 2] + H / 2.0 + jitter * rng.normal(0, 0.15)
        z = np.clip(z, 0.0, H + 0.4)
        radius = _barrel_radius(np.clip(z, 0, H), H, r_end, r_bulge) + p[:, 0] - t / 2.0 + sink
        angle = theta0 + p[:, 1] / (width / 2.0) * half_angle
        stave.positions = np.stack([radius * np.cos(angle), radius * np.sin(angle), z], 1)
        stave.compute_normals(35.0)
        stave.box_uvs()
        stave.colors[:, 2] = rng.random()
        parts.append(stave)
    # Hoops: rings that follow the bulge, slightly sunk into the staves.
    hw, ht = float(params["hoop_width_cm"]), float(params["hoop_thickness_cm"])
    for k, frac in enumerate(params["hoops"]):
        zc = frac * H + jitter * rng.normal(0, 0.3)
        zs = np.linspace(zc - hw / 2.0, zc + hw / 2.0, 7)
        rs = _barrel_radius(zs, H, r_end, r_bulge)
        outer = np.column_stack([rs + ht, zs])
        fillet = 0.25
        profile = np.vstack([[rs[0] - 0.2, zs[0]], [rs[0] + ht - fillet, zs[0]], outer[1:-1], [rs[-1] + ht - fillet, zs[-1]], [rs[-1] - 0.2, zs[-1]]])
        ring = np.vstack([profile, profile[:1]])
        hoop = pm.lathe(ring, 72, slot=params["iron_slot"], crease_deg=45.0, start_deg=rng.uniform(0, 360))
        hoop.colors[:, 2] = rng.random()
        parts.append(hoop)
        # A rivet where the hoop's ends overlap.
        rivet_angle = math.radians(rng.uniform(0, 360))
        rr = _barrel_radius(zc, H, r_end, r_bulge) + ht
        rivet = pm.lathe([[0, 0], [0.9, 0], [0.75, 0.45], [0, 0.6]], 12, slot=params["iron_slot"], crease_deg=60.0)
        rivet.rotate("y", 90.0)
        rivet.rotate("z", math.degrees(rivet_angle))
        rivet.translate([rr * math.cos(rivet_angle) - 0.1 * math.cos(rivet_angle), rr * math.sin(rivet_angle), zc])
        parts.append(rivet)
    # Heads: boards clipped to the inner circle, set into the chime at both ends.
    chime = float(params["chime_cm"])
    boards = int(params["head_boards"])
    for z_head, flip in ((chime, True), (H - chime - t, False)):
        r_in = _barrel_radius(z_head, H, r_end, r_bulge) - t + 0.6
        edges = np.linspace(-r_in, r_in, boards + 1)
        for b in range(boards):
            y0, y1 = edges[b] + 0.12, edges[b + 1] - 0.12
            ys = np.linspace(y0, y1, 10)
            xs = np.sqrt(np.maximum(r_in * r_in - ys * ys, 0.0))
            # Up the right edge, back down the left: counter-clockwise.
            poly = np.vstack([np.column_stack([xs, ys]), np.column_stack([-xs, ys])[::-1]])
            board = pm.extrude(poly, t, bevel=0.35, bevel_segments=2, slot=params["wood_slot"])
            board.translate([0, 0, z_head])
            board.colors[:, 2] = rng.random()
            parts.append(board)
    if params["bung"]:
        bung = pm.lathe([[0, 0], [2.2, 0], [2.0, 1.2], [0, 1.4]], 16, slot=params["wood_slot"], crease_deg=50.0)
        bung.rotate("y", 90.0)
        angle = step * 0.5
        rr = r_bulge - 0.6
        bung.rotate("z", math.degrees(angle))
        bung.translate([rr * math.cos(angle), rr * math.sin(angle), H / 2.0])
        bung.colors[:, 2] = rng.random()
        parts.append(bung)
    mesh = merge(parts)
    _finish(mesh, spec.seed, ao_radius=9.0, dirt_height=22.0)
    return [Asset(spec.name, mesh, nanite=params["nanite"], collision=params["collision"], pivot="base",
                  extras={"height_cm": H, "radius_cm": r_bulge})]


# ------------------------------------------------------------------------------------- crate

CRATE_DEFAULTS = {
    "size_cm": [110.0, 75.0, 70.0],
    "board_width_cm": 15.0,
    "board_thickness_cm": 2.2,
    "frame_width_cm": 9.0,
    "frame_thickness_cm": 2.6,
    "bevel_cm": 0.45,
    "brace": True,
    "iron_corners": True,
    "jitter": 1.0,
    "wood_slot": "Wood_Weathered",
    "iron_slot": "Metal_IronCast",
    "nanite": False,
    "collision": "simple",
}


def _place(mesh, origin, a, b, n):
    """Map a part built in local (x along a, y along b, z along n) onto a face."""
    m = np.eye(4)
    m[:3, 0], m[:3, 1], m[:3, 2] = a, b, n
    m[:3, 3] = origin
    return mesh.transform(m)


@generator("crate", CRATE_DEFAULTS, "cargo crate: plank panels, proud frames and braces, iron corner brackets")
def build_crate(spec, params):
    rng = np.random.default_rng(spec.seed)
    sx, sy, sz = (float(v) for v in params["size_cm"])
    t = float(params["board_thickness_cm"])
    fw, ft = float(params["frame_width_cm"]), float(params["frame_thickness_cm"])
    bev = float(params["bevel_cm"])
    jitter = float(params["jitter"])
    wood, iron = params["wood_slot"], params["iron_slot"]
    half = np.array([sx, sy, sz]) / 2.0
    parts = []
    X, Y, Z = np.eye(3)
    # Faces: (outward normal, in-plane a (board direction), b, size along a, size along b, inset).
    faces = [
        (X, Y, Z, sy, sz, 0.0), (-X, -Y, Z, sy, sz, 0.0),
        (Y, -X, Z, sx - 2 * t, sz, t), (-Y, X, Z, sx - 2 * t, sz, t),
        (Z, X, Y, sx - 2 * t, sy - 2 * t, t), (-Z, X, -Y, sx - 2 * t, sy - 2 * t, t),
    ]
    for normal, a, b, la, lb, inset in faces:
        center = normal * half[np.argmax(np.abs(normal))]
        if not np.allclose(np.cross(a, b), normal):
            b = -b
        corner = center - a * la / 2.0 - b * lb / 2.0
        panel = pm.planks(la, lb, board_width=params["board_width_cm"], thickness=t, gap=0.45, bevel=bev,
                          board_length=(la * 1.2, la * 1.3), jitter_height=0.15 * jitter, jitter_angle=0.25 * jitter,
                          seed=int(rng.integers(1 << 30)), slot=wood, stagger=False)
        panel.translate([0, 0, -t])
        parts.append(_place(panel, corner, a, b, normal))
        # Frame battens around the border, proud of the panel.
        frame = []
        for (ca, cb, la_, lb_) in ((la / 2.0, fw / 2.0, la, fw), (la / 2.0, lb - fw / 2.0, la, fw),
                                   (fw / 2.0, lb / 2.0, fw, lb - 2 * fw), (la - fw / 2.0, lb / 2.0, fw, lb - 2 * fw)):
            batten = pm.bevel_box((la_, lb_, ft), radius=bev * 1.4, segments=4, slot=wood, center=(ca, cb, ft / 2.0))
            batten.colors[:, 2] = rng.random()
            frame.append(batten)
        if params["brace"] and abs(normal[2]) < 0.5:
            dx, dy = la - 2 * fw, lb - 2 * fw
            length = math.hypot(dx, dy) - fw * 0.6
            brace = pm.bevel_box((length, fw * 0.9, ft * 0.9), radius=bev * 1.4, segments=4, slot=wood)
            brace.rotate("z", math.degrees(math.atan2(dy, dx)) * (1 if rng.random() < 0.5 else -1))
            brace.translate([la / 2.0, lb / 2.0, ft * 0.45])
            brace.colors[:, 2] = rng.random()
            frame.append(brace)
        parts.append(_place(merge(frame), corner, a, b, normal))
    if params["iron_corners"]:
        plate = 11.0
        for cx in (-1, 1):
            for cy in (-1, 1):
                for cz in (-1, 1):
                    corner = np.array([cx, cy, cz]) * (half + ft)
                    for axis in range(3):
                        size = np.full(3, plate)
                        size[axis] = 0.45
                        offset = -np.sign(corner) * (plate / 2.0 - 0.6)
                        offset[axis] = 0.2 * np.sign(corner[axis])
                        bracket = pm.bevel_box(size, radius=0.2, segments=2, slot=iron, center=corner + offset)
                        bracket.colors[:, 2] = rng.random()
                        parts.append(bracket)
                        # Two rivets per plate.
                        for k in range(2):
                            rivet = pm.lathe([[0, 0], [0.8, 0], [0.65, 0.4], [0, 0.55]], 10, slot=iron, crease_deg=60.0)
                            normal = np.zeros(3)
                            normal[axis] = np.sign(corner[axis])
                            # Orient the rivet's +Z along the plate normal.
                            if axis == 0:
                                rivet.rotate("y", 90.0 * normal[0])
                            elif axis == 1:
                                rivet.rotate("x", -90.0 * normal[1])
                            elif normal[2] < 0:
                                rivet.rotate("x", 180.0)
                            spot = corner + offset * (0.4 + 0.5 * k)
                            spot[axis] = corner[axis] + normal[axis] * 0.4
                            rivet.translate(spot)
                            parts.append(rivet)
    mesh = merge(parts)
    mesh.translate([0, 0, half[2] + ft])
    _finish(mesh, spec.seed, ao_radius=10.0, dirt_height=18.0)
    return [Asset(spec.name, mesh, nanite=params["nanite"], collision=params["collision"], pivot="base",
                  extras={"size_cm": [sx + 2 * ft, sy + 2 * ft, sz + 2 * ft]})]
