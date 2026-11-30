"""The wall builder behind arch_kit's wall bays, facades, spandrels and cheek walls (no kind here).

build_wall(cfg) lays a wall out in its plane (see arch_masonry: u along the wall, v up, x out of
the face) and returns its parts in that frame, as a list of meshes, plus the exclusion polygons
and some facts for sockets. What a wall has:
- a domain (a rectangle, or any z-convex polygon: a gable, a stair's sloping cheek, a spandrel);
- a core: the mortar plane at x = -recess (seen in the joints), the back face at x = -thickness
  (or a second masonry face), end and top faces where they show;
- masonry units on the face (and optionally on the back face): coursed ashlar, rubble or brick
  bonds, fitted round everything else;
- openings with real reveals: an outer reveal from the face back to the frame plane, a frame
  with glazing bars and glass (or a door leaf), and an inner reveal to the back face;
- surrounds: voussoirs (curved or stepped extrados, a proud keystone), quoined jambs, a
  weathered sill with horns, a plain or stepped lintel, a threshold step;
- horizontal mouldings: plinth, bands (stone, or an iron strap with rivets), cornice, coping.
"""
import math

import numpy as np

from .. import parametric as pm
from ..mesh import Mesh, merge
from . import airship_parts as ap
from . import arch_masonry as M


# ================================================================================ primitives

def plane_strips(domain_poly, holes, x, facing=1.0, slot="Default", u_extra=()):
    """The domain minus the holes as vertical strips of quads at depth x, facing +x (facing 1)
    or -x (-1). Exact along straight edges; curved hole edges follow their vertices."""
    dom = np.asarray(domain_poly, np.float64)
    cols = [dom[:, 0]]
    for h in holes:
        cols += [h[:, 0], h[:, 0] - M.EPS, h[:, 0] + M.EPS]
    cols.append(np.asarray(u_extra, np.float64))
    u = np.unique(np.concatenate(cols))
    u = u[(u >= dom[:, 0].min()) & (u <= dom[:, 0].max())]
    quads = []
    for k in range(len(u) - 1):
        a, b = u[k], u[k + 1]
        if b - a < 1e-6:
            continue
        mid = np.array([0.5 * (a + b)])
        dlo, dhi = M.poly_columns(dom, mid)
        if np.isnan(dlo[0]):
            continue
        ivs = [[dlo[0], dhi[0], ("d", 0), ("d", 1)]]
        for hi_, h in enumerate(holes):
            lo_, up_ = M.poly_columns(h, mid)
            if np.isnan(lo_[0]):
                continue
            out = []
            for iv in ivs:
                if up_[0] <= iv[0] or lo_[0] >= iv[1]:
                    out.append(iv)
                    continue
                if lo_[0] > iv[0]:
                    out.append([iv[0], lo_[0], iv[2], ("h", hi_, 0)])
                if up_[0] < iv[1]:
                    out.append([up_[0], iv[1], ("h", hi_, 1), iv[3]])
            ivs = out
        ends = np.array([a, b])
        dl, dh = M.poly_columns(dom, ends)
        cache = {}
        for iv in ivs:
            vals = []
            for src in (iv[2], iv[3]):
                if src[0] == "d":
                    vals.append(dl if src[1] == 0 else dh)
                else:
                    key = src[1]
                    if key not in cache:
                        cache[key] = M.poly_columns(holes[key], ends)
                    vals.append(cache[key][src[2]])
            lo2, hi2 = vals
            lo2 = np.where(np.isnan(lo2), iv[0], lo2)
            hi2 = np.where(np.isnan(hi2), iv[1], hi2)
            quads.append([[a, lo2[0]], [b, lo2[1]], [b, hi2[1]], [a, hi2[0]]])
    if not quads:
        return Mesh.empty(slot)
    q = np.asarray(quads, np.float64)
    n = len(q)
    pos = np.concatenate([np.full((n, 4, 1), x), q], axis=2).reshape(-1, 3)
    base = 4 * np.arange(n)
    if facing > 0:
        f = np.concatenate([np.stack([base, base + 1, base + 2], 1), np.stack([base, base + 2, base + 3], 1)])
    else:
        f = np.concatenate([np.stack([base, base + 2, base + 1], 1), np.stack([base, base + 3, base + 2], 1)])
    m = Mesh(pos, f, normals=np.tile([facing, 0.0, 0.0], (len(pos), 1)), uvs=np.stack([pos[:, 1], -pos[:, 2]], 1), slot=slot)
    return m.remove_degenerate(1e-6)


def sweep_outline(poly, x_front, x_back, facing="in", slot="Default", skip=None):
    """Quads along a closed outline between two depths. facing "in" looks into the polygon
    (a reveal), "out" away from it (an end face). skip(i) -> True leaves edge i out."""
    p = np.asarray(poly, np.float64)
    if pm.signed_area(p) < 0:
        p = p[::-1]
    k = len(p)
    nxt = np.roll(np.arange(k), -1)
    keep = np.array([not (skip and skip(p[i], p[nxt[i]])) for i in range(k)])
    keep &= np.linalg.norm(p[nxt] - p, axis=1) > 1e-6
    idx = np.nonzero(keep)[0]
    if not len(idx):
        return Mesh.empty(slot)
    a0, a1 = p[idx], p[nxt[idx]]
    quad = np.stack([np.column_stack([np.full(len(idx), x_front), a0]), np.column_stack([np.full(len(idx), x_front), a1]),
                     np.column_stack([np.full(len(idx), x_back), a1]), np.column_stack([np.full(len(idx), x_back), a0])], 1)
    m = len(idx)
    q = 4 * np.arange(m)
    if facing == "out":
        f = np.concatenate([np.stack([q, q + 2, q + 1], 1), np.stack([q, q + 3, q + 2], 1)])
    else:
        f = np.concatenate([np.stack([q, q + 1, q + 2], 1), np.stack([q, q + 2, q + 3], 1)])
    perim = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(np.vstack([p, p[:1]]), axis=0), axis=1))])
    s0, s1 = perim[idx], perim[idx + 1]
    d = x_front - x_back
    uv = np.stack([np.stack([s0, 0 * s0], 1), np.stack([s1, 0 * s1], 1), np.stack([s1, np.full(m, d)], 1),
                   np.stack([s0, np.full(m, d)], 1)], 1).reshape(-1, 2)
    mesh = Mesh(quad.reshape(-1, 3), f, uvs=uv, slot=slot)
    return M._flat_normals(mesh.remove_degenerate(1e-6))


def ring_band(outer, inner, x, facing=1.0, slot="Default"):
    """The flat band between two rings of equal count at depth x."""
    o, i_ = np.asarray(outer, np.float64), np.asarray(inner, np.float64)
    k = len(o)
    pos = np.concatenate([np.column_stack([np.full(k, x), o]), np.column_stack([np.full(k, x), i_])])
    a = np.arange(k)
    b = (a + 1) % k
    f = np.concatenate([np.stack([a, b, b + k], 1), np.stack([a, b + k, a + k], 1)])
    if facing < 0:
        f = f[:, ::-1]
    m = Mesh(pos, f, normals=np.tile([facing, 0.0, 0.0], (2 * k, 1)), uvs=np.stack([pos[:, 1], -pos[:, 2]], 1), slot=slot)
    return m.remove_degenerate(1e-6)


def flat_poly(poly, x, facing=1.0, slot="Default"):
    p = np.asarray(poly, np.float64)
    if pm.signed_area(p) < 0:
        p = p[::-1]
    tris = pm.triangulate_polygon(p)
    if facing < 0:
        tris = tris[:, ::-1]
    pos = np.column_stack([np.full(len(p), x), p])
    return Mesh(pos, tris, normals=np.tile([facing, 0.0, 0.0], (len(p), 1)), uvs=np.stack([p[:, 0], -p[:, 1]], 1), slot=slot)


def moulding(profile_xv, u0, u1, slot="Default", crease=35.0, caps=(True, True)):
    """A horizontal moulding: a closed profile in (x, v) swept straight along u from u0 to u1."""
    prof = np.asarray(profile_xv, np.float64)
    if pm.signed_area(prof) < 0:
        prof = prof[::-1]
    k = len(prof)
    pos = np.concatenate([np.column_stack([prof[:, 0], np.full(k, u0), prof[:, 1]]),
                          np.column_stack([prof[:, 0], np.full(k, u1), prof[:, 1]])])
    a = np.arange(k)
    b = (a + 1) % k
    f = np.concatenate([np.stack([a, b + k, b], 1), np.stack([a, a + k, b + k], 1)])
    perim = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(prof, axis=0), axis=1))])
    uv = np.concatenate([np.stack([np.full(k, u0), -perim], 1), np.stack([np.full(k, u1), -perim], 1)])
    parts = [Mesh(pos, f, uvs=uv, slot=slot)]
    tris = pm.triangulate_polygon(prof)
    for end, u, flip in ((0, u0, False), (1, u1, True)):
        if caps[end]:
            t = tris[:, ::-1] if flip else tris
            parts.append(Mesh(np.column_stack([prof[:, 0], np.full(k, u), prof[:, 1]]), t, uvs=prof * [1, -1], slot=slot))
    m = merge(parts)
    if m.volume() < 0:
        m.flip()
    return m.compute_normals(crease)


def profile(kind, height, proud, v0=0.0, back=4.0):
    """(x, v) closed profiles for horizontal mouldings, sitting on v0 with the wall face at x = 0."""
    h, p = float(height), float(proud)
    b = -float(back)
    if kind == "band":           # a plain string course with a weathered top and a drip
        pts = [[b, 0], [p - 1.0, 0], [p, 1.5], [p, h * 0.7], [p * 0.4, h], [b, h]]
    elif kind == "plinth":       # a battered plinth with a chamfered top
        pts = [[b, 0], [p, 0], [p, h * 0.82], [0.0, h], [b, h]]
    elif kind == "strap":        # an iron strap course
        pts = [[b, 0], [p, 0], [p, h], [b, h]]
    elif kind == "coping":       # a saddle coping over a wall top (x from -p.. to p around 0)
        pts = [[b, 0], [p, 0], [p, h * 0.35], [b * 0.5 + p * 0.5, h], [b, h * 0.35]]
    elif kind == "cornice":      # fillet, cyma recta, corona with a drip, cymatium
        t = np.linspace(0.0, 1.0, 7)
        cyma = [[p * 0.15 + p * 0.45 * tt, h * 0.12 + h * 0.33 * (0.5 - 0.5 * math.cos(math.pi * tt))] for tt in t]
        pts = [[b, 0], [p * 0.12, 0], [p * 0.12, h * 0.1]] + cyma + [[p * 0.62, h * 0.5], [p, h * 0.52], [p, h * 0.78],
                                                                      [p * 0.92, h * 0.84], [p * 0.92, h], [b, h]]
    elif kind == "corbel_table":
        pts = [[b, 0], [p * 0.35, 0], [p * 0.35, h * 0.3], [p * 0.7, h * 0.3], [p * 0.7, h * 0.62], [p, h * 0.62], [p, h], [b, h]]
    else:
        raise ValueError(f"unknown moulding '{kind}'")
    out = np.asarray(pts, np.float64)
    out[:, 1] += v0
    return out


def domes(points_xuv, radius, slot, segments=8):
    """Rivet or stud heads: low domes on the +x face at each (x, u, v)."""
    pts = np.asarray(points_xuv, np.float64).reshape(-1, 3)
    if not len(pts):
        return Mesh.empty(slot)
    t = np.linspace(0.0, math.pi / 2.0, 4)
    prof = np.stack([radius * np.cos(t), radius * 0.55 * np.sin(t)], 1)
    prof[-1, 0] = 0.0
    head = pm.lathe(np.vstack([[0.0, -0.3], [radius, -0.3], prof]), segments, slot=slot, crease_deg=60.0)
    rot = ap.z_to([1.0, 0.0, 0.0])
    mats = np.stack([ap.matrix(p, rot) for p in pts])
    return ap.instance(head, mats)


def ring_tube(points, radius, sides=6, slot="Default"):
    """A closed loop of tube (rings, chain links, shackles) through points (the last point need
    not repeat the first)."""
    p = np.asarray(points, np.float64)
    if len(p) > 2 and np.linalg.norm(p[0] - p[-1]) < 1e-6:
        p = p[:-1]
    return ap.sweep(p[None], ap.circle_profile(radius, sides), slot=slot, closed_path=True, caps=False)


def box_xuv(x0, x1, u0, u1, v0, v1, slot, chamfer=0.0, b=None):
    """An axis-aligned box in the wall frame (optionally chamfered on its front edges)."""
    poly = np.array([[u0, v0], [u1, v0], [u1, v1], [u0, v1]])
    pos, f, uv = M.prism(poly, np.array(["joint"] * 4, dtype=object), x1 - x0, chamfer, proud=x1, back=True)
    return M.prisms_to_mesh([(pos, f, uv, 0.5 if b is None else b)], slot)


# ================================================================================= the wall

DEFAULT_MASONRY = {"bond": "ashlar", "course_cm": 45.0, "course_jitter": 0.1, "length_cm": [60.0, 110.0],
                   "period_cm": None, "joint_cm": 1.2, "recess_cm": 1.5, "depth_cm": 18.0, "chamfer_cm": 1.8,
                   "proud_cm": 1.0, "seed": 1, "min_piece_cm": 4.0}


class WallResult:
    def __init__(self):
        self.parts = []          # meshes in the wall frame (x, u, v)
        self.exclusions = []
        self.openings = []
        self.facts = {}

    def mesh(self):
        return merge([p for p in self.parts if p is not None and p.n_faces])


def build_wall(cfg, slots):
    """Build a wall from cfg (see arch_kit's wall_bay for the fields) with slots
    {wall, mortar, interior, trim, metal, frame, glass, door, door_metal, timber, ...}."""
    res = WallResult()
    width = float(cfg["width"])
    u_min, u_max = -width / 2.0, width / 2.0
    height = float(cfg.get("height", 300.0))
    domain_poly = np.asarray(cfg.get("domain") or [[u_min, 0.0], [u_max, 0.0], [u_max, height], [u_min, height]], np.float64)
    domain = M.Region(domain_poly, "domain")
    thick = float(cfg.get("thickness", 50.0))
    mas = dict(DEFAULT_MASONRY)
    mas.update(cfg.get("masonry") or {})
    joint = float(mas["joint_cm"])
    recess = float(mas["recess_cm"])
    unit_depth = float(mas["depth_cm"])
    faces = cfg.get("faces", "front")           # "front", "both" (freestanding) or "none"
    seed = int(mas.get("seed", 1))

    openings = [M.Opening(o) for o in cfg.get("openings", [])]
    res.openings = openings
    exclusions = []
    surround_parts = []

    # ---- horizontal mouldings (also datum lines for the courses)
    bands = []
    for band in cfg.get("bands", []):
        b0, b1 = float(band["v"]), float(band["v"]) + float(band["height"])
        bands.append((b0, b1, band))
    zones = []
    v_lo, v_hi = float(domain_poly[:, 1].min()), float(domain_poly[:, 1].max())
    cuts = [v_lo] + [b for b0, b1, _ in bands for b in (b0, b1)] + [v_hi]
    cuts = sorted(set(cuts))
    band_spans = [(b0, b1) for b0, b1, _ in bands]
    for z0, z1 in zip(cuts[:-1], cuts[1:]):
        if any(abs(z0 - b0) < 1e-6 and abs(z1 - b1) < 1e-6 for b0, b1 in band_spans):
            continue
        zones.append((z0, z1))

    for op in openings:
        o = op.p
        exclusions.append(M.Region(op.poly, "excl"))
        surround = o.get("surround") or {}
        surround_parts += _surround(op, surround, slots, exclusions, mas, seed)

    for b0, b1, band in bands:
        segs = _band_segments(b0, b1, openings, u_min, u_max)
        for s0, s1 in segs:
            exclusions.append(M.Region(np.array([[s0, b0], [s1, b0], [s1, b1], [s0, b1]]), "excl"))
            kind = band.get("kind", "band")
            slot = slots.get(band.get("slot", "trim"), band.get("slot", slots["trim"]))
            if kind == "strap":
                prof = profile("strap", b1 - b0, float(band.get("proud", 1.2)), b0, back=unit_depth + 1.0)
                res.parts.append(moulding(prof, s0, s1, slot=slots["metal"]))
                pitch = float(band.get("rivet_pitch", 14.0))
                us = np.arange(s0 + pitch / 2.0, s1, pitch)
                rv = [(float(band.get("proud", 1.2)), uu, b0 + (b1 - b0) * f) for uu in us for f in (0.28, 0.72)]
                res.parts.append(domes(rv, float(band.get("rivet_cm", 1.3)), slots["metal"]))
            else:
                prof = profile(kind, b1 - b0, float(band.get("proud", 6.0)), b0, back=unit_depth + 1.0)
                res.parts.append(moulding(prof, s0, s1, slot=slot))

    # ---- masonry units
    rows = M.fit_courses(zones, float(mas["course_cm"]), float(mas.get("course_jitter", 0.0)), seed)
    period = float(mas.get("period_cm") or width)
    length = mas["length_cm"]
    end_tags = tuple(cfg.get("end_tags", ("domain", "domain")))
    face_list = {"front": [1.0], "both": [1.0, -1.0], "none": []}[faces]
    for side in face_list:
        rect_units = M.lay_units(rows, u_min, u_max, mas["bond"], period, length, seed + (0 if side > 0 else 77), joint, end_tags)
        items = []
        for unit in rect_units:
            key = unit[8]
            pieces = M.unit_pieces(unit[:8], domain, exclusions, min_width=float(mas["min_piece_cm"]))
            r = M.hash01(seed, key[0], key[1], 5 if side > 0 else 6)
            proud = float(mas["proud_cm"]) * M.hash01(seed, key[0], key[1], 9)
            for poly, tags in pieces:
                origin = (unit[0] - 37.0 * r * 10.0, unit[2] - 23.0 * r * 7.0)
                pos, f, uv = M.prism(poly, tags, unit_depth, float(mas["chamfer_cm"]), proud=proud, uv_origin=origin)
                items.append((pos, f, uv, r))
        units = M.prisms_to_mesh(items, slots["wall"])
        if side < 0:
            units.positions[:, 0] = -units.positions[:, 0] - thick
            units.normals[:, 0] = -units.normals[:, 0]
            units.faces = units.faces[:, ::-1].copy()
        res.parts.append(units)

    # ---- core: mortar plane, back, ends and top
    holes = [op.poly for op in openings]
    if faces != "none":
        res.parts.append(plane_strips(domain_poly, holes, -recess, 1.0, slots["mortar"]))
    if faces == "both":
        res.parts.append(plane_strips(domain_poly, holes, -thick + recess, -1.0, slots["mortar"]))
    else:
        res.parts.append(plane_strips(domain_poly, holes, -thick, -1.0, slots["interior"]))
    if cfg.get("core_faces", True):
        x_front = -unit_depth if faces != "none" else 0.0
        x_back = -thick + (unit_depth if faces == "both" else 0.0)
        bottom = float(domain_poly[:, 1].min())
        res.parts.append(sweep_outline(domain_poly, x_front, x_back, "out", slots["mortar" if faces == "both" else "wall"],
                                       skip=lambda a, b: abs(a[1] - bottom) < 1e-6 and abs(b[1] - bottom) < 1e-6))
        if faces == "none":
            res.parts.append(plane_strips(domain_poly, holes, 0.0, 1.0, slots["wall"]))

    # ---- openings: reveals, frames, glass, doors
    for op in openings:
        res.parts += _opening_fill(op, thick, unit_depth if faces != "none" else 0.0, slots, faces)
    res.parts += surround_parts
    res.exclusions = exclusions
    res.facts = {"rows": rows, "unit_depth": unit_depth, "thickness": thick, "domain": domain_poly}
    return res


def _band_segments(b0, b1, openings, u_min, u_max):
    """u-intervals of a band between b0 and b1 that no opening crosses."""
    blocked = []
    for op in openings:
        if op.poly[:, 1].max() <= b0 or op.poly[:, 1].min() >= b1:
            continue
        vs = np.linspace(b0, b1, 5)
        lo, hi = M.poly_rows(op.poly, vs)
        ok = ~np.isnan(lo)
        if ok.any():
            blocked.append((float(lo[ok].min()) - 4.0, float(hi[ok].max()) + 4.0))
    segs = [(u_min, u_max)]
    for a, b in blocked:
        out = []
        for s0, s1 in segs:
            if b <= s0 or a >= s1:
                out.append((s0, s1))
                continue
            if a > s0:
                out.append((s0, a))
            if b < s1:
                out.append((b, s1))
        segs = out
    return [(a, b) for a, b in segs if b - a > 5.0]


# ================================================================================ surrounds

def _surround(op, s, slots, exclusions, mas, seed):
    """Voussoirs, jamb stones, sill, lintel and threshold for one opening. Appends their joint-
    grown outlines to exclusions and returns their meshes."""
    parts = []
    joint = float(mas["joint_cm"])
    depth = float(s.get("depth_cm", mas["depth_cm"]))
    chamfer = float(s.get("chamfer_cm", mas["chamfer_cm"]))
    slot = slots.get(s.get("slot", "trim"), slots["trim"])
    items = []
    head_kind = op.arch

    def add(poly, proud=0.0, d=None, b=None, ch=None, tag="excl"):
        poly = np.asarray(poly, np.float64)
        if pm.signed_area(poly) < 0:
            poly = poly[::-1]
        tags = np.array(["joint"] * len(poly), dtype=object)
        pos, f, uv = M.prism(poly, tags, d or depth, chamfer if ch is None else ch, proud=proud)
        items.append((pos, f, uv, M.hash01(seed, int(poly[0, 0] * 10), int(poly[0, 1] * 10)) if b is None else b))
        exclusions.append(M.Region(M.offset_outline(poly, joint * 0.5), tag))

    # Voussoirs round the head.
    vous = s.get("voussoirs")
    if vous and head_kind not in ("flat", "shouldered"):
        pts, nrm = op.head
        along = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
        total = along[-1]
        vw = float(vous.get("width_cm", 30.0))
        n = max(3, int(round(total / vw)))
        if n % 2 == 0:
            n += 1
        if op.kind == "oculus":
            n = max(4, int(round(total / vw)))
        bounds = np.linspace(0.0, total, n + 1)
        vd = float(vous.get("depth_cm", 40.0))
        extrados = vous.get("extrados", "curved")
        key = vous.get("keystone") or {}
        rings = int(vous.get("rings", 1))
        for ring in range(rings):
            r0 = ring * (vd / rings)
            r1 = (ring + 1) * (vd / rings)
            for k in range(n):
                s0, s1 = bounds[k] + joint * 0.5, bounds[k + 1] - joint * 0.5
                ts = np.linspace(s0, s1, max(2, int(math.ceil((s1 - s0) / 4.0)) + 1))
                ip = np.stack([np.interp(ts, along, pts[:, 0]), np.interp(ts, along, pts[:, 1])], 1)
                inn = np.stack([np.interp(ts, along, nrm[:, 0]), np.interp(ts, along, nrm[:, 1])], 1)
                inn /= np.linalg.norm(inn, axis=1, keepdims=True)
                is_key = op.kind != "oculus" and k == n // 2 and ring == rings - 1 and key
                extra = float(key.get("extra", 0.15)) * vd if is_key else 0.0
                inner = ip + inn * (r0 + (joint * 0.5 if ring else 0.0))
                outer = ip + inn * (r1 + extra)
                if extrados == "stepped" and ring == rings - 1:
                    # Each voussoir's back is cut square: up from its lower joint end, across at
                    # the height of its upper one (a stepped extrados that bonds into the courses).
                    e0, e1 = outer[0], outer[-1]
                    if abs(e0[1] - e1[1]) > 2.0:
                        lo_end, hi_end = (e0, e1) if e0[1] < e1[1] else (e1, e0)
                        corner = np.array([lo_end[0], hi_end[1]])
                        outer = np.array([e0, corner, e1]) if e0[1] < e1[1] else np.array([e0, corner, e1])
                    else:
                        top = max(e0[1], e1[1])
                        outer = np.array([[e0[0], top], [e1[0], top]])
                poly = np.vstack([inner, outer[::-1]])
                proud = float(key.get("proud", 0.0)) if is_key else 0.0
                add(poly, proud=proud)
    # Jamb stones (quoins), alternating long and short.
    jambs = s.get("jambs")
    if jambs and op.kind != "oculus":
        long_, short = (float(v) for v in jambs.get("width_cm", [40.0, 25.0]))
        z0 = op.bottom
        z1 = op.spring if head_kind not in ("shouldered",) else op.spring - float(op.p.get("shoulder") or min(25.0, op.width * 0.18))
        if vous and head_kind not in ("flat", "shouldered"):
            z1 = op.spring
        h_nom = float(jambs.get("course_cm", mas["course_cm"]))
        n = max(1, int(round((z1 - z0) / h_nom)))
        edges = np.linspace(z0, z1, n + 1)
        for side, edge_u in ((-1.0, op.u0), (1.0, op.u1)):
            for k in range(n):
                w = long_ if (k + (side > 0)) % 2 == 0 else short
                a, b = edges[k] + joint * 0.5, edges[k + 1] - joint * 0.5
                if side < 0:
                    poly = [[edge_u - w, a], [edge_u, a], [edge_u, b], [edge_u - w, b]]
                else:
                    poly = [[edge_u, a], [edge_u + w, a], [edge_u + w, b], [edge_u, b]]
                add(poly)
    # Lintel over a flat or shouldered head.
    lintel = s.get("lintel")
    if lintel and head_kind in ("flat", "shouldered"):
        h = float(lintel.get("height_cm", 35.0))
        bearing = float(lintel.get("bearing_cm", 25.0))
        top = op.top
        a, b = op.u0 - bearing, op.u1 + bearing
        if lintel.get("kind") == "stepped":
            st = float(lintel.get("step_cm", 14.0))
            inset = float(lintel.get("inset_cm", 30.0))
            poly = [[a, top], [b, top], [b, top + h], [b - inset, top + h], [b - inset, top + h + st],
                    [a + inset, top + h + st], [a + inset, top + h], [a, top + h]]
        else:
            poly = [[a, top], [b, top], [b, top + h], [a, top + h]]
        add(poly, proud=float(lintel.get("proud_cm", 0.0)))
    # Keystone-less flat arch markers are not needed; sill and threshold below.
    if op.kind == "window" and s.get("sill") is not False:
        sill = s.get("sill") or {}
        t = float(sill.get("height_cm", 14.0))
        horn = float(sill.get("horn_cm", 10.0))
        proud = float(sill.get("proud_cm", 5.0))
        reveal = float(op.p.get("reveal_cm", 30.0))
        a, b = op.u0 - horn, op.u1 + horn
        v0, v1 = op.bottom - t, op.bottom
        # Profile in (x, v): back in the reveal at the frame, sloping out to a drip.
        prof = np.array([[-reveal, v0], [proud, v0], [proud, v1 - t * 0.45], [proud - 1.5, v1 - t * 0.35],
                         [0.0, v1 - 1.0], [-reveal, v1]])
        m = moulding(prof, a, b, slot=slot, crease=30.0)
        m.colors[:, 2] = M.hash01(seed, int(a), 77)
        parts.append(m)
        exclusions.append(M.Region(M.offset_outline(np.array([[a, v0], [b, v0], [b, v1], [a, v1]]), joint * 0.5), "excl"))
    if op.kind == "door" and s.get("threshold", True):
        th = s.get("threshold") if isinstance(s.get("threshold"), dict) else {}
        step_d = float(th.get("depth_cm", 32.0))
        step_h = float(th.get("height_cm", 14.0))
        extra = float(th.get("extra_cm", 12.0))
        if op.bottom >= step_h - 1.0:
            m = box_xuv(0.0, step_d, op.u0 - extra, op.u1 + extra, op.bottom - step_h, op.bottom, slot, chamfer=1.5)
            parts.append(m)
    if items:
        parts.insert(0, M.prisms_to_mesh(items, slot))
    return parts


# ================================================================================ fillings

def _opening_fill(op, thick, front_depth, slots, faces):
    """Reveals, frame, glazing bars, glass or door leaf for one opening."""
    o = op.p
    parts = []
    reveal = min(float(o.get("reveal_cm", 30.0)), thick - 4.0)
    frame = o.get("frame") or {}
    fw = float(frame.get("width_cm", 7.0))
    fd = float(frame.get("depth_cm", 8.0))
    xf = -reveal
    has_sill = op.kind == "window" and (o.get("surround") or {}).get("sill") is not False
    bottom = op.bottom

    def is_bottom(a, b):
        return abs(a[1] - bottom) < 1e-6 and abs(b[1] - bottom) < 1e-6

    # Outer reveal from behind the face units to the frame plane (the sill covers its floor).
    is_open = o.get("fill") == "open" or op.kind == "arcade"
    # An open arch down to the foot of the wall (a bridge over water) has no floor.
    skip = is_bottom if has_sill or (is_open and o.get("floor") is False) else None
    parts.append(sweep_outline(op.poly, -front_depth if front_depth else 0.0, xf + fd / 2.0, "in", slots["wall_reveal"], skip=skip))
    back_x = -thick + (front_depth if faces == "both" else 0.0)
    if is_open:
        parts.append(sweep_outline(op.poly, xf + fd / 2.0, back_x, "in", slots["wall_reveal"], skip=skip))
        return parts
    # Inner reveal (splayed a little in thick walls) from the frame to the back face.
    parts.append(sweep_outline(op.poly, xf - fd / 2.0, back_x, "in", slots["interior"]))
    inner = pm.offset_polygon(_ccw(op.poly), fw)
    outer = _ccw(op.poly)
    if op.kind == "door":
        parts += door_leaf(outer, xf, slots, o.get("leaf") or {}, op)
        return parts
    fslot = slots["frame"]
    parts.append(ring_band(outer, inner, xf + fd / 2.0, 1.0, fslot))
    parts.append(ring_band(outer, inner, xf - fd / 2.0, -1.0, fslot))
    parts.append(sweep_outline(inner, xf + fd / 2.0, xf - fd / 2.0, "in", fslot))
    # Glazing bars.
    cols, rows = (o.get("glazing") or [2, 2])
    lo_u, hi_u = inner[:, 0].min(), inner[:, 0].max()
    lo_v, hi_v = inner[:, 1].min(), inner[:, 1].max()
    mw = float(frame.get("bar_cm", 2.6))
    bars = []
    for k in range(1, int(cols)):
        u = lo_u + (hi_u - lo_u) * k / cols
        lo, hi = M.poly_columns(inner, np.array([u]))
        if not np.isnan(lo[0]):
            bars.append(box_xuv(xf - 2.0, xf + 2.0, u - mw / 2.0, u + mw / 2.0, lo[0], hi[0], fslot))
    rect_top = min(op.spring, hi_v) if op.kind != "oculus" else hi_v
    for k in range(1, int(rows)):
        v = lo_v + (rect_top - lo_v) * k / rows
        lo, hi = M.poly_rows(inner, np.array([v]))
        if not np.isnan(lo[0]):
            bars.append(box_xuv(xf - 2.0, xf + 2.0, lo[0], hi[0], v - mw / 2.0, v + mw / 2.0, fslot))
    if op.kind != "oculus" and op.rise > 20.0 and o.get("head_bar", True):
        lo, hi = M.poly_rows(inner, np.array([op.spring]))
        if not np.isnan(lo[0]):
            bars.append(box_xuv(xf - 2.2, xf + 2.2, lo[0], hi[0], op.spring - mw * 0.7, op.spring + mw * 0.7, fslot))
    parts += bars
    glass = slots["glow"] if o.get("lit") else slots["glass"]
    parts.append(flat_poly(inner, xf, 1.0, glass))
    parts.append(flat_poly(inner, xf - 0.5, -1.0, glass))
    return parts


def _ccw(poly):
    p = np.asarray(poly, np.float64)
    return p if pm.signed_area(p) > 0 else p[::-1]


def door_leaf(outline, x_face, slots, leaf, op=None):
    """A door in the outline at depth x_face: a frame, then boarded leaves (planks, strap hinges,
    nail heads, a ring pull) or panelled ones (stiles, rails, raised fields)."""
    style = leaf.get("style", "boarded")
    thick = float(leaf.get("thickness_cm", 7.0))
    fw = float(leaf.get("frame_cm", 9.0))
    wood = slots.get(leaf.get("slot", "door"), slots["door"])
    metal = slots.get(leaf.get("metal_slot", "door_metal"), slots["door_metal"])
    outer = _ccw(outline)
    inner = pm.offset_polygon(outer, fw)
    parts = [ring_band(outer, inner, x_face + 5.0, 1.0, slots["frame"]),
             sweep_outline(inner, x_face + 5.0, x_face - thick, "in", slots["frame"]),
             ring_band(outer, inner, x_face - thick - 2.0, -1.0, slots["frame"])]
    leaf_front = x_face + 1.0
    dom = M.Region(inner, "domain")
    lo_u, hi_u = inner[:, 0].min(), inner[:, 0].max()
    lo_v, hi_v = inner[:, 1].min(), inner[:, 1].max()
    width = hi_u - lo_u
    two = width > float(leaf.get("double_over_cm", 150.0))
    meet = 0.5 * (lo_u + hi_u)
    items = []
    seed = int(leaf.get("seed", 3))
    if style == "boarded":
        bw = float(leaf.get("board_cm", 15.0))
        n = max(3, int(round(width / bw)))
        edges = np.linspace(lo_u, hi_u, n + 1)
        if two:
            edges = np.unique(np.concatenate([edges, [meet]]))
        for k in range(len(edges) - 1):
            rect = (edges[k] + 0.3, edges[k + 1] - 0.3, lo_v, hi_v + 1.0, "joint", "joint", "domain", "domain")
            for poly, tags in M.unit_pieces(rect, dom, [], min_width=1.0):
                pos, f, uv = M.prism(poly, tags, thick, 0.7, proud=leaf_front, back=True,
                                     uv_origin=(edges[k] * 3.1, 0.0))
                items.append((pos, f, uv, M.hash01(seed, k, 1)))
        parts.append(M.prisms_to_mesh(items, wood))
        # Strap hinges from the hinge side, with nail heads.
        straps = []
        heads = []
        hinge_sides = [(lo_u, 1.0, meet if two else hi_u)] + ([(hi_u, -1.0, meet)] if two else [])
        sh = float(leaf.get("strap_cm", 6.0))
        rect_top = min(hi_v, op.spring if op is not None and op.kind != "oculus" else hi_v)
        for v in np.linspace(lo_v + 0.18 * (rect_top - lo_v), rect_top - 0.12 * (rect_top - lo_v), int(leaf.get("straps", 3))):
            for u_edge, sgn, u_far in hinge_sides:
                length = abs(u_far - u_edge) * 0.82
                a, b = sorted((u_edge, u_edge + sgn * length))
                poly = np.array([[a, v - sh / 2], [b, v - sh / 2], [b, v + sh / 2], [a, v + sh / 2]])
                pos, f, uv = M.prism(poly, np.array(["joint"] * 4, dtype=object), 0.9, 0.3, proud=leaf_front + 0.9, back=False)
                straps.append((pos, f, uv, 0.4))
                for uu in np.linspace(a + 4.0, b - 4.0, max(2, int((b - a) / 14.0))):
                    heads.append((leaf_front + 0.9, uu, v))
                tip = b if sgn > 0 else a
                heads.append((leaf_front + 0.9, tip, v))
        if straps:
            parts.append(M.prisms_to_mesh(straps, metal))
        if leaf.get("studs"):
            pitch = float(leaf.get("stud_pitch_cm", 18.0))
            for uu in np.arange(lo_u + pitch / 2, hi_u, pitch):
                for vv in np.arange(lo_v + pitch / 2, hi_v, pitch):
                    lo, hi = M.poly_columns(inner, np.array([uu]))
                    if not np.isnan(lo[0]) and lo[0] + 4.0 < vv < hi[0] - 4.0:
                        heads.append((leaf_front, uu, vv))
        parts.append(domes(heads, float(leaf.get("head_cm", 1.4)), metal))
    else:
        # Panelled: a leaf slab with raised, bevelled fields.
        pos, f, uv = M.prism(inner, np.array(["domain"] * len(inner), dtype=object), thick, 0.0, proud=leaf_front, back=True)
        parts.append(M.prisms_to_mesh([(pos, f, uv, 0.5)], wood))
        stile = float(leaf.get("stile_cm", 14.0))
        cols = 2 if two else 1
        rows_ = int(leaf.get("panels", 3))
        cw = width / cols
        fields = []
        for c in range(cols):
            u0 = lo_u + c * cw + stile
            u1 = lo_u + (c + 1) * cw - stile
            ph = (hi_v - lo_v - stile * (rows_ + 1)) / rows_
            for r in range(rows_):
                v0 = lo_v + stile + r * (ph + stile)
                rect = (u0, u1, v0, v0 + ph, "joint", "joint", "joint", "joint")
                for poly, tags in M.unit_pieces(rect, M.Region(pm.offset_polygon(inner, stile), "domain"), [], min_width=5.0):
                    tags = np.array(["joint"] * len(poly), dtype=object)
                    p2, f2, uv2 = M.prism(poly, tags, 2.0, min(4.0, ph * 0.2), proud=leaf_front + 2.0)
                    fields.append((p2, f2, uv2, M.hash01(seed, c, r)))
        if fields:
            parts.append(M.prisms_to_mesh(fields, slots.get(leaf.get("panel_slot", "door"), wood)))
        if leaf.get("gilt_edges"):
            parts.append(ring_band(inner, pm.offset_polygon(inner, 2.5), leaf_front + 0.05, 1.0, slots.get("gilt", metal)))
    # Ring pull and rose on the closing side.
    ring_u = (meet - 12.0) if two else hi_u - 16.0
    rect_top = min(hi_v, op.spring) if op is not None and op.kind != "oculus" else hi_v
    ring_v = lo_v + min(105.0, 0.5 * (rect_top - lo_v))
    parts.append(domes([(leaf_front, ring_u, ring_v)], 4.5, metal, 10))
    t = np.linspace(0.0, 2.0 * math.pi, 17)
    rr = float(leaf.get("ring_cm", 7.0))
    ring_pts = np.stack([np.full(17, leaf_front + 2.4), ring_u + rr * np.sin(t), ring_v - rr + rr * np.cos(t)], 1)
    parts.append(ring_tube(ring_pts, 0.9, 6, slot=metal))
    return parts
