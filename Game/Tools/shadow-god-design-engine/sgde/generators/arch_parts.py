"""arch_kit's generic pieces: corbels, parapets and crenels, balustrades, stair flights, columns,
domes, roofs with their coverings, chimneys, door leaves and wall lamps (no generator kind here;
they register into arch_kit.PIECES).

Coverings are geometry, not texture: slates and plain tiles are individual units laid in
courses (each lifted at its tail so the course steps read), pantiles are S-section tiles,
copper is sheets with standing seams and cross welts, scales are round-ended tiles. Every unit
gets its own colour B. Ridge and hip lines get half-round or ridge tiles.
"""
import math

import numpy as np

from .. import parametric as pm
from ..mesh import Mesh, merge
from ..noise import Noise
from . import airship_parts as ap
from . import arch_bake as B
from . import arch_masonry as M
from . import arch_wall as W
from .arch_kit import piece


# =================================================================================== corbels

def corbel_mesh(kind, width, projection, height, slot, steps=3, chamfer=1.5, seed=0):
    """One corbel projecting along +X from a wall face at X = 0, centred on Y = 0, its top at
    Z = 0 (it hangs below what it carries). kind: stepped | ogee | quarter | scroll | bracket."""
    w, p, h = float(width), float(projection), float(height)
    if kind == "stepped":
        parts = []
        for k in range(steps):
            # Course k from the top: projects most; each lower course steps back.
            proj = p * (steps - k) / steps
            z1 = -h * k / steps
            z0 = -h * (k + 1) / steps
            poly = np.array([[-w / 2, z0 + 0.6], [w / 2, z0 + 0.6], [w / 2, z1 - 0.6], [-w / 2, z1 - 0.6]])
            pos, f, uv = M.prism(poly, np.array(["joint"] * 4, dtype=object), proj + 25.0, chamfer, proud=proj, back=True)
            parts.append((pos, f, uv, M.hash01(seed, k, 3)))
        return M.prisms_to_mesh(parts, slot)
    t = np.linspace(0.0, 1.0, 12)
    if kind == "ogee":
        x = p * (0.5 - 0.5 * np.cos(np.pi * t))
        z = -h + h * t
        prof = np.vstack([[[-25.0, -h], [0.0, -h]], np.stack([x, z], 1)[1:], [[-25.0, 0.0]]])
    elif kind == "quarter":
        a = 0.5 * np.pi * t
        prof = np.vstack([[[-25.0, -h], [0.0, -h]], np.stack([p * np.sin(a), -h + h * (1 - np.cos(a))], 1)[1:], [[p, 0.0], [-25.0, 0.0]]])
    elif kind in ("scroll", "bracket"):
        a = np.pi * t
        x = p * (0.15 + 0.85 * t)
        z = -h * (1.0 - t) + 0.12 * h * np.sin(a)
        prof = np.vstack([[[-25.0, -h], [p * 0.15, -h]], np.stack([x, z], 1)[1:], [[p, 0.0], [-25.0, 0.0]]])
    else:
        raise ValueError(f"unknown corbel '{kind}'")
    m = W.moulding(prof[:, [0, 1]], -w / 2.0, w / 2.0, slot=slot, crease=35.0)
    m.colors[:, 2] = M.hash01(seed, 7)
    return m


@piece("corbel")
def corbel_piece(spec, p, st, slots):
    """A corbel: kind (stepped | ogee | quarter | scroll), width_cm, projection_cm, height_cm,
    steps. Its top sits at Z = 0 against a wall at X = 0; socket Bearing on its top."""
    kind = p.get("kind", "stepped")
    w, pr, h = float(p.get("width_cm", 45.0)), float(p.get("projection_cm", 60.0)), float(p.get("height_cm", 75.0))
    m = corbel_mesh(kind, w, pr, h, slots["trim"], int(p.get("steps", 3)), float(st["masonry"]["chamfer_cm"]), spec.seed)
    m.translate((0.0, 0.0, h))
    return m, [B.socket("Bearing", (pr * 0.5, 0.0, h), (0, 0, 0), "attach"), B.socket("Wall", (0.0, 0.0, h), (0, 0, 0), "snap")], \
        {"collision": "simple", "ground_z": None, "batter": False}


# ================================================================================== parapets

def parapet_mesh(p, st, slots):
    """A parapet along Y (width_cm) standing on Z = 0, its outer face at X = 0.
    kind solid: a masonry wall with a saddle coping; crenellated: merlons (merlon_cm) and
    embrasures (crenel_cm) on a solid base; rail: a kerb (kerb_cm high) with iron posts, two
    rails and optional sulphur hazard paint; balustrade: see balustrade_mesh."""
    kind = p.get("kind", "solid")
    width = float(p.get("width_cm", 600.0))
    height = float(p.get("height_cm", 100.0))
    thick = float(p.get("depth_cm", 45.0))
    mas = dict(st["masonry"])
    parts = []
    sockets = []
    if kind == "balustrade":
        m, s = balustrade_mesh(dict(p, width_cm=width), st, slots)
        return m, s, {}
    if kind == "rail":
        kerb = float(p.get("kerb_cm", 40.0))
        kd = float(p.get("kerb_depth_cm", 50.0))
        prof = np.array([[-kd, 0.0], [2.0, 0.0], [2.0, kerb - 4.0], [-2.0, kerb], [-kd, kerb]])
        parts.append(W.moulding(prof, -width / 2.0, width / 2.0, slot=slots["trim"]))
        rail_h = float(p.get("rail_cm", 100.0))
        spacing = float(p.get("post_spacing_cm", 150.0))
        n = max(1, int(round(width / spacing)))
        ys = -width / 2.0 + (np.arange(n) + 0.5) * width / n
        xs = -kd * 0.4
        metal = slots["metal"]
        posts = [np.array([[xs, y, kerb], [xs, y, kerb + rail_h]]) for y in ys]
        parts.append(ap.sweep(np.stack(posts), ap.rect_profile(7.0, 7.0, 0.8), slot=metal, flat=True))
        for z, size in ((kerb + rail_h, 7.0), (kerb + rail_h * 0.5, 4.0)):
            parts.append(ap.sweep(np.array([[[xs, -width / 2.0, z], [xs, width / 2.0, z]]]), ap.rect_profile(size, size * 0.8, 0.6),
                                  slot=metal, flat=True, caps=False))
        # Rivets on the post feet and a sulphur hazard band on the kerb face.
        rv = [(xs + 3.6, y + dy, kerb + 6.0) for y in ys for dy in (-2.0, 2.0)]
        foot = ap.boxes([[xs, y, kerb + 1.0] for y in ys], [16.0, 16.0, 2.0], None, metal)
        parts += [foot, W.domes(np.array(rv)[:, [0, 1, 2]], 1.0, metal)]
        if p.get("hazard", False):
            parts.append(_hazard_strip(-width / 2.0, width / 2.0, kerb * 0.35, kerb * 0.85, 2.2, slots, float(p.get("stripe_cm", 25.0))))
        sockets.append(B.socket("Rail", (xs, 0.0, kerb + rail_h), (0, 0, 0), "attach"))
        return merge(parts), sockets, {}
    # Solid and crenellated: the wall builder with both faces in masonry, then the coping.
    base_h = height if kind == "solid" else float(p.get("base_cm", height * 0.55))
    cfg = {"width": width, "height": base_h, "thickness": thick, "openings": [], "bands": [], "masonry": mas, "faces": "both",
           "end_tags": ("domain", "domain")}
    res = W.build_wall(cfg, slots)
    wall = res.mesh()
    parts.append(wall)
    cop_h = float(p.get("coping_cm", 16.0))
    overhang = float(p.get("coping_overhang_cm", 5.0))
    cop = np.array([[-thick - overhang, 0.0], [overhang, 0.0], [overhang, cop_h * 0.4], [-thick / 2.0, cop_h], [-thick - overhang, cop_h * 0.4]])
    if kind == "solid":
        parts.append(W.moulding(cop + [0.0, base_h], -width / 2.0, width / 2.0, slot=slots["trim"]))
    else:
        merlon = float(p.get("merlon_cm", 120.0))
        crenel = float(p.get("crenel_cm", 70.0))
        pitch = merlon + crenel
        n = max(1, int(round(width / pitch)))
        pitch = width / n
        merlon = pitch - crenel
        top = height
        parts.append(W.moulding(np.array([[-thick - 2.0, 0.0], [2.0, 0.0], [2.0, 6.0], [-thick - 2.0, 6.0]]) + [0.0, base_h],
                                -width / 2.0, width / 2.0, slot=slots["trim"]))
        for k in range(n):
            y0 = -width / 2.0 + k * pitch + crenel / 2.0
            y1 = y0 + merlon
            mcfg = {"width": merlon, "height": top - base_h - 6.0, "thickness": thick, "openings": [], "bands": [],
                    "masonry": dict(mas, period_cm=None, seed=int(mas.get("seed", 1)) + k), "faces": "both"}
            mw = W.build_wall(mcfg, slots).mesh()
            mw.translate((0.0, 0.5 * (y0 + y1), base_h + 6.0))
            parts.append(mw)
            parts.append(W.moulding(cop + [0.0, top], y0 - overhang, y1 + overhang, slot=slots["trim"]))
    return merge(parts), sockets, {}


def _hazard_strip(y0, y1, z0, z1, proud, slots, stripe=25.0):
    """Diagonal sulphur-and-black hazard stripes on a flat face at X = 0 (painted, 0.3 cm proud)."""
    parts = []
    n = int(math.ceil((y1 - y0) / stripe))
    for k in range(n):
        a = y0 + k * stripe
        slot = slots["accent"] if k % 2 == 0 else slots["metal"]
        shear = (z1 - z0) * 0.6
        poly = np.array([[a, z0], [a + stripe, z0], [a + stripe + shear, z1], [a + shear, z1]])
        poly[:, 0] = np.clip(poly[:, 0], y0, y1)
        if pm.signed_area(poly) < 1.0:
            continue
        pos, f, uv = M.prism(poly, np.array(["joint"] * 4, dtype=object), 0.3, 0.0, proud=proud)
        parts.append(M.prisms_to_mesh([(pos, f, uv, 0.5)], slot))
    return merge(parts)


@piece("parapet")
def parapet_piece(spec, p, st, slots):
    """A parapet (see parapet_mesh): kind solid | crenellated | rail | balustrade, width_cm,
    height_cm, depth_cm. Tiles along Y like a bay (Bay_L / Bay_R sockets)."""
    width = float(p.get("width_cm", st["bay_cm"]))
    m, sockets, _ = parapet_mesh(dict(p, width_cm=width), st, slots)
    sockets += [B.socket("Bay_L", (0.0, -width / 2.0, 0.0), (0, 0, 0), "snap"), B.socket("Bay_R", (0.0, width / 2.0, 0.0), (0, 0, 0), "snap")]
    return m, sockets, {"period": width, "collision": "simple"}


# =============================================================================== balustrades

BALUSTER = [[0.0, 0.0], [7.0, 0.0], [7.0, 3.0], [5.6, 4.5], [4.2, 7.0], [5.8, 14.0], [7.2, 22.0], [6.4, 30.0], [4.2, 36.0],
            [3.2, 40.0], [4.6, 43.0], [4.6, 45.0], [3.6, 47.0], [5.4, 52.0], [6.6, 56.0], [6.6, 60.0], [0.0, 60.0]]


def balustrade_mesh(p, st, slots):
    """A balustrade along Y on Z = 0: plinth, vase balusters (spacing_cm), a moulded rail, dies
    at the ends and every die_every_cm."""
    width = float(p.get("width_cm", 600.0))
    height = float(p.get("height_cm", 80.0))
    depth = float(p.get("depth_cm", 30.0))
    spacing = float(p.get("spacing_cm", 25.0))
    slot = slots["trim"]
    base_h, rail_h = 14.0, 13.0
    bal_h = height - base_h - rail_h
    parts = [W.moulding(np.array([[-depth, 0.0], [2.0, 0.0], [2.0, base_h - 3.0], [0.0, base_h], [-depth + 2.0, base_h], [-depth, base_h - 3.0]]),
                        -width / 2.0, width / 2.0, slot=slot)]
    rail = np.array([[-depth - 2.0, 0.0], [3.0, 0.0], [3.0, 4.0], [1.5, 6.0], [3.5, 9.0], [2.0, rail_h], [-depth - 0.0, rail_h],
                     [-depth - 3.5, 9.0], [-depth - 1.5, 6.0], [-depth - 3.0, 4.0]]) + [0.0, height - rail_h]
    parts.append(W.moulding(rail, -width / 2.0, width / 2.0, slot=slot))
    prof = np.asarray(BALUSTER, np.float64)
    prof[:, 1] *= bal_h / 60.0
    prof[:, 0] *= min(1.3, depth / 28.0)
    bal = pm.lathe(prof, 16, slot=slot, crease_deg=45.0)
    die_every = float(p.get("die_every_cm", 300.0))
    die_w = 30.0
    dies = list(np.arange(-width / 2.0, width / 2.0 + 1e-6, die_every)) if die_every else [-width / 2.0, width / 2.0]
    mats = []
    for k in range(len(dies) - 1):
        a, b = dies[k] + die_w / 2.0, dies[k + 1] - die_w / 2.0
        n = max(1, int(round((b - a) / spacing)))
        for y in a + (np.arange(n) + 0.5) * (b - a) / n:
            mats.append(ap.matrix((-depth / 2.0, y, base_h)))
    if mats:
        parts.append(ap.instance(bal, np.stack(mats)))
    for y in dies:
        y0, y1 = max(y - die_w / 2.0, -width / 2.0), min(y + die_w / 2.0, width / 2.0)
        parts.append(W.box_xuv(-depth - 1.0, 1.0, y0, y1, base_h, height - rail_h, slot, chamfer=1.0))
    return merge(parts), [B.socket("Rail", (-depth / 2.0, 0.0, height), (0, 0, 0), "attach")]


@piece("balustrade")
def balustrade_piece(spec, p, st, slots):
    """A balustrade: width_cm, height_cm (default 80), depth_cm, spacing_cm (25), die_every_cm."""
    width = float(p.get("width_cm", st["bay_cm"]))
    m, sockets = balustrade_mesh(dict(p, width_cm=width), st, slots)
    sockets += [B.socket("Bay_L", (0.0, -width / 2.0, 0.0), (0, 0, 0), "snap"), B.socket("Bay_R", (0.0, width / 2.0, 0.0), (0, 0, 0), "snap")]
    return m, sockets, {"period": width, "collision": "simple"}


# ================================================================================== stairs

def stair_mesh(p, st, slots, seed=0):
    """A straight flight climbing along +X from X = 0, centred on Y, its foot at Z = 0: steps
    (riser_cm, tread_cm, count), a landing (landing_cm long) every landing_every steps and at the
    top, cheek walls (cheek: true, in the style's masonry, top following the pitch), a gilt or
    contrasting nosing strip every strip_every steps. Returns (mesh, sockets, top (x, z))."""
    width = float(p.get("width_cm", 300.0))
    riser = float(p.get("riser_cm", 16.0))
    tread = float(p.get("tread_cm", 32.0))
    count = int(p.get("count", 12))
    landing = float(p.get("landing_cm", 0.0))
    landing_every = int(p.get("landing_every", 0))
    nosing = float(p.get("nosing_cm", 3.0))
    strip_every = int(p.get("strip_every", 0))
    slot = slots.get(p.get("slot", "paving"), slots["paving"])
    items = []
    strips = []
    x, z = 0.0, 0.0
    flags = []
    profile_pts = [(0.0, 0.0)]
    cheek_line = []
    for k in range(count):
        z1 = z + riser
        # A tread block: from the riser face (x) back under the next step, nosing proud.
        depth_back = tread + 6.0
        poly_u = np.array([[x - nosing, z], [x + depth_back, z], [x + depth_back, z1], [x - nosing, z1]])
        # Wall-frame trick: build the step as a prism whose "u" is X and "v" is Z, extruded across Y.
        jitter = 0.25 * (M.hash01(seed, k, 2) - 0.5)
        pos, f, uv = M.prism(poly_u, np.array(["joint"] * 4, dtype=object), width - 1.0, 1.2, proud=width / 2.0 - 0.5 + jitter, back=True)
        items.append((pos, f, uv, M.hash01(seed, k, 1)))
        if strip_every and (k + 1) % strip_every == 0:
            sp = np.array([[x - nosing - 0.3, z1 - 3.0], [x + 6.0, z1 - 3.0], [x + 6.0, z1 + 0.25], [x - nosing - 0.3, z1 + 0.25]])
            pos, f, uv = M.prism(sp, np.array(["joint"] * 4, dtype=object), width - 3.0, 0.3, proud=width / 2.0 - 1.5, back=True)
            strips.append((pos, f, uv, 0.5))
        x += tread
        z = z1
        profile_pts.append((x, z))
        cheek_line.append((x - tread, z))
        flags.append(k)
        is_land = landing > 0 and ((landing_every and (k + 1) % landing_every == 0 and k + 1 < count) or k + 1 == count)
        if is_land:
            # Landing slab of paving flags.
            n_f = max(1, int(round(landing / 60.0)))
            m_f = max(1, int(round(width / 60.0)))
            fl = landing / n_f
            fw = width / m_f
            for i in range(n_f):
                for j in range(m_f):
                    poly = np.array([[x + i * fl + 0.4, z - 22.0], [x + (i + 1) * fl - 0.4, z - 22.0], [x + (i + 1) * fl - 0.4, z],
                                     [x + i * fl + 0.4, z]])
                    yj0 = -width / 2.0 + j * fw + 0.4
                    pos, f, uv = M.prism(poly, np.array(["joint"] * 4, dtype=object), fw - 0.8, 1.0,
                                         proud=yj0 + fw - 0.8 + 0.15 * (M.hash01(seed, k, i, j) - 0.5), back=True)
                    items.append((pos, f, uv, M.hash01(seed, k, i, j, 4)))
            x += landing
            profile_pts.append((x, z))
    steps = M.prisms_to_mesh(items, slot)
    # The prisms were built with x = depth across the flight (Y) and (u, v) = (X, Z): swap.
    steps = _swap_xy(steps)
    parts = [steps]
    if strips:
        parts.append(_swap_xy(M.prisms_to_mesh(strips, slots["gilt"])))
    # Solid fill under the flight (a sloping soffit), so the side reads as masonry not air.
    if p.get("cheek", True):
        cheek_h = float(p.get("cheek_cm", 90.0))
        cheek_t = float(p.get("cheek_thickness_cm", 45.0))
        top_line = np.array(profile_pts)
        dom = np.vstack([[[top_line[0, 0] - nosing, 0.0]], [[top_line[-1, 0], 0.0]], top_line[::-1] + [0.0, cheek_h]])
        dom = np.vstack([[[-nosing, 0.0], [top_line[-1, 0], 0.0]], (top_line + [0.0, cheek_h])[::-1]])
        centre = 0.5 * (top_line[-1, 0] - nosing)
        for side in (-1.0, 1.0):
            # The wall's u runs along -X on the +Y side (turned +90 degrees) and +X on the -Y side,
            # so its domain is laid out in u accordingly; its face looks away from the flight.
            sgn = -side
            d_u = dom.copy()
            d_u[:, 0] = sgn * (dom[:, 0] - centre)
            if sgn < 0:
                d_u = d_u[::-1]
            cfg = {"width": float(top_line[-1, 0] + nosing), "height": float(top_line[-1, 1] + cheek_h), "thickness": cheek_t,
                   "openings": [], "bands": [], "masonry": dict(st["masonry"]), "faces": "both", "domain": d_u.tolist()}
            wall = W.build_wall(cfg, slots).mesh()
            wall.rotate("z", 90.0 if side > 0 else -90.0)
            wall.translate((centre, side * (width / 2.0 + cheek_t), 0.0))
            parts.append(wall)
            cop = np.array([[-cheek_t / 2.0 - 4.0, -2.0], [cheek_t / 2.0 + 4.0, -2.0], [cheek_t / 2.0 + 4.0, 7.0], [0.0, 13.0],
                            [-cheek_t / 2.0 - 4.0, 7.0]])
            line = np.column_stack([top_line[:, 0], np.full(len(top_line), side * (width / 2.0 + cheek_t / 2.0)), top_line[:, 1] + cheek_h])
            line = np.vstack([line[:1] - [nosing, 0.0, 0.0], line])
            dense = np.vstack([np.linspace(a, b, 2, endpoint=False) for a, b in zip(line[:-1], line[1:])] + [line[-1:]])
            parts.append(ap.sweep(dense[None], cop, up=ap.UP, slot=slots["trim"], flat=True))
    # Underfill between the steps and the ground, visible from the sides when there are no cheeks.
    under = np.array(profile_pts + [(profile_pts[-1][0], 0.0)])
    under = np.vstack([[[-nosing, 0.0]], under])
    for side in (-1.0, 1.0):
        parts.append(_side_face(under, side * (width / 2.0 - 0.5), side, slot))
    mesh = merge(parts)
    top = profile_pts[-1]
    sockets = [B.socket("Foot", (0.0, 0.0, 0.0), (0, 0, 0), "snap"), B.socket("Head", (top[0], 0.0, top[1]), (0, 0, 0), "snap")]
    return mesh, sockets, top


def _swap_xy(mesh):
    """Prisms built in a frame (depth, along, up) -> (along, depth, up), keeping the winding."""
    m = mesh.copy()
    m.positions = m.positions[:, [1, 0, 2]]
    m.normals = m.normals[:, [1, 0, 2]]
    m.faces = m.faces[:, ::-1].copy()
    return m


def _side_face(poly_xz, y, side, slot):
    p = np.asarray(poly_xz, np.float64)
    if pm.signed_area(p) < 0:
        p = p[::-1]
    tris = pm.triangulate_polygon(p)
    pos = np.column_stack([p[:, 0], np.full(len(p), y), p[:, 1]])
    # CCW in (x, z) faces -y; flip for the +y side.
    if side > 0:
        tris = tris[:, ::-1]
    return Mesh(pos, tris, normals=np.tile([0.0, side, 0.0], (len(p), 1)), uvs=np.stack([p[:, 0], -p[:, 1]], 1), slot=slot)


@piece("stair_flight")
def stair_piece(spec, p, st, slots):
    """A straight stair flight climbing +X: width_cm, riser_cm, tread_cm, count, nosing_cm,
    landing_cm, landing_every, cheek (walls with coping), cheek_cm, strip_every (gilt nosing
    strips). Sockets Foot and Head."""
    mesh, sockets, top = stair_mesh(p, st, slots, spec.seed)
    return mesh, sockets, {"collision": "complex", "batter": False, "extras": {"rise_cm": top[1], "run_cm": top[0]}}


# ================================================================================== columns

def column_mesh(p, slot, seed=0):
    """A turned column on Z = 0: base (attic: plinth, torus, scotia, torus | plain), shaft with
    entasis and optional fluting, capital (tuscan | doric | cushion | bell) under a square abacus."""
    h = float(p.get("height_cm", 400.0))
    d = float(p.get("diameter_cm", 50.0))
    r = d / 2.0
    base_kind = p.get("base", "attic")
    cap_kind = p.get("capital", "tuscan")
    flutes = int(p.get("flutes", 0))
    plinth_h = 0.5 * r if base_kind != "none" else 0.0
    parts = []
    if base_kind != "none":
        parts.append(W.box_xuv(-r * 1.35, r * 1.35, -r * 1.35, r * 1.35, 0.0, plinth_h, slot, chamfer=1.5))
    z = plinth_h
    if base_kind == "attic":
        prof = [[0.0, z], [r * 1.25, z], [r * 1.28, z + 0.12 * r], [r * 1.22, z + 0.24 * r], [r * 1.05, z + 0.3 * r],
                [r * 0.98, z + 0.38 * r], [r * 1.02, z + 0.46 * r], [r * 1.12, z + 0.52 * r], [r * 1.1, z + 0.62 * r],
                [r * 1.02, z + 0.68 * r], [r, z + 0.72 * r], [0.0, z + 0.72 * r]]
        parts.append(pm.lathe(prof, 32, slot=slot, crease_deg=55.0))
        z += 0.72 * r
    cap_h = {"tuscan": 0.9 * r, "doric": 0.8 * r, "cushion": 1.1 * r, "bell": 1.6 * r}.get(cap_kind, 0.9 * r)
    abacus_h = 0.28 * r
    shaft_top = h - cap_h - abacus_h
    zs = np.linspace(z, shaft_top, 14)
    t = (zs - z) / max(shaft_top - z, 1.0)
    rs = r * (1.0 + 0.03 * np.sin(np.pi * np.clip(t * 1.4, 0, 1)) - 0.14 * t)
    prof = np.vstack([[[0.0, z]], np.stack([rs, zs], 1), [[0.0, shaft_top]]])
    modulate = None
    if flutes:
        def modulate(theta, zz, rr):
            groove = np.abs(np.sin(theta * flutes / 2.0)) ** 0.6
            inside = np.clip((zz - z - 0.06 * h) / (0.05 * h), 0, 1) * np.clip((shaft_top - 0.04 * h - zz) / (0.05 * h), 0, 1)
            return 1.0 - 0.05 * inside * (1.0 - groove)
    parts.append(pm.lathe(prof, max(32, flutes * 4), slot=slot, crease_deg=70.0, modulate=modulate))
    rt = rs[-1]
    z = shaft_top
    if cap_kind in ("tuscan", "doric"):
        prof = [[0.0, z], [rt * 1.08, z], [rt * 1.08, z + 0.1 * r], [rt, z + 0.14 * r], [rt, z + 0.42 * cap_h],
                [rt * 1.04, z + 0.46 * cap_h], [rt * 1.2, z + 0.62 * cap_h], [rt * 1.38, z + 0.86 * cap_h], [rt * 1.42, z + cap_h],
                [0.0, z + cap_h]]
    elif cap_kind == "cushion":
        tt = np.linspace(0, 1, 8)
        prof = [[0.0, z]] + [[rt * (1.0 + 0.45 * tt_ ** 1.5), z + cap_h * tt_] for tt_ in tt] + [[0.0, z + cap_h]]
    else:
        tt = np.linspace(0, 1, 8)
        prof = [[0.0, z]] + [[rt * (1.0 + 0.5 * tt_ ** 2.2), z + cap_h * tt_] for tt_ in tt] + [[0.0, z + cap_h]]
    parts.append(pm.lathe(prof, 32, slot=slot, crease_deg=50.0))
    z += cap_h
    a = rt * 1.5
    parts.append(W.box_xuv(-a, a, -a, a, z, z + abacus_h, slot, chamfer=1.2))
    m = merge(parts)
    m.colors[:, 2] = M.hash01(seed, 11)
    return m, h


@piece("column")
def column_piece(spec, p, st, slots):
    """A column: height_cm, diameter_cm, base (attic | plain | none), capital (tuscan | doric |
    cushion | bell), flutes. Sockets Top (abacus) and Base."""
    m, h = column_mesh(p, slots.get(p.get("slot", "trim"), slots["trim"]), spec.seed)
    return m, [B.socket("Top", (0.0, 0.0, h), (0, 0, 0), "attach"), B.socket("Base", (0.0, 0.0, 0.0), (0, 0, 0), "snap")], \
        {"collision": "convex", "batter": False}


# =================================================================================== domes

def _course_profile(profile, course):
    """Add a small step every `course` cm of arc length along a (r, z) profile: the laps of
    sheet or tile courses, so a dome's coursing reads in its silhouette and highlights."""
    p = np.asarray(profile, np.float64)
    seg = np.linalg.norm(np.diff(p, axis=0), axis=1)
    s = np.concatenate([[0.0], np.cumsum(seg)])
    n = max(2, int(s[-1] / course))
    out = []
    for k in range(n):
        a, b = s[-1] * k / n, s[-1] * (k + 1) / n
        ts = np.linspace(a, b, 4)
        pts = np.stack([np.interp(ts, s, p[:, 0]), np.interp(ts, s, p[:, 1])], 1)
        # Outward normal of the profile (pointing away from the axis side).
        d = pts[-1] - pts[0]
        nrm = np.array([d[1], -d[0]]) / max(np.linalg.norm(d), 1e-9)
        lift = np.linspace(1.2, 0.0, 4)[:, None] * nrm * min(1.6, course * 0.06)
        out.append(pts + lift)
    return np.vstack(out)


def dome_mesh(p, slots, seed=0):
    """A dome on a drum: profile hemisphere | pointed | onion | saucer; radius_cm; drum_cm (height,
    0 = none); ribs (count, proud); courses_cm (lap steps); lantern (true); half (a half-dome
    opening to +X, closed by nothing: it sits against a wall)."""
    r = float(p.get("radius_cm", 300.0))
    kind = p.get("profile", "hemisphere")
    drum = float(p.get("drum_cm", 0.0))
    half = bool(p.get("half", False))
    cover = slots.get(p.get("slot", "roof"), slots["roof"])
    trim = slots["trim"]
    parts = []
    z0 = 0.0
    seg = 64
    angle = 180.0 if half else 360.0
    start = -90.0 if half else 0.0
    if drum > 0:
        dprof = [[0.0, 0.0], [r * 1.06, 0.0], [r * 1.06, drum * 0.12], [r * 1.02, drum * 0.16], [r * 1.02, drum * 0.86],
                 [r * 1.1, drum * 0.9], [r * 1.1, drum], [0.0, drum]]
        parts.append(pm.lathe(dprof, seg, angle_deg=angle, start_deg=start, slot=trim, crease_deg=40.0))
        z0 = drum
    t = np.linspace(0.0, 1.0, 40)
    if kind == "hemisphere":
        a = t * np.pi / 2.0
        prof = np.stack([r * np.cos(a), z0 + r * np.sin(a)], 1)
    elif kind == "saucer":
        a = t * np.pi / 2.0
        prof = np.stack([r * np.cos(a), z0 + 0.55 * r * np.sin(a)], 1)
    elif kind == "pointed":
        a = t * np.pi / 2.0
        prof = np.stack([r * np.cos(a) ** 1.0, z0 + 1.35 * r * np.sin(a) ** 1.25], 1)
        prof[:, 0] = r * (1.0 - t ** 1.6) ** 0.85
    elif kind == "onion":
        rr = r * (1.0 + 0.32 * np.sin(np.pi * np.clip(t / 0.55, 0, 1)) ** 1.2) * (1.0 - t ** 2.4)
        prof = np.stack([rr, z0 + 2.1 * r * t], 1)
    else:
        raise ValueError(f"unknown dome profile '{kind}'")
    prof[-1, 0] = 0.0
    course = float(p.get("courses_cm", 0.0))
    shell = _course_profile(prof, course) if course else prof
    shell[-1, 0] = 0.0
    parts.append(pm.lathe(np.vstack([[[r * 1.0, z0]], shell]), seg * 2, angle_deg=angle, start_deg=start, slot=cover, crease_deg=40.0))
    # Eaves ring.
    parts.append(pm.lathe([[r * 0.96, z0 - 6.0], [r * 1.08, z0 - 6.0], [r * 1.08, z0 + 4.0], [r * 0.98, z0 + 8.0]], seg,
                          angle_deg=angle, start_deg=start, slot=trim, crease_deg=40.0))
    ribs = int(p.get("ribs", 0))
    if ribs:
        rib_proud = float(p.get("rib_cm", 8.0))
        s_ = np.linspace(0.0, 1.0, 30)
        rp = np.stack([np.interp(s_, t, prof[:, 0]), np.interp(s_, t, prof[:, 1])], 1)
        paths = []
        for k in range(ribs):
            a = math.radians(start) + math.radians(angle) * (k + (0.0 if half else 0.5)) / (ribs - (1 if half else 0) if half else ribs)
            if half and not (math.radians(start) - 1e-6 <= a <= math.radians(start + angle) + 1e-6):
                continue
            paths.append(np.stack([(rp[:, 0] + rib_proud * 0.4) * math.cos(a), (rp[:, 0] + rib_proud * 0.4) * math.sin(a), rp[:, 1]], 1))
        if paths:
            parts.append(ap.sweep(np.stack(paths), ap.rect_profile(rib_proud * 1.3, rib_proud, 1.0), slot=p.get("rib_slot") and slots.get(p["rib_slot"]) or trim,
                                  flat=True, up=ap.UP))
    top_z = float(prof[:, 1].max())
    if p.get("lantern", False):
        lr = r * 0.18
        lprof = [[0.0, top_z - 10.0], [lr, top_z - 10.0], [lr, top_z + lr * 1.6], [lr * 1.25, top_z + lr * 1.7], [lr * 0.2, top_z + lr * 2.8],
                 [lr * 0.12, top_z + lr * 3.6], [0.0, top_z + lr * 3.9]]
        parts.append(pm.lathe(lprof, 24, slot=cover, crease_deg=40.0))
        top_z += lr * 3.9
    if p.get("finial", True):
        fz = top_z
        fprof = [[0.0, fz - 4.0], [6.0, fz - 4.0], [3.0, fz + 10.0], [7.0, fz + 18.0], [0.5, fz + 40.0], [0.0, fz + 42.0]]
        parts.append(pm.lathe(fprof, 16, slot=slots["gilt"], crease_deg=40.0))
        top_z += 42.0
    m = merge(parts)
    return m, top_z


@piece("dome")
def dome_piece(spec, p, st, slots):
    """A dome or half-dome (see dome_mesh). Sockets Top and Springing."""
    m, top = dome_mesh(p, slots, spec.seed)
    z0 = float(p.get("drum_cm", 0.0))
    return m, [B.socket("Top", (0.0, 0.0, top), (0, 0, 0), "attach"), B.socket("Springing", (0.0, 0.0, z0), (0, 0, 0), "level")], \
        {"collision": "convex", "batter": False, "ao_large": 120.0}


# ==================================================================================== roofs

def _tile_template(kind, w, length, th):
    """A covering unit lying in its plane: X across the course (w), Y up the slope (length),
    Z the plane normal; its tail (lower end) at Y = 0."""
    if kind in ("slate", "tile", "shingle"):
        return pm.bevel_box((w, length, th), radius=0.0, segments=1, center=(0.0, length / 2.0, th / 2.0))
    if kind == "scale":
        t = np.linspace(np.pi, 2 * np.pi, 9)
        outline = np.vstack([np.stack([w / 2 * np.cos(t), w / 2 * 0.9 * np.sin(t) + w / 2 * 0.9], 1)[::-1] * [1, 1],
                             [[w / 2, length], [-w / 2, length]]])
        outline = outline[::-1] if pm.signed_area(outline) < 0 else outline
        return pm.extrude(outline, th, bevel=min(0.4, th * 0.3), bevel_segments=1, crease_deg=40.0)
    if kind == "pantile":
        # S-section: a wide trough and a roll, swept up the slope with a nib at the tail.
        u = np.linspace(-w / 2, w / 2, 13)
        prof = 3.2 * np.sin(np.pi * (u + w / 2) / w * 2.0 - np.pi / 2.0) * np.where(u < w * 0.1, 0.6, 1.0)
        top = np.stack([u, prof + th], 1)
        bot = np.stack([u, prof], 1)[::-1]
        section = np.vstack([bot[::-1], top[::-1]])
        section = section if pm.signed_area(section) > 0 else section[::-1]
        path = np.array([[0.0, 0.0, 0.0], [0.0, length, 0.0]])
        mesh = ap.sweep(path, section, up=np.array([0.0, 0.0, 1.0]), slot="Default", flat=False)
        return mesh
    raise ValueError(f"unknown covering unit '{kind}'")


COVERINGS = {
    # unit, width, length, exposure (course spacing up the slope), thickness, tail lift
    "slate": ("slate", 30.0, 50.0, 21.0, 0.9, 1.6),
    "tile": ("tile", 17.0, 27.0, 10.5, 1.3, 1.4),
    "pantile": ("pantile", 24.0, 36.0, 28.0, 1.4, 1.6),
    "scale": ("scale", 22.0, 36.0, 15.0, 1.6, 1.2),
    "shingle": ("shingle", 14.0, 40.0, 13.0, 1.5, 1.2),
}


def cover_plane(poly_st, frame, covering, slot, seed, gap=0.4, clip_margin=0.0):
    """Covering units over a roof plane. poly_st: the plane's outline in (s across, t up-slope)
    with the eaves at t = 0; frame: (origin, s_dir, t_dir, n_dir) mapping (s, t, n) to the piece.
    Units whose footprint leaves the outline are dropped (hips and valleys get their own
    tiles). Copper is sheets with standing seams."""
    poly = np.asarray(poly_st, np.float64)
    o, sd, td, nd = (np.asarray(v, np.float64) for v in frame)
    rot = np.stack([sd, td, nd], axis=1)
    if covering == "copper":
        return _copper_plane(poly, o, rot, slot, seed)
    unit, w, length, expo, th, lift = COVERINGS[covering]
    template = _tile_template(unit, w, length, th)
    template.set_slot(slot)
    t_lo, t_hi = poly[:, 1].min(), poly[:, 1].max()
    s_lo, s_hi = poly[:, 0].min(), poly[:, 0].max()
    mats, vals = [], []
    rng = np.random.default_rng(seed)
    tilt = math.atan2(lift, length)
    k = 0
    t = t_lo - 4.0
    pitch = w + (gap if unit != "pantile" else -3.0)
    while t < t_hi - expo * 0.3:
        offset = (k % 2) * pitch / 2.0 if unit != "pantile" else 0.0
        lo, hi = M.poly_rows(poly, np.array([t + expo * 0.5]))
        if not np.isnan(lo[0]):
            s = s_lo - offset
            while s < s_hi + pitch:
                c = s + pitch / 2.0
                lo2, hi2 = M.poly_rows(poly, np.array([t + 2.0, t + expo]))
                ok = np.isfinite(lo2).all() and c - w * 0.25 >= max(lo2.max(), lo[0]) - clip_margin and c + w * 0.25 <= min(hi2.min(), hi[0]) + clip_margin
                if ok:
                    jit = rng.normal(0.0, 1.0, 3)
                    r_in = ap.rot("z", jit[0] * (0.8 if unit != "pantile" else 0.3))
                    r_tilt = ap.rot("x", math.degrees(-tilt) + jit[1] * 0.4)
                    ws = 1.0 + (0.08 * jit[2] if unit in ("slate", "shingle") else 0.0)
                    m = np.eye(4)
                    m[:3, :3] = rot @ r_in @ r_tilt @ np.diag([ws, 1.0, 1.0])
                    m[:3, 3] = o + rot @ np.array([c, t, 0.0])
                    mats.append(m)
                    vals.append(rng.random())
                s += pitch
        t += expo
        k += 1
    if not mats:
        return Mesh.empty(slot)
    out = ap.instance(template, np.stack(mats))
    out.colors[:, 2] = np.repeat(np.asarray(vals), template.n_vertices)
    return out


def _copper_plane(poly, o, rot, slot, seed):
    """Copper sheets: the plane itself, standing seams every 52 cm across, welts every 180 cm."""
    parts = []
    p3 = np.column_stack([poly, np.full(len(poly), 0.3)]) @ rot.T + o
    tris = pm.triangulate_polygon(poly)
    nrm = rot[:, 2]
    parts.append(Mesh(p3, tris, normals=np.tile(nrm, (len(p3), 1)), uvs=poly * [1, -1], slot=slot))
    s_lo, s_hi = poly[:, 0].min(), poly[:, 0].max()
    paths = []
    for s in np.arange(s_lo + 26.0, s_hi, 52.0):
        lo, hi = M.poly_columns(poly, np.array([s]))
        if np.isnan(lo[0]) or hi[0] - lo[0] < 5.0:
            continue
        a = np.array([s, lo[0], 0.0]) @ rot.T + o
        b = np.array([s, hi[0], 0.0]) @ rot.T + o
        paths.append(np.stack([a, b]))
    if paths:
        parts.append(ap.sweep(np.stack(paths), np.array([[0.6, 0.0], [0.6, 2.6], [-0.6, 2.6], [-0.6, 0.0]]), up=nrm, slot=slot, flat=True))
    welts = []
    t_lo, t_hi = poly[:, 1].min(), poly[:, 1].max()
    for k, t in enumerate(np.arange(t_lo + 180.0, t_hi, 180.0)):
        lo, hi = M.poly_rows(poly, np.array([t]))
        if np.isnan(lo[0]):
            continue
        a = np.array([lo[0], t, 0.0]) @ rot.T + o
        b = np.array([hi[0], t, 0.0]) @ rot.T + o
        welts.append(np.stack([a, b]))
    if welts:
        parts.append(ap.sweep(np.stack(welts), np.array([[2.0, 0.0], [0.0, 0.9], [-2.0, 0.0]]), up=nrm, slot=slot, flat=True, caps=False))
    m = merge(parts)
    m.colors[:, 2] = Noise(seed).fbm3(m.positions, 1.0 / 150.0, 2) * 0.5 + 0.5
    return m


def ridge_line(a, b, slot, radius=13.0, seg_len=38.0):
    """Half-round ridge or hip tiles from a to b (each tile overlapping the next)."""
    a, b = np.asarray(a, np.float64), np.asarray(b, np.float64)
    length = float(np.linalg.norm(b - a))
    if length < 1.0:
        return Mesh.empty(slot)
    n = max(1, int(math.ceil(length / (seg_len - 4.0))))
    t = np.linspace(0.0, np.pi, 9)
    prof = np.vstack([np.stack([radius * np.cos(t), radius * 0.75 * np.sin(t)], 1), [[-radius + 1.5, 0.0]]])
    tile_paths = []
    d = (b - a) / length
    for k in range(n):
        p0 = a + d * (k * length / n - 2.0 if k else 0.0)
        p1 = a + d * min((k + 1) * length / n + 2.0, length)
        tile_paths.append(np.stack([p0, p1]) + np.array([0.0, 0.0, 0.6 * (k % 2)]))
    return ap.sweep(np.stack(tile_paths), prof[::-1],
                    up=np.array([0.0, 0.0, 1.0]), slot=slot, flat=False)


def roof_mesh(p, st, slots, seed=0):
    """A roof on a rectangular plan: length_cm along Y, depth_cm across X, its wall plate at Z = 0.
    type gable | hip | cone (radius_cm) | onion (radius_cm) | flat; pitch_deg; eaves_cm,
    verge_cm overhangs; covering slate | tile | pantile | scale | shingle | copper; gable_walls
    (masonry gable triangles); fascia and bargeboards in the timber slot."""
    kind = p.get("type", st["roof"].get("type", "gable"))
    covering = p.get("covering", st["roof"].get("covering", "slate"))
    pitch = math.radians(float(p.get("pitch_deg", st["roof"].get("pitch_deg", 45.0))))
    length = float(p.get("length_cm", 600.0))
    depth = float(p.get("depth_cm", 800.0))
    eaves = float(p.get("eaves_cm", st["roof"].get("eaves_cm", 40.0)))
    verge = float(p.get("verge_cm", st["roof"].get("verge_cm", 25.0)))
    roof_slot, ridge_slot, timber = slots["roof"], slots["ridge"], slots["timber"]
    parts = []
    sockets = []
    deck_t = 6.0
    if kind in ("cone", "onion"):
        rad = float(p.get("radius_cm", depth / 2.0))
        if kind == "onion":
            m, top = dome_mesh({"radius_cm": rad, "profile": "onion", "courses_cm": 28.0, "ribs": 12, "rib_cm": 3.0,
                                "slot": "roof", "finial": True}, slots, seed)
            return m, [B.socket("Top", (0, 0, top), (0, 0, 0), "attach")], top
        h = rad * math.tan(pitch)
        unit, w, ln, expo, th, lift = COVERINGS["slate" if covering == "copper" else covering]
        template = _tile_template(unit, w, ln, th)
        template.set_slot(roof_slot)
        slant = (rad + eaves) / math.cos(pitch)
        mats, vals = [], []
        rng = np.random.default_rng(seed)
        k = 0
        t = 0.0
        while t < slant - expo:
            rr = (rad + eaves) * (1.0 - t / slant)
            z = -eaves * math.tan(pitch) + t * math.sin(pitch)
            n = max(4, int(round(2 * math.pi * rr / (w * 0.92))))
            for i in range(n):
                a = 2 * math.pi * (i + 0.5 * (k % 2)) / n
                outward = np.array([math.cos(a), math.sin(a), 0.0])
                tdir = -outward * math.cos(pitch) + np.array([0.0, 0.0, math.sin(pitch)])
                sdir = np.array([-math.sin(a), math.cos(a), 0.0])
                ndir = np.cross(sdir, tdir)
                rot = np.stack([sdir, tdir, ndir], 1) @ ap.rot("x", -math.degrees(math.atan2(lift, ln))) @ ap.rot("z", rng.normal(0, 0.8))
                m = np.eye(4)
                m[:3, :3] = rot @ np.diag([min(1.0, 2 * math.pi * rr / n / w * 1.05), 1.0, 1.0])
                m[:3, 3] = outward * rr + np.array([0.0, 0.0, z])
                mats.append(m)
                vals.append(rng.random())
            t += expo
            k += 1
        cover = ap.instance(template, np.stack(mats))
        cover.colors[:, 2] = np.repeat(np.asarray(vals), template.n_vertices)
        parts.append(cover)
        # Deck cone underneath, the eaves ring and a finial.
        parts.append(pm.lathe([[rad + eaves, -eaves * math.tan(pitch) - 1.0], [0.0, h - 2.0]], 64, slot=timber, crease_deg=60.0))
        parts.append(pm.lathe([[0.0, -eaves * math.tan(pitch) - 6.0], [rad + eaves, -eaves * math.tan(pitch) - 6.0],
                               [rad + eaves, -eaves * math.tan(pitch) - 1.0]], 64, slot=timber, crease_deg=60.0))
        fz = h - 5.0
        parts.append(pm.lathe([[0.0, fz], [7.0, fz], [5.0, fz + 30.0], [10.0, fz + 40.0], [1.0, fz + 90.0], [0.0, fz + 92.0]], 16,
                              slot=slots["metal"], crease_deg=40.0))
        return merge(parts), [B.socket("Top", (0, 0, fz + 92.0), (0, 0, 0), "attach")], h
    if kind == "flat":
        # Stone flags to a fall, with a low upstand round the edge.
        flags = []
        for i, x in enumerate(np.arange(-depth / 2.0, depth / 2.0, 60.0)):
            for j, y in enumerate(np.arange(-length / 2.0, length / 2.0, 60.0)):
                x1, y1 = min(x + 60.0, depth / 2.0), min(y + 60.0, length / 2.0)
                poly = np.array([[y + 0.4, -8.0], [y1 - 0.4, -8.0], [y1 - 0.4, 0.0], [y + 0.4, 0.0]])
                pos, f, uv = M.prism(poly, np.array(["joint"] * 4, dtype=object), x1 - x - 0.8, 0.6, proud=x1 - 0.4, back=True)
                pos[:, 2] += 0.3 * M.hash01(seed, i, j)
                flags.append((pos, f, uv, M.hash01(seed, i, j, 2)))
        parts.append(M.prisms_to_mesh(flags, slots["paving"]))
        return merge(parts), [B.socket("Top", (0, 0, 0), (0, 0, 0), "level")], 0.0
    if kind == "hip" and length < depth:
        m, sockets, top = roof_mesh(dict(p, length_cm=depth, depth_cm=length), st, slots, seed)
        return m.rotate("z", 90.0), sockets, top
    if kind == "hip":
        verge = eaves
    half_d = depth / 2.0
    rise = half_d * math.tan(pitch)
    ridge_z = rise
    slope_len = (half_d + eaves) / math.cos(pitch)
    eave_z = -eaves * math.tan(pitch)
    half_len = length / 2.0 + verge
    ridge_half = max(length / 2.0 - half_d, 0.0) if kind == "hip" else half_len
    up = np.array([0.0, 0.0, 1.0])
    planes = []
    for side in (1.0, -1.0):
        d = np.array([side, 0.0, 0.0])
        if kind == "hip":
            poly = np.array([[-half_len, 0.0], [half_len, 0.0], [ridge_half, slope_len], [-ridge_half, slope_len]])
        else:
            poly = np.array([[-half_len, 0.0], [half_len, 0.0], [half_len, slope_len], [-half_len, slope_len]])
        planes.append((d, half_d + eaves, poly))
    if kind == "hip":
        for side in (1.0, -1.0):
            d = np.array([0.0, side, 0.0])
            poly = np.array([[-(half_d + eaves), 0.0], [half_d + eaves, 0.0], [0.0, slope_len]])
            planes.append((d, half_len, poly))
    for k, (d, reach, poly) in enumerate(planes):
        # Plane frame: s along the eaves, t up the slope, n out of the roof (s x t = n).
        tdir = -d * math.cos(pitch) + up * math.sin(pitch)
        sdir = np.cross(up, d)
        ndir = np.cross(sdir, tdir)
        eave = d * reach + up * eave_z
        parts.append(cover_plane(poly, (eave + ndir * deck_t, sdir, tdir, ndir), covering, roof_slot, seed + 1 + k))
        # Deck (sarking) under the covering, with its soffit.
        rot = np.stack([sdir, tdir, ndir], 1)
        top3 = np.column_stack([poly, np.zeros(len(poly))]) @ rot.T + eave
        tris = pm.triangulate_polygon(poly)
        deck = Mesh(np.vstack([top3 + ndir * deck_t, top3]), np.vstack([tris, tris[:, ::-1] + len(poly)]), slot=timber)
        if np.dot(deck.face_normals()[0][0], ndir) < 0:
            deck.flip()
        parts.append(deck.compute_normals(30.0))
        # Fascia board along the eaves.
        e0 = eave + sdir * poly[:, 0].min() + d * 1.5 - up * 6.0
        e1 = eave + sdir * poly[:, 0].max() + d * 1.5 - up * 6.0
        parts.append(ap.sweep(np.stack([e0, e1])[None], ap.rect_profile(3.0, 20.0, 0.4), slot=timber, flat=True))
    # Ridge and hips.
    rz = ridge_z + deck_t / math.cos(pitch) + 2.0
    if ridge_half > 1.0:
        parts.append(ridge_line((0.0, -ridge_half, rz), (0.0, ridge_half, rz), ridge_slot))
    if kind == "hip":
        for sy in (-1.0, 1.0):
            for sx in (-1.0, 1.0):
                a = np.array([0.0, sy * ridge_half, rz])
                b = np.array([sx * (half_d + eaves), sy * half_len, eave_z + deck_t + 2.0])
                parts.append(ridge_line(b, a, ridge_slot, radius=11.0))
    else:
        # Bargeboards on the verges and, optionally, masonry gable triangles under them.
        for sy in (-1.0, 1.0):
            y = sy * (length / 2.0 + verge)
            for sx in (-1.0, 1.0):
                a = np.array([sx * (half_d + eaves), y, -eaves * math.tan(pitch) - 2.0])
                b = np.array([0.0, y, ridge_z + 2.0])
                parts.append(ap.sweep(np.stack([a, b])[None], ap.rect_profile(3.5, 24.0, 0.5), slot=timber, flat=True))
        if p.get("gable_walls", True):
            thick = float(p.get("gable_thickness_cm", st["wall_cm"]))
            tri = [[-half_d, 0.0], [half_d, 0.0], [0.0, rise]]
            for sy in (-1.0, 1.0):
                cfg = {"width": depth, "height": rise, "thickness": thick, "openings": [], "bands": [], "faces": "front",
                       "masonry": dict(st["masonry"], period_cm=None), "domain": tri, "core_faces": True}
                g = W.build_wall(cfg, slots).mesh()
                g.rotate("z", -90.0 if sy < 0 else 90.0)
                g.translate((0.0, sy * length / 2.0, 0.0))
                parts.append(g)
    m = merge(parts)
    top = ridge_z + 15.0
    sockets.append(B.socket("Ridge", (0.0, 0.0, top), (0, 0, 0), "level"))
    return m, sockets, top


@piece("roof")
def roof_piece(spec, p, st, slots):
    """A roof (see roof_mesh): type gable | hip | cone | onion | flat, covering, pitch_deg,
    length_cm, depth_cm, eaves_cm, verge_cm, radius_cm. Wall plate at Z = 0."""
    m, sockets, top = roof_mesh(p, st, slots, spec.seed)
    sockets.append(B.socket("WallPlate", (0.0, 0.0, 0.0), (0, 0, 0), "snap"))
    return m, sockets, {"collision": "convex", "batter": False, "ground_z": None, "ao_small": 3.0, "ao_large": 50.0}


# ================================================================================= chimneys

@piece("chimney")
def chimney_piece(spec, p, st, slots):
    """A chimney stack on Z = 0: width_cm (Y), depth_cm (X), height_cm, flues (pots), the
    style's masonry on all four faces, oversailing courses and a weathered cap."""
    w, d, h = float(p.get("width_cm", 110.0)), float(p.get("depth_cm", 60.0)), float(p.get("height_cm", 220.0))
    flues = int(p.get("flues", 2))
    mas = dict(st["masonry"], period_cm=None)
    parts = []
    for k, (face_w, rot, off) in enumerate(((w, 0.0, d / 2.0), (d, 90.0, w / 2.0), (w, 180.0, d / 2.0), (d, 270.0, w / 2.0))):
        cfg = {"width": face_w, "height": h - 30.0, "thickness": 20.0, "openings": [], "bands": [], "masonry": dict(mas, seed=mas["seed"] + k),
               "faces": "front", "core_faces": False}
        f = W.build_wall(cfg, slots).mesh()
        f.translate((off, 0.0, 0.0))
        f.rotate("z", rot)
        parts.append(f)
    for i, grow in enumerate((4.0, 8.0)):
        z0 = h - 30.0 + i * 12.0
        parts.append(W.box_xuv(-d / 2 - grow, d / 2 + grow, -w / 2 - grow, w / 2 + grow, z0, z0 + 12.0, slots["trim"], chamfer=1.0))
    parts.append(W.box_xuv(-d / 2 - 4.0, d / 2 + 4.0, -w / 2 - 4.0, w / 2 + 4.0, h - 6.0, h, slots["trim"], chamfer=2.0))
    pot = pm.lathe([[0.0, 0.0], [13.0, 0.0], [13.0, 6.0], [10.5, 10.0], [9.0, 40.0], [11.0, 46.0], [11.0, 50.0], [8.0, 50.0], [7.5, 44.0],
                    [7.5, 8.0], [0.0, 8.0]], 20, slot=slots.get("pot", "Tile_Clay"), crease_deg=45.0)
    ys = (np.arange(flues) - (flues - 1) / 2.0) * (w / max(flues, 1))
    parts.append(ap.instance(pot, np.stack([ap.matrix((0.0, y, h)) for y in ys])))
    return merge(parts), [B.socket("Top", (0.0, 0.0, h), (0, 0, 0), "attach")], {"collision": "simple", "batter": False, "ground_z": None}


# ================================================================================== doors

@piece("door_leaf")
def door_leaf_piece(spec, p, st, slots):
    """A door leaf in its frame, standalone: width_cm, height_cm, arch (flat | segmental | round |
    pointed | oval | horseshoe | shouldered), rise, leaf {style boarded | panelled, studs, straps,
    panels, gilt_edges}. Its face is at X = 0, the threshold at Z = 0."""
    o = M.Opening({"kind": "door", "width": float(p.get("width_cm", st["door"]["width"])),
                   "height": float(p.get("height_cm", st["door"]["height"])), "bottom": 0.0,
                   "arch": p.get("arch", st["door"].get("arch", "flat")), "rise": p.get("rise", st["door"].get("rise")),
                   "ratio": p.get("ratio", st["door"].get("ratio"))})
    leaf = dict(st["door"].get("leaf") or {})
    leaf.update(p.get("leaf") or {})
    parts = W.door_leaf(o.poly, 0.0, slots, leaf, o)
    m = merge(parts)
    return m, [B.socket("Hinge", (0.0, o.u0, 0.0), (0, 0, 0), "pivot")], {"collision": "simple", "batter": False}


# ==================================================================================== lamps

def wall_lamp(slots, lamp, st):
    """A wall bracket with a caged lamp at (u, v) on a facade (face at X = 0). Returns (mesh,
    light position)."""
    u, v = float(lamp.get("u", 0.0)), float(lamp.get("v", 260.0))
    reach = float(lamp.get("reach_cm", 55.0))
    metal = slots["metal"]
    glow = slots["glow"]
    parts = [W.box_xuv(0.0, 2.0, u - 9.0, u + 9.0, v - 18.0, v + 18.0, metal, chamfer=0.4)]
    arm = np.array([[1.0, u, v + 8.0], [reach * 0.6, u, v + 10.0], [reach, u, v]])
    parts.append(ap.tube(arm, 1.8, 8, slot=metal))
    stay = np.array([[1.0, u, v - 14.0], [reach * 0.55, u, v + 9.0]])
    parts.append(ap.tube(stay, 1.2, 6, slot=metal))
    lz = v - 8.0
    cage_r = float(lamp.get("cage_cm", 20.0)) / 2.0
    parts.append(pm.lathe([[0.0, lz - 30.0], [cage_r * 0.8, lz - 28.0], [cage_r, lz - 12.0], [cage_r * 0.8, lz - 4.0], [0.0, lz - 2.0]], 16,
                          slot=glow, crease_deg=50.0).translate((reach, u, 0.0)))
    bars = []
    for k in range(6):
        a = 2 * math.pi * k / 6
        c, s = math.cos(a), math.sin(a)
        bars.append(np.array([[reach + c * cage_r * 0.6, u + s * cage_r * 0.6, lz - 33.0], [reach + c * cage_r * 1.12, u + s * cage_r * 1.12, lz - 16.0],
                              [reach + c * cage_r * 0.5, u + s * cage_r * 0.5, lz + 2.0]]))
    parts.append(ap.tubes(np.stack([ap.resample(b, 5) for b in bars]), 0.8, 5, slot=metal))
    parts.append(pm.lathe([[0.0, lz], [cage_r * 1.3, lz], [cage_r * 0.3, lz + 10.0], [0.0, lz + 12.0]], 16, slot=metal, crease_deg=40.0)
                 .translate((reach, u, 0.0)))
    return merge(parts), (reach, u, lz - 15.0)
