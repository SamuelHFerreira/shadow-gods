"""arch_kit's culture pieces for Ashveil, Tidemarch and the Sunwound (no generator kind here; they
register into arch_kit.PIECES). Sizes come from each GDD document's architecture-kit table.

Ashveil (GDD continent-03): gallery_ledge, lift_cage.
Tidemarch (GDD continent-06): bow_house, smock_mill, humpback_bridge, revetment_segment.
Sunwound (GDD continent-07): gold_wall_panel, tooth_column, tribute_stair.
"""
import math

import numpy as np

from .. import parametric as pm
from ..mesh import Mesh, merge, smoothstep
from ..noise import Noise
from . import airship_parts as ap
from . import arch_bake as B
from . import arch_masonry as M
from . import arch_parts as P
from . import arch_wall as W
from .arch_kit import piece, _opening, _std_bands
from . import deep_merge


# ================================================================================== helpers

def bend_arc(mesh, radius, concave=True):
    """Bend a straight piece (running along Y, face +X) round a circle of `radius` cm: concave
    (its face looks towards the circle's centre, which lies on +X) or convex. Y becomes arc
    length; the origin stays put."""
    sign = 1.0 if concave else -1.0
    centre = np.array([sign * radius, 0.0])

    def path(u):
        a = np.asarray(u, np.float64) / radius
        if concave:
            pts = centre + radius * np.stack([-np.cos(a), np.sin(a)], 1)
            nrm = np.stack([np.cos(a), -np.sin(a)], 1)
        else:
            pts = centre + radius * np.stack([np.cos(a), np.sin(a)], 1)
            nrm = np.stack([np.cos(a), np.sin(a)], 1)
        return pts, nrm
    return M.wall_to_world(mesh, path)


def place_wall(res_mesh, yaw_deg, offset):
    """A wall built facing +X, rotated to face yaw_deg and moved by offset."""
    m = res_mesh.copy()
    m.rotate("z", yaw_deg)
    return m.translate(offset)


def _build_wall(width, height, thick, st, slots, openings=(), bands=(), faces="front", domain=None, masonry=None, seed_add=0,
                end_tags=("domain", "domain"), core_faces=True):
    mas = deep_merge(st["masonry"], masonry or {})
    mas["seed"] = int(mas.get("seed", 1)) + seed_add
    cfg = {"width": width, "height": height, "thickness": thick, "openings": list(openings), "bands": list(bands),
           "masonry": mas, "faces": faces, "domain": domain, "end_tags": end_tags, "core_faces": core_faces}
    return W.build_wall(cfg, slots)


def _timber_pile(x, y, z0, z1, radius, slot, seed, lean=0.0):
    rng = np.random.default_rng(abs(int(seed)))
    n = 9
    zs = np.linspace(z0, z1, n)
    r = radius * (1.0 + 0.06 * rng.normal(0, 1, n))
    top = [[0.0, z1 + 4.0], [radius * 0.55, z1 + 2.0]]
    prof = np.vstack([[[0.0, z0]], np.stack([r, zs], 1), top[::-1][::-1]])
    m = pm.lathe(prof, 12, slot=slot, crease_deg=60.0)
    m.positions[:, 0] += x + lean * (m.positions[:, 2] - z0)
    m.positions[:, 1] += y
    m.colors[:, 2] = rng.random()
    return m


# ============================================================================ Ashveil: ledge

@piece("gallery_ledge")
def gallery_ledge(spec, p, st, slots):
    """A gallery ledge module round Ballast's shaft (GDD: 12 m of arc, 15 m deep, corbels every
    3 m projecting 1.2 m, a 1.0 m iron rail on a 0.4 m kerb). The void is on +X: the ledge edge
    (radius_cm from the shaft axis, which lies on +X) curves round it; the deck runs back 15 m
    to where the tier facades stand. Fields: arc_cm, depth_cm, radius_cm, deck_cm (slab),
    corbel_spacing_cm, corbel_projection_cm, corbel_cm (height), wall_below_cm, kerb_cm, rail_cm."""
    arc = float(p.get("arc_cm", 1200.0))
    depth = float(p.get("depth_cm", 1500.0))
    radius = float(p.get("radius_cm", 3750.0))
    slab = float(p.get("deck_cm", 70.0))
    spacing = float(p.get("corbel_spacing_cm", 300.0))
    proj = float(p.get("corbel_projection_cm", 120.0))
    corbel_h = float(p.get("corbel_cm", 230.0))
    below = float(p.get("wall_below_cm", 420.0))
    parts = []
    # The deck: flags in courses along the arc, mapped round the shaft.
    flags = []
    fl = float(p.get("flag_cm", 75.0))
    rows = int(math.ceil(depth / fl))
    rng_seed = int(st["masonry"]["seed"])
    for i in range(rows):
        d0, d1 = i * fl, min((i + 1) * fl, depth)
        r_mid = radius + 0.5 * (d0 + d1)
        # Flags shorten towards the edge so joints stay radial-ish; the pattern repeats per module.
        n = max(1, int(round(arc * r_mid / radius / fl)))
        for k in range(n):
            s0 = -arc / 2.0 + arc * k / n + 0.5
            s1 = -arc / 2.0 + arc * (k + 1) / n - 0.5
            jitter = 0.25 * (M.hash01(rng_seed, i, k) - 0.5)
            poly = np.array([[s0, d0 + 0.5], [s1, d0 + 0.5], [s1, d1 - 0.5], [s0, d1 - 0.5]])
            tags = np.array(["joint", "domain" if k == n - 1 else "joint", "joint", "domain" if k == 0 else "joint"], dtype=object)
            if i == 0:
                tags[0] = "joint"
            pos, f, uv = M.prism(poly, tags, 12.0, 1.2, proud=jitter, back=False, uv_origin=(s0, d0))
            flags.append((pos, f, uv, M.hash01(rng_seed, i, k, 2)))
    deck = M.prisms_to_mesh(flags, slots["paving"])
    # Deck frame (x up, u along the arc, v back from the edge) -> polar round the shaft axis.
    x, u, v = deck.positions[:, 0], deck.positions[:, 1], deck.positions[:, 2]
    a = u / radius
    rr = radius + v
    deck.positions = np.column_stack([radius - rr * np.cos(a), rr * np.sin(a), x])
    deck.compute_normals(30.0)
    parts.append(deck)
    # The slab's edge face (fascia) and the corbel table under it, in the style's masonry.
    fascia = _build_wall(arc, slab + 30.0, 60.0, st, slots, bands=[{"v": slab - 2.0, "height": 32.0, "kind": "band", "proud": 6.0}])
    fm = fascia.mesh().translate((0.0, 0.0, -slab - 30.0 + 0.0))
    parts.append(bend_arc(fm, radius))
    # The shaft wall below, set back by the corbels' projection, carrying the corbels.
    wall = _build_wall(arc, below, 80.0, st, slots, masonry={"bond": "rubble", "course_cm": 46.0, "course_jitter": 0.3,
                                                              "length_cm": [50.0, 120.0], "proud_cm": 4.0, "chamfer_cm": 5.0}, seed_add=5)
    wm = wall.mesh().translate((0.0, 0.0, -slab - 30.0 - below))
    parts.append(bend_arc(wm, radius + proj, concave=True).translate((-proj, 0.0, 0.0)))
    n_c = max(1, int(round(arc / spacing)))
    for k in range(n_c):
        s = -arc / 2.0 + (k + 0.5) * arc / n_c
        c = P.corbel_mesh("stepped", float(p.get("corbel_width_cm", 95.0)), proj, corbel_h, slots["trim"], 4,
                          float(st["masonry"]["chamfer_cm"]), rng_seed + k)
        c.translate((-proj, 0.0, -slab - 30.0))
        ang = s / radius
        c.rotate("z", -math.degrees(ang))
        c.translate((radius - radius * math.cos(ang) - (-0.0), radius * math.sin(ang), 0.0))
        # rotate about the shaft axis: place the corbel's wall face on the set-back circle.
        parts.append(c)
    # Rail parapet on a kerb along the edge.
    rail, _, _ = P.parapet_mesh({"kind": "rail", "width_cm": arc, "kerb_cm": float(p.get("kerb_cm", 40.0)),
                                 "rail_cm": float(p.get("rail_cm", 100.0)), "kerb_depth_cm": 45.0, "hazard": p.get("hazard", False)}, st, slots)
    parts.append(bend_arc(rail.translate((-1.0, 0.0, 0.0)), radius))
    mesh = merge(parts)
    ang = arc / 2.0 / radius
    ends = [(radius - radius * math.cos(ang), -radius * math.sin(ang)), (radius - radius * math.cos(ang), radius * math.sin(ang))]
    sockets = [B.socket("Bay_L", (ends[0][0], ends[0][1], 0.0), (0, -math.degrees(ang), 0), "snap"),
               B.socket("Bay_R", (ends[1][0], ends[1][1], 0.0), (0, math.degrees(ang), 0), "snap"),
               B.socket("Deck", (-depth / 2.0, 0.0, 0.0), (0, 0, 0), "level"),
               B.socket("Facades", (-depth, 0.0, 0.0), (0, 180, 0), "attach")]
    return mesh, sockets, {"collision": "complex", "a_mode": "ash", "ground_z": None, "batter": False, "ao_large": 90.0,
                           "extras": {"arc_deg": round(math.degrees(arc / radius), 3), "radius_cm": radius}}


# ========================================================================= Ashveil: lift cage

@piece("lift_cage")
def lift_cage(spec, p, st, slots):
    """A Ballast tier-lift cage (GDD: 5 x 4 x 3 m, riveted, sulphur hazard bands, runs in a 6 m wall
    slot). Width (Y) 500, depth (X) 400, height 300; the gate faces +X. Fields: width_cm,
    depth_cm, height_cm, bar_pitch_cm, guide_rails (the slot's rails, true), lamp."""
    w, d, h = float(p.get("width_cm", 500.0)), float(p.get("depth_cm", 400.0)), float(p.get("height_cm", 300.0))
    iron, plate = slots["metal"], slots.get("plate", "Metal_IronCast")
    hazard = slots["accent"]
    parts = []
    angle = np.array([[0.0, 0.0], [9.0, 0.0], [9.0, 1.2], [1.2, 1.2], [1.2, 9.0], [0.0, 9.0]])
    # Corner posts (angle iron), the base frame and top frame (channels), mid rails.
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            path = np.array([[sx * d / 2.0, sy * w / 2.0, 0.0], [sx * d / 2.0, sy * w / 2.0, h]])
            post = ap.sweep(path[None], angle - 4.5, up=np.array([sx, 0.0, 0.0]), slot=iron, flat=True)
            parts.append(post)
    for z, size in ((11.0, 22.0), (h - 9.0, 18.0), (h * 0.52, 12.0)):
        ring = np.array([[d / 2, -w / 2, z], [d / 2, w / 2, z], [-d / 2, w / 2, z], [-d / 2, -w / 2, z], [d / 2, -w / 2, z]])
        for a0, a1 in zip(ring[:-1], ring[1:]):
            parts.append(ap.sweep(np.stack([a0, a1])[None], ap.rect_profile(10.0, size, 0.5), up=ap.UP, slot=iron, flat=True))
    # Floor plate and roof plate with the lifting yoke and shackle.
    parts.append(W.box_xuv(-d / 2 + 2, d / 2 - 2, -w / 2 + 2, w / 2 - 2, 0.0, 6.0, plate, chamfer=0.6).rotate("z", 0.0))
    floor_studs = [(x, y, 6.0) for x in np.arange(-d / 2 + 20, d / 2 - 10, 30.0) for y in np.arange(-w / 2 + 20, w / 2 - 10, 30.0)]
    tread = ap.boxes(floor_studs, [10.0, 2.0, 0.6], [ap.rot("z", 45 * ((i % 2) * 2 - 1)) for i in range(len(floor_studs))], plate)
    parts.append(tread)
    parts.append(W.box_xuv(-d / 2 - 2, d / 2 + 2, -w / 2 - 2, w / 2 + 2, h, h + 5.0, plate, chamfer=0.5))
    yoke = ap.i_beam_profile(30.0, 18.0, 2.0, 2.4)
    for y in (-w * 0.18, w * 0.18):
        parts.append(ap.sweep(np.array([[[-d / 2 + 10, y, h + 20.0], [d / 2 - 10, y, h + 20.0]]]), yoke, up=ap.UP, slot=iron, flat=True))
    parts.append(ap.sweep(np.array([[[0.0, -w * 0.3, h + 40.0], [0.0, w * 0.3, h + 40.0]]]), yoke, up=ap.UP, slot=iron, flat=True))
    sh = np.linspace(0, 2 * np.pi, 20)
    shackle = np.stack([np.zeros(20), 9.0 * np.cos(sh), h + 70.0 + 16.0 * np.sin(sh)], 1)
    parts.append(W.ring_tube(shackle, 3.2, 8, slot=iron))
    links = []
    for k in range(5):
        t_ = np.linspace(0, 2 * np.pi, 12)
        r_ = np.stack([np.zeros(12), 5.5 * np.cos(t_), h + 100.0 + k * 22.0 + 12.0 * np.sin(t_)], 1)
        if k % 2:
            r_ = r_[:, [1, 0, 2]]
        links.append(W.ring_tube(r_, 2.6, 6, slot=iron))
    parts += links
    # Walls: vertical bars on the back and sides, a scissor gate on the front.
    pitch = float(p.get("bar_pitch_cm", 14.0))
    bars = []
    for y in np.arange(-w / 2 + pitch, w / 2 - pitch / 2, pitch):
        bars.append(np.array([[-d / 2 + 1.0, y, 22.0], [-d / 2 + 1.0, y, h - 18.0]]))
    for sy in (-1.0, 1.0):
        for x in np.arange(-d / 2 + pitch, d / 2 - pitch / 2, pitch):
            bars.append(np.array([[x, sy * (w / 2 - 1.0), 22.0], [x, sy * (w / 2 - 1.0), h - 18.0]]))
    parts.append(ap.tubes(np.stack(bars), 1.1, 6, slot=iron))
    gate = []
    n_g = 10
    g0, g1 = -w / 2 + 25.0, w / 2 - 25.0
    for k in range(n_g + 1):
        y = g0 + (g1 - g0) * k / n_g
        gate.append(np.array([[d / 2 + 2.0, y, 22.0], [d / 2 + 2.0, y, h - 18.0]]))
    for k in range(n_g):
        ya, yb = g0 + (g1 - g0) * k / n_g, g0 + (g1 - g0) * (k + 1) / n_g
        for zz in np.arange(22.0, h - 18.0 - 30.0, 60.0):
            gate.append(np.array([[d / 2 + 3.0, ya, zz], [d / 2 + 3.0, yb, zz + 60.0]]))
            gate.append(np.array([[d / 2 + 3.0, yb, zz], [d / 2 + 3.0, ya, zz + 60.0]]))
    parts.append(ap.tubes(np.stack([ap.resample(g, 2) for g in gate]), 0.9, 4, slot=iron))
    # Riveted gusset plates in the corners, rivet rows along the frames.
    rivets = []
    for z in (11.0, h - 9.0):
        for y in np.arange(-w / 2 + 12, w / 2 - 6, 12.0):
            rivets.append((d / 2 + 5.2, y, z + 5.0))
            rivets.append((d / 2 + 5.2, y, z - 5.0))
    parts.append(W.domes(rivets, 1.1, iron))
    # Sulphur hazard bands on the base frame's front and the gate's head rail.
    for z0, z1 in ((2.0, 20.0), (h - 16.0, h - 2.0)):
        hz = P._hazard_strip(-w / 2, w / 2, z0, z1, d / 2 + 5.4, {"accent": hazard, "metal": iron}, 30.0)
        parts.append(hz)
    # Guide shoes on both sides, and the slot's guide rails (I-beams) above and below.
    for sy in (-1.0, 1.0):
        for z in (30.0, h - 30.0):
            parts.append(W.box_xuv(-24.0, 24.0, sy * (w / 2 + 1.0), sy * (w / 2 + 16.0), z - 18.0, z + 18.0, iron, chamfer=1.0)
                         if sy > 0 else W.box_xuv(-24.0, 24.0, -w / 2 - 16.0, -w / 2 - 1.0, z - 18.0, z + 18.0, iron, chamfer=1.0))
        if p.get("guide_rails", True):
            rail = ap.i_beam_profile(20.0, 16.0, 2.0, 2.2)
            yv = sy * (w / 2 + 26.0)
            parts.append(ap.sweep(np.array([[[0.0, yv, -150.0], [0.0, yv, h + 200.0]]]), rail, up=np.array([0.0, 1.0, 0.0]), slot=iron, flat=True))
    # A caged lamp under the roof.
    if p.get("lamp", True):
        lm, light = P.wall_lamp(slots, {"u": 0.0, "v": h - 16.0, "reach_cm": 30.0, "cage_cm": 18.0}, st)
        lm.rotate("z", 180.0).translate((-d / 2 + 4.0, 0.0, 0.0))
        parts.append(lm)
    mesh = merge(parts)
    sockets = [B.socket("Floor", (0.0, 0.0, 6.0), (0, 0, 0), "level"), B.socket("Gate", (d / 2 + 4.0, 0.0, 6.0), (0, 0, 0), "door"),
               B.socket("Hoist", (0.0, 0.0, h + 70.0), (0, 0, 0), "attach"), B.socket("Light_0", (-d / 2 + 34.0, 0.0, h - 40.0), (0, 0, 0), "light")]
    return mesh, sockets, {"collision": "complex", "batter": False, "ground_z": None, "ao_small": 3.0, "ao_large": 70.0}


# ====================================================================== Tidemarch: bow-house

def _cone_cover(rad, eaves, pitch, covering, slot, seed, a0=0.0, a1=2 * math.pi, apex_z=None):
    """Covering units on a (part) cone round Z: base radius rad + eaves, rising at pitch; the
    angle range a0..a1 (radians, from +X towards +Y)."""
    unit, w, ln, expo, th, lift = P.COVERINGS[covering]
    template = P._tile_template(unit, w, ln, th)
    template.set_slot(slot)
    slant = (rad + eaves) / math.cos(pitch)
    mats, vals = [], []
    rng = np.random.default_rng(seed)
    t, k = 0.0, 0
    span = a1 - a0
    while t < slant - expo * 0.6:
        rr = (rad + eaves) * (1.0 - t / slant)
        z = -eaves * math.tan(pitch) + t * math.sin(pitch)
        n = max(2, int(round(span * rr / (w * 0.92))))
        for i in range(n):
            a = a0 + span * (i + 0.5 * (k % 2) + 0.25) / n
            if not (a0 - 1e-6 <= a <= a1 + 1e-6):
                continue
            out = np.array([math.cos(a), math.sin(a), 0.0])
            tdir = -out * math.cos(pitch) + np.array([0.0, 0.0, math.sin(pitch)])
            sdir = np.array([-math.sin(a), math.cos(a), 0.0])
            ndir = np.cross(sdir, tdir)
            rot = np.stack([sdir, tdir, ndir], 1) @ ap.rot("x", -math.degrees(math.atan2(lift, ln))) @ ap.rot("z", rng.normal(0, 0.6))
            m = np.eye(4)
            m[:3, :3] = rot @ np.diag([min(1.0, span * rr / n / w * 1.06), 1.0, 1.0])
            m[:3, 3] = out * rr + np.array([0.0, 0.0, z]) + ndir * 6.0
            mats.append(m)
            vals.append(rng.random())
        t += expo
        k += 1
    cover = ap.instance(template, np.stack(mats))
    cover.colors[:, 2] = np.repeat(np.asarray(vals), template.n_vertices)
    return cover


@piece("bow_house")
def bow_house(spec, p, st, slots):
    """A Moonhythe bow-house (GDD: 6 m wide x 12 m deep, two storeys of 3 m on 1.5 m piles, a bow
    end of radius 3 m to the west, the door 1.1 x 2.1 m at the landward end up a 1.5 m stair,
    a boat-ring at the door, black glazed pantiles at 40-45 degrees, battered 1-2 degrees
    landward). The landward gable faces +X (the lane); the bow points -X. Fields: width_cm,
    length_cm, storey_cm, storeys, piles_cm, pitch_deg, batter_deg, chimney, tide_cm (salt line
    on the piles above the canal bed)."""
    width = float(p.get("width_cm", 600.0))
    length = float(p.get("length_cm", 1200.0))
    storey = float(p.get("storey_cm", st["storey_cm"]))
    n_st = int(p.get("storeys", 2))
    piles = float(p.get("piles_cm", 150.0))
    pitch = math.radians(float(p.get("pitch_deg", st["roof"].get("pitch_deg", 42.0))))
    thick = float(p.get("thickness_cm", st["wall_cm"]))
    r_bow = width / 2.0
    x_east = length / 2.0
    x_bow = -length / 2.0 + r_bow
    wall_h = storey * n_st
    parts = []
    floors = [storey * (k + 1) for k in range(n_st - 1)]
    bands = _std_bands(st, {"cornice": True}, wall_h, floors)
    rise = r_bow * math.tan(pitch)
    # East (landward) gable wall with the door, a window beside it and gable windows above.
    gable_dom = [[-width / 2, 0.0], [width / 2, 0.0], [width / 2, wall_h], [0.0, wall_h + rise], [-width / 2, wall_h]]
    ops = [_opening(st, "door", {"u": -width * 0.18, "bottom": 0.0}), _opening(st, "window", {"u": width * 0.22})]
    for k in range(1, n_st):
        ops += [_opening(st, "window", {"u": -width * 0.2, "bottom": storey * k + 80.0}), _opening(st, "window", {"u": width * 0.22, "bottom": storey * k + 80.0})]
    ops.append(_opening(st, "window", {"kind": "window", "u": 0.0, "bottom": wall_h + 30.0, "width": 70.0, "height": 90.0, "glazing": [2, 2]}))
    east = _build_wall(width, wall_h + rise, thick, st, slots, ops, [b for b in bands if b["kind"] != "corbel_table"], domain=gable_dom)
    parts.append(place_wall(east.mesh(), 0.0, (x_east, 0.0, piles)))
    # Side walls (north +Y, south -Y), from the bow's start to the east end.
    side_len = x_east - x_bow
    for sy, yaw in ((1.0, 90.0), (-1.0, -90.0)):
        ops = []
        for k in range(n_st):
            for f in (0.27, 0.68):
                ops.append(_opening(st, "window", {"u": (f - 0.5) * side_len * sy, "bottom": storey * k + 85.0}))
        side = _build_wall(side_len, wall_h, thick, st, slots, ops, bands, seed_add=3 if sy > 0 else 7)
        parts.append(place_wall(side.mesh(), yaw, (0.5 * (x_east + x_bow), sy * width / 2.0, piles)))
    # The bow: a half-round wall of radius r_bow, centred at (x_bow, 0).
    bow_len = math.pi * r_bow
    ops = []
    for k in range(n_st):
        for f in (0.25, 0.75):
            ops.append(_opening(st, "window", {"u": (f - 0.5) * bow_len, "bottom": storey * k + 85.0, "width": 80.0}))
    bow = _build_wall(bow_len, wall_h, thick, st, slots, ops, bands, seed_add=11)
    centre = np.array([x_bow, 0.0])

    def bow_path(u):
        a = np.pi / 2.0 + (np.asarray(u, np.float64) + bow_len / 2.0) / r_bow
        d = np.stack([np.cos(a), np.sin(a)], 1)
        return centre + r_bow * d, d
    bm = bow.mesh()
    parts.append(M.wall_to_world(bm, bow_path, origin=(0.0, 0.0, piles)))
    # Roof: a gable over the straight part, a half-cone over the bow meeting its ridge.
    roof_len = side_len + float(st["roof"].get("verge_cm", 20.0))
    roof, _, top = P.roof_mesh({"type": "gable", "length_cm": roof_len, "depth_cm": width, "pitch_deg": math.degrees(pitch),
                                "gable_walls": False, "verge_cm": 0.0}, st, slots, spec.seed)
    roof.rotate("z", 90.0).translate((0.5 * (x_east + x_bow) + float(st["roof"].get("verge_cm", 20.0)) / 2.0, 0.0, piles + wall_h))
    parts.append(roof)
    eaves = float(st["roof"].get("eaves_cm", 35.0))
    cone = _cone_cover(r_bow, eaves, pitch, st["roof"].get("covering", "pantile"), slots["roof"], spec.seed + 5,
                       math.pi / 2.0, 3.0 * math.pi / 2.0)
    deck = pm.lathe([[r_bow + eaves, -eaves * math.tan(pitch)], [0.0, rise]], 48, angle_deg=180.0, start_deg=90.0, slot=slots["timber"], crease_deg=60.0)
    for m in (cone, deck):
        m.translate((x_bow, 0.0, piles + wall_h))
        parts.append(m)
    hip_a = np.array([x_bow, 0.0, piles + wall_h + rise + 8.0])
    parts.append(P.ridge_line(hip_a + [-r_bow - eaves * 0.9, 0.0, -(r_bow + eaves * 0.9) * math.tan(pitch)], hip_a, slots["ridge"], radius=10.0))
    # Platform on piles: tarred piles, a timber sill beam, and the floor deck's edge.
    pile_slot = slots["timber"]
    xs = np.linspace(x_bow - r_bow + 40.0, x_east - 30.0, 6)
    for i, x in enumerate(xs):
        for y in (-width / 2 + 25.0, 0.0, width / 2 - 25.0):
            if x < x_bow and abs(y) > math.sqrt(max(r_bow ** 2 - (x - x_bow) ** 2, 0.0)) - 20.0:
                continue
            parts.append(_timber_pile(x, y, -60.0, piles - 20.0, 14.0, pile_slot, spec.seed + i * 7 + int(y)))
    beam = ap.rect_profile(24.0, 22.0, 1.0)
    for y in (-width / 2 + 25.0, width / 2 - 25.0):
        parts.append(ap.sweep(np.array([[[x_bow, y, piles - 11.0], [x_east, y, piles - 11.0]]]), beam, up=ap.UP, slot=pile_slot, flat=True))
    floor = W.box_xuv(-width / 2, width / 2, x_bow, x_east, piles - 22.0, piles, pile_slot)
    floor = P._swap_xy(floor)
    parts.append(floor)
    floor_bow = pm.lathe([[0.0, piles - 22.0], [r_bow, piles - 22.0], [r_bow, piles], [0.0, piles]], 32, angle_deg=180.0, start_deg=90.0,
                         slot=pile_slot, crease_deg=45.0).translate((x_bow, 0.0, 0.0))
    parts.append(floor_bow)
    # Entrance stair up from the lane and the boat-ring post.
    door_u = -width * 0.18
    steps = int(round(piles / 17.0))
    stair, _, _ = P.stair_mesh({"width_cm": 120.0, "riser_cm": piles / steps, "tread_cm": 28.0, "count": steps, "cheek": False,
                                "slot": "trim"}, st, slots, spec.seed)
    stair.rotate("z", 180.0).translate((x_east + steps * 28.0 + 15.0, door_u, 0.0))
    parts.append(stair)
    ring_post = _timber_pile(x_east + 80.0, door_u + 95.0, -40.0, 110.0, 9.0, pile_slot, spec.seed + 99)
    parts.append(ring_post)
    tt = np.linspace(0, 2 * np.pi, 17)
    ring = np.stack([np.full(17, x_east + 80.0 + 10.0), door_u + 95.0 + 8.0 * np.sin(tt), 85.0 + 8.0 * np.cos(tt)], 1)
    parts.append(W.ring_tube(ring, 1.3, 6, slot=slots["metal"]))
    if p.get("chimney", True):
        from .arch_kit import PIECES
        ch, _, _ = PIECES["chimney"](spec, {"width_cm": 90.0, "depth_cm": 55.0, "height_cm": 160.0 + rise * 0.4}, st, slots)
        ch.translate((x_east - 160.0, 0.0, piles + wall_h + rise * 0.6))
        parts.append(ch)
    mesh = merge(parts)
    # Batter: lean landward (+X) by batter_deg.
    bat = math.tan(math.radians(float(p.get("batter_deg", st.get("batter_deg", 1.5)))))
    above = np.clip(mesh.positions[:, 2] - piles, 0.0, None)
    mesh.positions[:, 0] += above * bat
    sockets = [B.socket("Door_0", (x_east, door_u, piles), (0, 0, 0), "door"), B.socket("Lane", (x_east + steps * 28.0 + 15.0, door_u, 0.0), (0, 0, 0), "snap"),
               B.socket("Floor_1", (0.0, 0.0, piles), (0, 0, 0), "level"), B.socket("Floor_2", (0.0, 0.0, piles + storey), (0, 0, 0), "level"),
               B.socket("BoatRing", (x_east + 90.0, door_u + 95.0, 85.0), (0, 0, 0), "attach")]
    return mesh, sockets, {"collision": "complex", "batter": False, "a_mode": "salt", "tide_z": float(p.get("tide_cm", 110.0)),
                           "ground_z": 0.0, "ao_large": 80.0}


# ====================================================================== Tidemarch: smock mill

@piece("smock_mill")
def smock_mill(spec, p, st, slots):
    """A Moonhythe pump-mill (GDD: brick smock-mill 14 m tall, sails 16 m across, an Archimedes
    screw housing at the base). An octagonal tapering brick tower, a boat-shaped cap, a
    windshaft and four sails facing +X, a tailpole, and the screw's inclined housing running to
    a culvert. Fields: height_cm (tower), base_cm and top_cm (across the flats), sail_span_cm,
    cap_cm, sail_angle_deg."""
    h = float(p.get("height_cm", 1150.0))
    base = float(p.get("base_cm", 540.0))
    top = float(p.get("top_cm", 340.0))
    span = float(p.get("sail_span_cm", 1600.0))
    cap_h = float(p.get("cap_cm", 250.0))
    sail_rot = math.radians(float(p.get("sail_angle_deg", 22.0)))
    parts = []
    tan8 = math.tan(math.pi / 8.0)
    r0, r1 = base / 2.0, top / 2.0      # apothems
    slant = math.hypot(h, r0 - r1)
    tilt = math.degrees(math.atan2(r0 - r1, h))
    w0, w1 = 2 * r0 * tan8, 2 * r1 * tan8
    for k in range(8):
        yaw = 45.0 * k
        dom = [[-w0 / 2, 0.0], [w0 / 2, 0.0], [w1 / 2, slant], [-w1 / 2, slant]]
        ops = []
        if k == 0:
            ops.append(_opening(st, "door", {"u": 0.0, "bottom": 0.0, "width": 100.0, "height": 200.0}))
            ops.append(_opening(st, "window", {"u": 0.0, "bottom": 520.0, "width": 55.0, "height": 80.0, "glazing": [2, 2]}))
        if k in (3, 5):
            ops.append(_opening(st, "window", {"u": 0.0, "bottom": 330.0 if k == 3 else 760.0, "width": 55.0, "height": 80.0, "glazing": [2, 2]}))
        bands = [{"v": slant - 40.0, "height": 22.0, "kind": "band", "proud": 4.0}]
        res = _build_wall(w0, slant, 34.0, st, slots, ops, bands, domain=dom, seed_add=k * 13, end_tags=("domain", "domain"),
                          masonry={"period_cm": None}, core_faces=False)
        m = res.mesh()
        m.rotate("y", -tilt)          # lean the face in towards the axis
        m.translate((r0, 0.0, 0.0))
        m.rotate("z", yaw)
        parts.append(m)
    # Core: an inner octagonal frustum so nothing shows through, and the curb under the cap.
    rr0, rr1 = r0 / math.cos(math.pi / 8) - 36.0, r1 / math.cos(math.pi / 8) - 36.0
    core = pm.lathe([[0.0, 0.0], [rr0, 0.0], [rr1, h], [0.0, h]], 8, start_deg=22.5, slot=slots["interior"], crease_deg=30.0)
    parts.append(core.flip())
    curb = pm.lathe([[0.0, h - 2.0], [r1 / math.cos(math.pi / 8) + 12.0, h - 2.0], [r1 / math.cos(math.pi / 8) + 12.0, h + 14.0], [0.0, h + 14.0]],
                    8, start_deg=22.5, slot=slots["trim"], crease_deg=30.0)
    parts.append(curb)
    # Boat-shaped cap: a hull of tarred boards, long along X, with a gable at the back.
    cr = r1 / math.cos(math.pi / 8) + 18.0
    rows = []
    for t in np.linspace(0.0, 1.0, 14):
        z = h + 14.0 + cap_h * t
        half = cr * math.sqrt(max(1.0 - t ** 1.6, 0.0)) * 0.78
        xs = np.linspace(-cr * 1.15, cr * 1.35, 16)
        prof = half * np.sqrt(np.clip(1.0 - ((xs - 0.1 * cr) / (cr * 1.28)) ** 4, 0.0, 1.0))
        rows.append(np.stack([np.concatenate([xs, xs[::-1]]), np.concatenate([prof, -prof[::-1]]), np.full(32, z)], 1))
    cap = ap.grid(np.stack(rows), slot=slots["timber"], wrap=True)
    if cap.volume() < 0:
        cap.flip()
    parts.append(cap)
    # Board laps on the cap as thin rings.
    for t in np.linspace(0.08, 0.85, 8):
        z = h + 14.0 + cap_h * t
        idx = int(t * 13)
        ring = rows[idx] + 0.0
        parts.append(W.ring_tube(ring * [1.012, 1.012, 1.0], 1.0, 4, slot=slots["timber"]))
    finial = pm.lathe([[0.0, 0.0], [10.0, 0.0], [5.0, 20.0], [9.0, 30.0], [0.0, 55.0]], 12, slot=slots["metal"], crease_deg=40.0)
    parts.append(finial.translate((0.0, 0.0, h + 14.0 + cap_h - 6.0)))
    # Windshaft with a cast-iron poll end, stocks and four sails.
    hub = np.array([cr * 1.28, 0.0, h + 14.0 + cap_h * 0.45])
    shaft = pm.lathe([[0.0, -60.0], [18.0, -60.0], [18.0, 40.0], [32.0, 46.0], [32.0, 90.0], [24.0, 98.0], [0.0, 100.0]], 16,
                     slot=slots["metal"], crease_deg=40.0)
    shaft.transform(ap.matrix(hub - [40.0, 0.0, 0.0], ap.z_to([1.0, 0.0, 0.08])))
    parts.append(shaft)
    sail_len = span / 2.0
    sail_w = float(p.get("sail_width_cm", 210.0))
    hub_x = hub + np.array([58.0, 0.0, 4.0])
    wood = slots["timber"]
    canvas = slots.get("canvas", "Cloth_Canvas")
    for k in range(4):
        a = sail_rot + k * math.pi / 2.0
        d = np.array([0.0, math.cos(a), math.sin(a)])
        side = np.array([0.0, -math.sin(a), math.cos(a)])
        tip = hub_x + d * sail_len
        root = hub_x + d * 60.0
        parts.append(ap.sweep(np.stack([hub_x - d * 30.0, tip])[None], ap.rect_profile(22.0, 18.0, 1.0), up=np.array([1.0, 0.0, 0.0]),
                              slot=wood, flat=True))
        # The lattice: a whip along the leading edge, hemlaths, and the bars between them.
        lead = [root + side * (sail_w * 0.25), tip + side * (sail_w * 0.25)]
        trail = [root + side * (sail_w * 0.95), tip + side * (sail_w * 0.85)]
        parts.append(ap.tubes(np.stack([ap.resample(np.stack(lead), 2), ap.resample(np.stack(trail), 2)]), 3.0, 4, slot=wood))
        bars = []
        for t in np.linspace(0.05, 1.0, 16):
            a0 = root + (tip - root) * t - side * 10.0
            b0 = root + (tip - root) * t + side * (sail_w * (0.95 - 0.1 * t))
            bars.append(np.stack([a0, b0]))
        parts.append(ap.sweep(np.stack(bars), ap.rect_profile(4.0, 3.0, 0.3), up=np.array([1.0, 0.0, 0.0]), slot=wood, flat=True))
        if k % 2 == 0 or p.get("canvas_all", False):
            # Canvas spread over part of the frame, slightly bellied.
            ts = np.linspace(0.1, 0.95, 10)
            us = np.linspace(0.3, 0.9, 5)
            grid = np.array([[root + (tip - root) * t + side * (sail_w * u * (1.0 - 0.1 * t)) + np.array([3.0 + 4.0 * math.sin(math.pi * u), 0, 0])
                              for u in us] for t in ts])
            sheet = ap.grid(grid, slot=canvas)
            parts.append(merge([sheet, sheet.copy().flip()]))
    # Tailpole down the back to a wheel on the ground; the screw housing and its culvert.
    tail_top = np.array([-cr * 1.0, 0.0, h + 40.0])
    tail_foot = np.array([-cr - 520.0, 0.0, 60.0])
    parts.append(ap.sweep(np.stack([tail_top, tail_foot])[None], ap.rect_profile(18.0, 18.0, 1.0), up=ap.UP, slot=wood, flat=True))
    for sy in (-1.0, 1.0):
        parts.append(ap.sweep(np.stack([tail_top + [0, sy * 60.0, -30.0], tail_foot + [80.0, 0.0, 40.0]])[None], ap.rect_profile(8.0, 8.0, 0.6),
                              up=ap.UP, slot=wood, flat=True))
    wheel = pm.lathe([[0.0, -6.0], [30.0, -6.0], [30.0, 6.0], [0.0, 6.0]], 16, slot=wood, crease_deg=40.0)
    parts.append(wheel.transform(ap.matrix(tail_foot - [0, 0, 30.0], ap.rot("x", 90))))
    screw_d = float(p.get("screw_cm", 95.0))
    s0 = np.array([0.0, -r0 - 60.0, -120.0])
    s1 = np.array([-420.0, -r0 - 60.0, 150.0])
    housing = pm.lathe([[0.0, 0.0], [screw_d / 2 + 8.0, 0.0], [screw_d / 2 + 8.0, np.linalg.norm(s1 - s0)], [0.0, np.linalg.norm(s1 - s0)]], 16,
                       slot=wood, crease_deg=40.0)
    housing.transform(ap.matrix(s0, ap.z_to(s1 - s0)))
    parts.append(housing)
    hoops = []
    for t in np.linspace(0.1, 0.9, 6):
        c = s0 + (s1 - s0) * t
        hoops.append(pm.lathe([[screw_d / 2 + 7.0, -4.0], [screw_d / 2 + 10.0, -4.0], [screw_d / 2 + 10.0, 4.0], [screw_d / 2 + 7.0, 4.0]], 16,
                              slot=slots["metal"], crease_deg=60.0).transform(ap.matrix(c, ap.z_to(s1 - s0))))
    parts += hoops
    culvert = _build_wall(220.0, 160.0, 60.0, st, slots, [_opening(st, "window", {"kind": "arcade", "u": 0.0, "bottom": 0.0, "width": 110.0,
                                                                                  "height": 110.0, "arch": "round", "fill": "open",
                                                                                  "surround": {"voussoirs": {"width_cm": 7.0, "depth_cm": 22.0, "rings": 2}}})],
                          seed_add=101)
    parts.append(place_wall(culvert.mesh(), -90.0, (-470.0, -r0 - 60.0, -40.0)))
    mesh = merge(parts)
    sockets = [B.socket("Door_0", (r0, 0.0, 0.0), (0, 0, 0), "door"), B.socket("Hub", tuple(hub_x), (0, 0, 0), "pivot"),
               B.socket("Screw", tuple(s0), (0, 0, 0), "attach")]
    return mesh, sockets, {"collision": "convex", "batter": False, "a_mode": "salt", "tide_z": 40.0, "ao_large": 90.0,
                           "extras": {"sail_axis": [1.0, 0.0, 0.08], "hub_cm": [round(float(v), 1) for v in hub_x]}}


# ================================================================= Tidemarch: humpback bridge

@piece("humpback_bridge")
def humpback_bridge(spec, p, st, slots):
    """A Moonhythe canal bridge (GDD: canals 8 m wide, humpback bridges with 2.5 m clearance,
    quay walls 1.2 m above mean canal level). The canal runs along X under it; the bridge spans
    along Y, its elevation faces +X. Z = 0 is mean canal level. Fields: span_cm (800),
    clearance_cm (250), width_cm (deck, 400), quay_cm (120), approach_cm (each side, 380),
    parapet_cm (100), quay_length_cm (quay wall along the canal each way)."""
    span = float(p.get("span_cm", 800.0))
    clear = float(p.get("clearance_cm", 250.0))
    width = float(p.get("width_cm", 400.0))
    quay = float(p.get("quay_cm", 120.0))
    approach = float(p.get("approach_cm", 380.0))
    parapet = float(p.get("parapet_cm", 100.0))
    wall_t = float(p.get("parapet_thickness_cm", 34.0))
    found = -float(p.get("foundation_cm", 120.0))
    half = span / 2.0 + approach
    rise_arch = float(p.get("arch_rise_cm", span * 0.22))
    ring = 24.0
    crown_deck = clear + ring + 26.0
    # Deck line: from the quay level at both ends, rising smoothly to the crown.
    ys = np.linspace(-half, half, 41)
    t = np.clip(np.abs(ys) / half, 0.0, 1.0)
    deck_z = quay + (crown_deck - quay) * (1.0 - smoothstep(0.0, 1.0, t) ** 1.0) ** 1.0
    deck_z = quay + (crown_deck - quay) * np.cos(0.5 * np.pi * t) ** 1.3
    deck = np.stack([ys, deck_z], 1)
    total_w = width + 2 * wall_t
    arch = {"kind": "arcade", "u": 0.0, "bottom": found, "width": span, "height": clear - found, "arch": "segmental", "rise": rise_arch,
            "fill": "open", "floor": False, "reveal_cm": total_w / 2.0,
            "surround": {"voussoirs": {"width_cm": 7.0, "depth_cm": ring, "rings": 2}}}
    dom = np.vstack([[[-half, found], [half, found]], (deck - [0.0, 8.0])[::-1]])
    slots_b = dict(slots, wall_reveal=slots["wall"], interior=slots["wall"], mortar=slots["mortar"])
    body = _build_wall(2 * half, float(deck_z.max()), total_w, st, slots_b, [arch], [], faces="both", domain=dom.tolist(), seed_add=17)
    bm = body.mesh().translate((total_w / 2.0, 0.0, 0.0))
    parts = [bm]
    # Parapets on both edges: a band of brick following the deck line, with a white coping.
    pdom = np.vstack([deck - [0.0, 8.0], (deck + [0.0, parapet])[::-1]])
    for sx in (-1.0, 1.0):
        pw = _build_wall(2 * half, float(deck_z.max() + parapet), wall_t, st, slots, [], [], faces="both", domain=pdom.tolist(),
                         seed_add=23 if sx > 0 else 29)
        pm_ = pw.mesh()
        pm_.translate((wall_t if sx > 0 else 0.0, 0.0, 0.0))
        pm_.translate((total_w / 2.0 - wall_t if sx > 0 else -total_w / 2.0, 0.0, 0.0))
        parts.append(pm_)
        line = np.column_stack([np.full(len(deck), sx * (total_w / 2.0 - wall_t / 2.0)), deck[:, 0], deck[:, 1] + parapet])
        cop = np.array([[-wall_t / 2 - 4.0, -1.0], [wall_t / 2 + 4.0, -1.0], [wall_t / 2 + 4.0, 6.0], [0.0, 11.0], [-wall_t / 2 - 4.0, 6.0]])
        parts.append(ap.sweep(line[None], cop, up=ap.UP, slot=slots["trim"], flat=False))
        band_line = np.column_stack([np.full(len(deck), sx * (total_w / 2.0 + 2.0)), deck[:, 0], deck[:, 1] - 14.0])
        parts.append(ap.sweep(band_line[None], np.array([[-4.0, 0.0], [4.0, 0.0], [4.0, 12.0], [-4.0, 12.0]]), up=ap.UP, slot=slots["trim"], flat=True))
    # Deck paving: brick setts across the deck, laid along the curve.
    setts = []
    s_along = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(deck, axis=0), axis=1))])
    sw = 22.0
    n_rows = int(s_along[-1] / 11.0)
    for i in range(n_rows):
        s0, s1 = i * s_along[-1] / n_rows + 0.4, (i + 1) * s_along[-1] / n_rows - 0.4
        off = (i % 2) * sw / 2.0
        xs = np.arange(-width / 2.0 - off, width / 2.0, sw)
        for x in xs:
            a, b = max(x + 0.4, -width / 2.0), min(x + sw - 0.4, width / 2.0)
            if b - a < 3.0:
                continue
            setts.append((s0, s1, a, b, M.hash01(i, int(x))))
    if setts:
        arr = np.array(setts)
        cells = []
        for s0, s1, a, b, r in arr:
            poly = np.array([[s0, a], [s1, a], [s1, b], [s0, b]])
            pos, f, uv = M.prism(poly, np.array(["joint"] * 4, dtype=object), 8.0, 0.8, proud=0.0, back=False)
            cells.append((pos, f, uv, r))
        sm = M.prisms_to_mesh(cells, slots["paving"])
        # (x up, u along the deck, v across) -> along the curve.
        x_, u_, v_ = sm.positions[:, 0], sm.positions[:, 1], sm.positions[:, 2]
        yy = np.interp(u_, s_along, deck[:, 0])
        zz = np.interp(u_, s_along, deck[:, 1])
        slope = np.gradient(deck[:, 1], deck[:, 0])
        sl = np.interp(u_, s_along, slope)
        nrm = np.stack([-sl, np.ones_like(sl)], 1) / np.sqrt(1 + sl * sl)[:, None]
        sm.positions = np.column_stack([v_, yy + nrm[:, 0] * x_, zz + nrm[:, 1] * x_])
        sm.faces = sm.faces[:, ::-1].copy()
        sm.compute_normals(30.0)
        parts.append(sm)
    # Quay walls along the canal on both banks, beyond the bridge.
    ql = float(p.get("quay_length_cm", 300.0))
    for sy in (-1.0, 1.0):
        for sx in (-1.0, 1.0):
            q = _build_wall(ql, quay - found, 120.0, st, dict(slots, interior=slots["wall"]),
                            [], [{"v": quay - found - 14.0, "height": 14.0, "kind": "band", "proud": 3.0}], seed_add=41 + int(sx * 2 + sy))
            qm = q.mesh().translate((0.0, 0.0, found))
            qm.rotate("z", -90.0 if sy > 0 else 90.0)
            qm.translate((sx * (total_w / 2.0 + ql / 2.0), sy * span / 2.0, 0.0))
            parts.append(qm)
    mesh = merge(parts)
    sockets = [B.socket("Deck_W", (0.0, -half, quay), (0, 0, 0), "snap"), B.socket("Deck_E", (0.0, half, quay), (0, 0, 0), "snap"),
               B.socket("Crown", (0.0, 0.0, crown_deck), (0, 0, 0), "level"), B.socket("Water", (0.0, 0.0, 0.0), (0, 0, 0), "level")]
    return mesh, sockets, {"collision": "complex", "batter": False, "a_mode": "salt", "tide_z": 60.0, "ground_z": None, "ao_large": 90.0,
                           "extras": {"clearance_cm": clear, "span_cm": span}}


# ================================================================ Tidemarch: revetment segment

@piece("revetment_segment")
def revetment_segment(spec, p, st, slots):
    """A module of Moonhythe's Ring-Dyke, seaward side (GDD: granite revetment at 1:2, timber
    breakwater piles every 4 m, modules 20 m long, a 10 m crest promenade with a 1.1 m parapet on
    the sea side). The sea is on +X; Z = 0 is the crest, the toe drop_cm below it. Fields:
    length_cm (2000), drop_cm (crest to toe, 1700), slope (run per rise, 2), crest_cm (paved
    crest behind the parapet, 500), parapet_cm (110), pile_spacing_cm (400), tide_cm (the high
    water line below the crest, 600)."""
    length = float(p.get("length_cm", 2000.0))
    drop = float(p.get("drop_cm", 1700.0))
    slope = float(p.get("slope", 2.0))
    crest = float(p.get("crest_cm", 500.0))
    par_h = float(p.get("parapet_cm", 110.0))
    spacing = float(p.get("pile_spacing_cm", 400.0))
    parts = []
    gran = dict(slots, wall=slots.get("revetment", "Stone_GraniteAshlar"), trim=slots.get("revetment", "Stone_GraniteAshlar"),
                mortar=slots.get("revetment_mortar", "Stone_GraniteTrim"), wall_reveal="Stone_GraniteAshlar", interior="Stone_GraniteAshlar")
    run = drop * slope
    slant = math.hypot(run, drop)
    rev = _build_wall(length, slant, 80.0, st, gran, [], [], masonry={"bond": "ashlar", "course_cm": 55.0, "course_jitter": 0.08,
                                                                      "length_cm": [70.0, 120.0], "period_cm": length / 4.0, "joint_cm": 2.0,
                                                                      "recess_cm": 3.0, "depth_cm": 30.0, "chamfer_cm": 4.0, "proud_cm": 3.0,
                                                                      "seed": 91})
    rm = rev.mesh()
    # Lay the wall on the slope: v runs from the toe up to the crest, x out of the slope.
    sn, cs = drop / slant, run / slant
    rm.transform(np.array([[sn, 0.0, -cs], [0.0, 1.0, 0.0], [cs, 0.0, sn]]))
    rm.translate((run, 0.0, -drop))
    parts.append(rm)
    # Parapet at the crest's seaward edge, crest paving behind it.
    par, _, _ = P.parapet_mesh({"kind": "solid", "width_cm": length, "height_cm": par_h, "depth_cm": 50.0, "coping_cm": 16.0}, st, gran)
    parts.append(par.translate((25.0, 0.0, 0.0)))
    flags = []
    fl = 80.0
    for i in range(int(crest / fl)):
        for k in range(int(length / fl)):
            y0, y1 = -length / 2 + k * fl + 0.5, -length / 2 + (k + 1) * fl - 0.5
            x0, x1 = -25.0 - (i + 1) * fl + 0.5, -25.0 - i * fl - 0.5
            poly = np.array([[y0, -16.0], [y1, -16.0], [y1, 0.0], [y0, 0.0]])
            pos, f, uv = M.prism(poly, np.array(["joint"] * 4, dtype=object), x1 - x0, 1.0, proud=x1, back=True)
            pos[:, 2] += 0.4 * M.hash01(91, i, k)
            flags.append((pos, f, uv, M.hash01(91, i, k, 3)))
    parts.append(M.prisms_to_mesh(flags, gran["trim"]))
    # Toe: a timber toe beam, a rip-rap apron of boulders, breakwater piles every 4 m with a waling.
    toe_x = run
    parts.append(ap.sweep(np.array([[[toe_x + 20.0, -length / 2, -drop - 10.0], [toe_x + 20.0, length / 2, -drop - 10.0]]]),
                          ap.rect_profile(40.0, 40.0, 2.0), up=ap.UP, slot=slots["timber"], flat=True))
    rng = np.random.default_rng(spec.seed)
    stones = []
    rocks = []
    for k in range(int(length / 55.0) * 3):
        y = rng.uniform(-length / 2 + 30, length / 2 - 30)
        x = toe_x + rng.uniform(50.0, 260.0)
        s = rng.uniform(35.0, 70.0)
        stones.append((x, y, -drop - 20.0 + s * 0.25, s))
    rock = pm.bevel_box((1.0, 1.0, 0.7), radius=0.18, segments=2, slot=gran["wall"])
    mats = [ap.matrix((x, y, z), ap.rot("z", rng.uniform(0, 360)) @ ap.rot("x", rng.normal(0, 10)), (s, s * rng.uniform(0.7, 1.1), s))
            for x, y, z, s in stones]
    rocks = ap.instance(rock, np.stack(mats), "random", rng)
    parts.append(rocks)
    ys = -length / 2 + spacing / 2 + np.arange(int(length / spacing)) * spacing
    for i, y in enumerate(ys):
        parts.append(_timber_pile(toe_x + 300.0, y, -drop - 80.0, -drop + 260.0 + 30.0 * rng.random(), 17.0, slots["timber"], spec.seed + i))
    parts.append(ap.sweep(np.array([[[toe_x + 282.0, -length / 2, -drop + 200.0], [toe_x + 282.0, length / 2, -drop + 200.0]]]),
                          ap.rect_profile(10.0, 26.0, 1.0), up=ap.UP, slot=slots["timber"], flat=True))
    mesh = merge(parts)
    tide = -float(p.get("tide_cm", 600.0))
    sockets = [B.socket("Bay_L", (0.0, -length / 2, 0.0), (0, 0, 0), "snap"), B.socket("Bay_R", (0.0, length / 2, 0.0), (0, 0, 0), "snap"),
               B.socket("Crest", (-crest / 2.0, 0.0, 0.0), (0, 0, 0), "level"), B.socket("Toe", (toe_x, 0.0, -drop), (0, 0, 0), "level"),
               B.socket("HighWater", (run * (-tide) / drop, 0.0, tide), (0, 0, 0), "level")]
    return mesh, sockets, {"collision": "complex", "batter": False, "a_mode": "salt", "tide_z": tide, "ground_z": None, "period": length,
                           "ao_small": 6.0, "ao_large": 110.0}


# ================================================================== Sunwound: gold wall panel

@piece("gold_wall_panel")
def gold_wall_panel(spec, p, st, slots):
    """A Gold Wall panel (GDD: 8 x 6.4 m, no openings, gilt leaf over plaster; the leaf breaks at
    the edges to show the limewash). The leaf is geometry: squares of leaf_cm, each tilted a
    fraction of a degree so the wall shimmers, missing in patches towards the top and bottom
    edges (and the ends with break_ends). A soot-basalt plinth course and a plain coping.
    Fields: width_cm, height_cm, leaf_cm, break_cm (how far in the breaks reach), break_ends."""
    width = float(p.get("width_cm", 800.0))
    height = float(p.get("height_cm", 640.0))
    leaf = float(p.get("leaf_cm", 10.0))
    reach = float(p.get("break_cm", 90.0))
    plinth = float(p.get("plinth_cm", 45.0))
    coping = float(p.get("coping_cm", 22.0))
    plaster = slots.get("plaster", "Plaster_LimewashCream")
    gilt = slots["gilt"]
    parts = []
    noise = Noise(spec.seed + 3)
    period = width
    # Plaster: a gently undulating sheet (hand-laid), periodic along Y so panels tile.
    ny, nz = int(width / 10.0) + 1, int((height - plinth - coping) / 10.0) + 1
    ys = np.linspace(-width / 2, width / 2, ny)
    zs = np.linspace(plinth, height - coping, nz)
    Y, Z = np.meshgrid(ys, zs, indexing="ij")
    ang = 2 * np.pi * (Y + width / 2) / period
    rad = period / (2 * np.pi)
    q = np.stack([rad * np.cos(ang), rad * np.sin(ang), Z], -1).reshape(-1, 3)
    bump = (0.5 * noise.fbm3(q, 1.0 / 160.0, 3)).reshape(Y.shape)
    pts = np.stack([bump, Y, Z], -1)
    sheet = ap.grid(np.transpose(pts, (1, 0, 2)), slot=plaster)
    if sheet.face_normals()[0][:, 0].mean() < 0:
        sheet.flip()
    parts.append(sheet)
    # Leaf squares.
    cols = int(round(width / leaf))
    rows = int((height - plinth - coping) / leaf)
    lw = width / cols
    rng_n = Noise(spec.seed + 9)
    centres, sizes, rots, vals = [], [], [], []
    for i in range(cols):
        for j in range(rows):
            y = -width / 2 + (i + 0.5) * lw
            z = plinth + (j + 0.5) * leaf
            a = 2 * np.pi * (y + width / 2) / period
            qq = np.array([[rad * math.cos(a), rad * math.sin(a), z]])
            d_edge = min(z - plinth, height - coping - z)
            if p.get("break_ends", False):
                d_edge = min(d_edge, y + width / 2, width / 2 - y)
            patch = float(rng_n.fbm3(qq * 1.0, 1.0 / 55.0, 3)[0])
            keep = d_edge / reach + 0.9 * patch + 0.15 > 0.35
            if not keep:
                continue
            bx = float(np.interp(z, zs, bump[min(int((y + width / 2) / 10.0), ny - 1)]))
            centres.append((bx + 0.12, y, z))
            sizes.append((0.05, lw + 0.25, leaf + 0.25))
            rots.append(ap.rot("y", (M.hash01(spec.seed, i, j, 1) - 0.5) * 1.6) @ ap.rot("z", (M.hash01(spec.seed, i, j, 2) - 0.5) * 1.6))
            vals.append(M.hash01(spec.seed, i, j, 3))
    if centres:
        lm = ap.boxes(np.array(centres), np.array(sizes), np.stack(rots), gilt, uv=None)
        lm.colors[:, 2] = np.repeat(np.asarray(vals), 24 if lm.n_vertices // len(vals) == 24 else lm.n_vertices // len(vals))
        lm.uvs = np.stack([lm.positions[:, 1], -lm.positions[:, 2]], 1)
        parts.append(lm)
    # Plinth course and coping in soot basalt, square ends for tiling.
    base = _build_wall(width, plinth, 60.0, st, slots, [], [], masonry={"course_cm": plinth, "length_cm": [90.0, 140.0], "period_cm": width / 2.0},
                       core_faces=False)
    parts.append(base.mesh().translate((6.0, 0.0, 0.0)))
    cop = np.array([[-60.0, 0.0], [8.0, 0.0], [8.0, coping * 0.7], [0.0, coping], [-60.0, coping]])
    parts.append(W.moulding(cop + [0.0, height - coping], -width / 2, width / 2, slot=slots["trim"], caps=(False, False)))
    # The wall behind the plaster: its back face and its ends (hidden once the panels stand in a row).
    body = np.array([[-width / 2, plinth], [width / 2, plinth], [width / 2, height - coping], [-width / 2, height - coping]])
    parts.append(W.plane_strips(body, [], -55.0, -1.0, slots["interior"]))
    parts.append(W.sweep_outline(body, -0.5, -55.0, "out", slots["wall"],
                                 skip=lambda a, b: abs(a[0] - b[0]) > 1e-6))
    mesh = merge(parts)
    return mesh, [B.socket("Bay_L", (0.0, -width / 2, 0.0), (0, 0, 0), "snap"), B.socket("Bay_R", (0.0, width / 2, 0.0), (0, 0, 0), "snap"),
                  B.socket("Top", (0.0, 0.0, height), (0, 0, 0), "level")], \
        {"collision": "simple", "period": width, "ao_small": 2.0, "ao_large": 40.0, "wear_gain": 0.5}


# ==================================================================== Sunwound: tooth column

@piece("tooth_column")
def tooth_column(spec, p, st, slots):
    """A tooth column of the Crown of Teeth (GDD: 40 m tall, 5-7 m thick at the base tapering to
    2 m, curved 4-6 degrees towards the Wound, a gilt band 3 m deep near the tip). Soot basalt
    with colonnade joints (cross-cracks every 60-100 cm), a lobed hexagonal section and a broken
    tip; the lean is towards +X (the Wound). Fields: height_cm, base_cm, tip_cm, curve_deg,
    band_cm, band_below_tip_cm, sink_cm."""
    h = float(p.get("height_cm", 4000.0))
    base = float(p.get("base_cm", 600.0))
    tip = float(p.get("tip_cm", 200.0))
    curve = math.radians(float(p.get("curve_deg", 5.0)))
    band = float(p.get("band_cm", 300.0))
    band_off = float(p.get("band_below_tip_cm", 250.0))
    sink = float(p.get("sink_cm", 60.0))
    rng = np.random.default_rng(spec.seed)
    noise = Noise(spec.seed + 1)
    n_rings = int(h / 8.0)
    sides = 72
    zs = np.linspace(-sink, h, n_rings)
    t = (zs + sink) / (h + sink)
    # Spine: bends towards +X by curve_deg over the height (a circular arc).
    k = curve / h
    x_sp = (1.0 - np.cos(k * zs)) / max(k, 1e-9)
    ang_sp = k * zs
    # Section: a rounded hexagon with lobes, tapering; joints every 60-100 cm.
    theta = np.linspace(0.0, 2 * np.pi, sides, endpoint=False)
    r_t = (base / 2.0) * (1.0 - t) ** 0.9 + (tip / 2.0) * t
    r_t *= 1.0 - 0.75 * smoothstep(0.93, 1.0, t)                  # the tip closes to a blunt point
    # Colonnade joints: the column is a stack of drums, each turned and shifted a little.
    joints = [-sink]
    while joints[-1] < h:
        joints.append(joints[-1] + rng.uniform(60.0, 110.0))
    joints = np.array(joints)
    spin = rng.uniform(-0.18, 0.18, len(joints))
    shift = rng.normal(0.0, 0.012, (len(joints), 2))
    size = 1.0 + rng.normal(0.0, 0.02, len(joints))
    sides_n = rng.integers(5, 7, len(joints))
    rows = []
    for i, zz in enumerate(zs):
        j = int(np.clip(np.searchsorted(joints, zz) - 1, 0, len(joints) - 1))
        d_j = min(abs(zz - joints[j]), abs(joints[min(j + 1, len(joints) - 1)] - zz))
        groove = 1.0 - 0.055 * np.exp(-(d_j / 3.5) ** 2)
        nside = float(sides_n[j])
        th = theta + spin[j]
        facet = 1.0 / np.cos((th % (2 * np.pi / nside)) - np.pi / nside) ** 0.55
        ring_r = r_t[i] * facet * groove * size[j]
        q = np.stack([np.cos(theta) * r_t[i], np.sin(theta) * r_t[i], np.full(sides, zz)], 1)
        ring_r = ring_r * (1.0 + 0.035 * noise.fbm3(q * [1, 1, 0.3], 1.0 / 220.0, 3)) + 0.01 * r_t[i] * noise.fbm3(q, 1.0 / 22.0, 3)
        ca, sa = math.cos(ang_sp[i]), math.sin(ang_sp[i])
        lx = ring_r * np.cos(theta) + shift[j, 0] * r_t[i]
        ly = ring_r * np.sin(theta) + shift[j, 1] * r_t[i]
        rows.append(np.stack([x_sp[i] + lx * ca, ly, zz - lx * sa], 1))
    grid = np.stack(rows)
    body = ap.grid(grid, slot=slots["wall"], wrap=True)
    if body.volume() < 0:
        body.flip()
    cap_c = grid[-1].mean(axis=0)
    cap = Mesh(np.vstack([grid[-1], cap_c[None]]), np.array([[i, (i + 1) % sides, sides] for i in range(sides)]), slot=slots["wall"])
    if np.dot(cap.face_normals()[0][0], [0, 0, 1]) < 0:
        cap.flip()
    parts = [body, cap.compute_normals(80.0)]
    # Gilt band: a proud sleeve of the same section between band_off + band and band_off below the tip.
    z1 = h - band_off
    z0 = z1 - band
    sel = (zs >= z0) & (zs <= z1)
    if sel.sum() > 2:
        ring_rows = grid[sel]
        centre = np.stack([x_sp[sel], np.zeros(sel.sum()), zs[sel]], 1)
        sleeve = centre[:, None, :] + (ring_rows - centre[:, None, :]) * 1.025
        g = ap.grid(sleeve, slot=slots["gilt"], wrap=True)
        if g.volume() < 0:
            g.flip()
        parts.append(g)
        for edge in (sleeve[0], sleeve[-1]):
            parts.append(W.ring_tube(edge, 3.0, 6, slot=slots["gilt"]))
    mesh = merge(parts)
    mesh.colors[:, 2] = 0.5 + 0.5 * noise.fbm3(mesh.positions, 1.0 / 300.0, 2)
    tip_pos = (float(x_sp[-1]), 0.0, float(h))
    return mesh, [B.socket("Tip", tip_pos, (0, 0, 0), "attach"), B.socket("Base", (0.0, 0.0, 0.0), (0, 0, 0), "snap"),
                  B.socket("BandTop", (float(np.interp(z1, zs, x_sp)), 0.0, z1), (0, 0, 0), "attach")], \
        {"collision": "convex", "batter": False, "ground_z": 0.0, "ao_small": 6.0, "ao_large": 150.0}


# =================================================================== Sunwound: Tribute Stair

@piece("tribute_stair")
def tribute_stair(spec, p, st, slots):
    """A flight of Gildmaw's Tribute Stair (GDD: 8 m wide, 16 cm risers and 40 cm treads, a 12 x 12 m
    landing every 60 steps, a gilt edge-strip on every tenth step). Climbs +X from Z = 0 to its
    landing; soot-basalt cheek walls with copings. Fields: as stair_flight (count 60,
    width_cm 800, landing_cm 1200, strip_every 10)."""
    q = {"width_cm": 800.0, "riser_cm": 16.0, "tread_cm": 40.0, "count": 60, "landing_cm": 1200.0, "landing_every": 60,
         "strip_every": 10, "nosing_cm": 2.5, "cheek": True, "cheek_cm": 110.0, "cheek_thickness_cm": 60.0, "slot": "paving"}
    q.update(p)
    mesh, sockets, top = P.stair_mesh(q, st, slots, spec.seed)
    # Worn treads: dish the step tops slightly towards the middle of the flight.
    pos = mesh.positions
    width = float(q["width_cm"])
    up = mesh.normals[:, 2] > 0.9
    inside = np.abs(pos[:, 1]) < width / 2.0 - 5.0
    wear = float(q.get("wear_cm", 0.9)) * np.cos(np.clip(pos[:, 1] / (width / 2.0), -1, 1) * np.pi / 2.0) ** 2
    pos[up & inside, 2] -= wear[up & inside]
    return mesh, sockets, {"collision": "complex", "batter": False, "ground_z": 0.0, "ao_large": 70.0,
                           "extras": {"rise_cm": top[1], "run_cm": top[0], "steps": int(q["count"])}}
