"""Masonry in a wall plane, for the arch_kit generator (no generator kind lives here).

A wall is laid out in its own plane: u runs along the wall (cm), v up (cm), and the third axis
x is the wall normal, +x out of the facade. Front faces sit at x = 0; the wall body runs back to
x = -thickness. wall_to_world() maps (x, u, v) to the piece's frame (a straight wall becomes
X = x, Y = u, Z = v, so the facade faces +X; a curved wall follows a path).

The pieces:
- Outlines: arch heads (flat, segmental, round, pointed, oval, horseshoe, shouldered), opening
  outlines and the voussoir ring around a head.
- Regions: every outline is a polygon that a vertical line crosses once (z-convex), so a column
  of the wall is an interval per polygon. A unit (stone or brick) is the part of its course
  rectangle that is inside the wall's domain and outside every exclusion (openings, surrounds,
  bands), split into pieces where an exclusion cuts it in two.
- Units: chamfered prisms built from those polygons (front face, chamfer ring, sides; no back
  unless asked). Edges on the domain boundary (bay ends, gable rakes) are left square, so two
  bays laid side by side join without a seam; every other edge is chamfered.
- Courses: course heights fit the zones between datum lines (plinth, bands, cornice); unit
  lengths repeat with a period that divides the bay width, and every random choice is keyed by
  (course, unit in the period), so equal bays tile seamlessly along a street.
"""
import math

import numpy as np

from .. import parametric as pm
from ..mesh import Mesh

EPS = 0.01  # cm: columns are sampled just either side of every exclusion vertex


# ===================================================================================== heads

def head_rise(kind, width, rise=None, ratio=None, horseshoe_deg=25.0, shoulder=None):
    """Height of an arch head above its springing line."""
    w = float(width)
    if kind in ("flat", "shouldered"):
        return 0.0
    if kind == "round":
        return w / 2.0
    if kind == "segmental":
        return float(rise if rise is not None else w * 0.2)
    if kind == "oval":
        return float(rise if rise is not None else w * 0.36)
    if kind == "pointed":
        r = float(ratio if ratio is not None else 1.0) * w
        return math.sqrt(max(r * r - (r - w / 2.0) ** 2, 0.0))
    if kind == "horseshoe":
        phi = math.radians(horseshoe_deg)
        r = (w / 2.0) / math.cos(phi)
        return r + r * math.sin(phi)
    raise ValueError(f"unknown arch '{kind}' (flat, shouldered, segmental, round, pointed, oval, horseshoe)")


def head_curve(kind, u0, u1, vs, rise=None, ratio=None, horseshoe_deg=25.0, step_cm=4.0, shoulder=None):
    """Points of an arch head from the right springing (u1, vs) to the left (u0, vs), and unit
    normals pointing away from the opening (into the masonry). Arcs are sampled every step_cm."""
    w = u1 - u0
    uc = 0.5 * (u0 + u1)

    def arc(c, r, a0, a1):
        n = max(3, int(math.ceil(abs(a1 - a0) * r / step_cm)) + 1)
        t = np.linspace(a0, a1, n)
        d = np.stack([np.cos(t), np.sin(t)], 1)
        return np.asarray(c) + r * d, d

    if kind == "flat":
        return np.array([[u1, vs], [u0, vs]]), np.array([[0.0, 1.0], [0.0, 1.0]])
    if kind == "shouldered":
        s = float(shoulder if shoulder is not None else min(25.0, w * 0.18))
        p = np.array([[u1, vs - s], [u1 - s, vs - s], [u1 - s, vs], [u0 + s, vs], [u0 + s, vs - s], [u0, vs - s]])
        n = np.array([[0.0, 1.0], [1.0, 0.0], [0.0, 1.0], [0.0, 1.0], [-1.0, 0.0], [0.0, 1.0]])
        return p, n
    if kind == "round":
        return arc((uc, vs), w / 2.0, 0.0, math.pi)
    if kind == "segmental":
        r_ = float(rise if rise is not None else w * 0.2)
        radius = (w * w / 4.0 + r_ * r_) / (2.0 * r_)
        c = (uc, vs + r_ - radius)
        a0 = math.atan2(vs - c[1], w / 2.0)
        return arc(c, radius, a0, math.pi - a0)
    if kind == "oval":
        a, b = w / 2.0, float(rise if rise is not None else w * 0.36)
        n = max(5, int(math.ceil(math.pi * (a + b) / 2.0 / step_cm)) + 1)
        t = np.linspace(0.0, math.pi, n)
        p = np.stack([uc + a * np.cos(t), vs + b * np.sin(t)], 1)
        g = np.stack([np.cos(t) / a, np.sin(t) / b], 1)
        return p, g / np.linalg.norm(g, axis=1, keepdims=True)
    if kind == "pointed":
        radius = float(ratio if ratio is not None else 1.0) * w
        apex = math.acos(np.clip((radius - w / 2.0) / radius, -1.0, 1.0))
        right, nr = arc((u1 - radius, vs), radius, 0.0, apex)
        left, nl = arc((u0 + radius, vs), radius, math.pi - apex, math.pi)
        return np.vstack([right, left[1:]]), np.vstack([nr, nl[1:]])
    if kind == "horseshoe":
        phi = math.radians(horseshoe_deg)
        radius = (w / 2.0) / math.cos(phi)
        return arc((uc, vs + radius * math.sin(phi)), radius, -phi, math.pi + phi)
    raise ValueError(f"unknown arch '{kind}'")


class Opening:
    """One opening in a wall: a door, window, arcade or oculus.

    params (cm, in the wall plane): u (centre), width, height (bottom to crown), bottom (sill or
    threshold height), arch, rise, ratio, horseshoe_deg, shoulder, kind ("door", "window",
    "arcade", "oculus"), plus everything the wall builder reads (reveal, surround, frame, ...)."""

    def __init__(self, p):
        self.p = dict(p)
        self.kind = p.get("kind", "window")
        self.width = float(p["width"])
        self.height = float(p["height"])
        self.u = float(p.get("u", 0.0))
        self.bottom = float(p.get("bottom", 0.0 if self.kind in ("door", "arcade") else 90.0))
        self.arch = p.get("arch", "flat")
        self.u0, self.u1 = self.u - self.width / 2.0, self.u + self.width / 2.0
        if self.kind == "oculus":
            self.rise = self.height / 2.0
            self.spring = self.bottom + self.height / 2.0
            t = np.linspace(0.0, 2.0 * math.pi, max(24, int(math.pi * (self.width + self.height) / 2.0 / 4.0)), endpoint=False)
            a, b = self.width / 2.0, self.height / 2.0
            self.poly = np.stack([self.u + a * np.cos(t), self.spring + b * np.sin(t)], 1)
            g = np.stack([np.cos(t) / a, np.sin(t) / b], 1)
            self.head = (np.vstack([self.poly, self.poly[:1]]), np.vstack([g, g[:1]]) / np.linalg.norm(np.vstack([g, g[:1]]), axis=1, keepdims=True))
            return
        self.rise = head_rise(self.arch, self.width, p.get("rise"), p.get("ratio"), p.get("horseshoe_deg", 25.0), p.get("shoulder"))
        self.spring = self.bottom + self.height - self.rise
        if self.spring <= self.bottom + 1.0:
            raise ValueError(f"opening {self.width}x{self.height}: the {self.arch} head needs more height")
        pts, nrm = head_curve(self.arch, self.u0, self.u1, self.spring, p.get("rise"), p.get("ratio"), p.get("horseshoe_deg", 25.0),
                              shoulder=p.get("shoulder"))
        self.head = (pts, nrm)
        poly = [[self.u0, self.bottom], [self.u1, self.bottom]]
        if self.arch == "shouldered":
            poly += pts.tolist()
        else:
            poly += pts.tolist()
        self.poly = _dedupe(np.asarray(poly, np.float64))

    @property
    def top(self):
        return float(self.poly[:, 1].max())


def _dedupe(poly, tol=1e-6):
    keep = np.ones(len(poly), bool)
    d = np.linalg.norm(np.diff(np.vstack([poly, poly[:1]]), axis=0), axis=1)
    keep[1:] = d[:-1] > tol
    if d[-1] <= tol:
        keep[-1] = False
    return poly[keep]


def offset_outline(poly, distance):
    """Offset a counter-clockwise polygon outward (distance > 0) with mitred corners."""
    p = np.asarray(poly, np.float64)
    if pm.signed_area(p) < 0:
        p = p[::-1]
    return pm.offset_polygon(p, -distance)


# =================================================================================== regions

def poly_columns(poly, u):
    """For each column u, the interval (lo, hi) where the vertical line crosses the polygon
    (NaN where it misses). The polygon must be crossed once (z-convex)."""
    a = np.asarray(poly, np.float64)
    b = np.roll(a, -1, axis=0)
    U = np.asarray(u, np.float64)[:, None]
    ua, ub = a[None, :, 0], b[None, :, 0]
    lo_u, hi_u = np.minimum(ua, ub), np.maximum(ua, ub)
    span = hi_u - lo_u
    hit = (U >= lo_u - 1e-9) & (U <= hi_u + 1e-9)
    t = np.where(span > 1e-9, (U - ua) / np.where(np.abs(ub - ua) > 1e-9, ub - ua, 1.0), 0.0)
    v = a[None, :, 1] + np.clip(t, 0.0, 1.0) * (b[None, :, 1] - a[None, :, 1])
    vmax_edge = np.maximum(a[None, :, 1], b[None, :, 1])
    vmin_edge = np.minimum(a[None, :, 1], b[None, :, 1])
    lo = np.where(hit, np.where(span > 1e-9, v, vmin_edge), np.inf).min(axis=1)
    hi = np.where(hit, np.where(span > 1e-9, v, vmax_edge), -np.inf).max(axis=1)
    miss = ~np.isfinite(lo)
    lo[miss] = np.nan
    hi[miss] = np.nan
    return lo, hi


def poly_rows(poly, v):
    """For each row v, the interval (lo, hi) in u where the horizontal line crosses the polygon."""
    p = np.asarray(poly, np.float64)[:, ::-1]
    return poly_columns(p, v)


class Region:
    """A polygon used as a domain or an exclusion, with a tag for chamfer decisions."""

    def __init__(self, poly, tag="excl"):
        self.poly = np.asarray(poly, np.float64)
        self.tag = tag
        self.lo = self.poly.min(axis=0)
        self.hi = self.poly.max(axis=0)


def _subtract(intervals, a, b, tag):
    """intervals: [[lo, hi, lo_tag, hi_tag], ...]; remove (a, b)."""
    out = []
    for lo, hi, tl, th in intervals:
        if b <= lo or a >= hi:
            out.append([lo, hi, tl, th])
            continue
        if a > lo:
            out.append([lo, a, tl, tag])
        if b < hi:
            out.append([b, hi, tag, th])
    return out


def unit_pieces(rect, domain, exclusions, min_width=3.0, min_height=2.0, min_area=40.0, step=None):
    """The parts of rect = (u0, u1, v0, v1, left_tag, right_tag, bottom_tag, top_tag) inside the
    domain and outside the exclusions. Returns [(polygon (K, 2) CCW, edge_tags (K,))]: edge i runs
    from vertex i to i + 1 and is tagged "joint", "excl" or "domain" by what made it."""
    u0, u1, v0, v1, tl, tr, tb, tt = rect
    hits = [e for e in exclusions if e.hi[0] > u0 and e.lo[0] < u1 and e.hi[1] > v0 and e.lo[1] < v1]
    dom_hit = domain is not None and not (domain.lo[0] <= u0 and domain.hi[0] >= u1 and _rect_inside(domain, u0, u1, v0, v1))
    if not hits and not dom_hit:
        poly = np.array([[u0, v0], [u1, v0], [u1, v1], [u0, v1]])
        return [(poly, np.array([tb, tr, tt, tl], dtype=object))]
    cols = [u0, u1]
    for e in hits + ([domain] if dom_hit else []):
        inside = e.poly[(e.poly[:, 0] > u0) & (e.poly[:, 0] < u1), 0]
        cols.extend(inside.tolist())
        cols.extend((inside - EPS).tolist())
        cols.extend((inside + EPS).tolist())
    if step:
        cols.extend(np.arange(u0, u1, step).tolist())
    cols = np.unique(np.clip(np.asarray(cols), u0, u1))
    # Per column: the free intervals with the tag of what bounds them.
    dlo = dhi = None
    if dom_hit:
        dlo, dhi = poly_columns(domain.poly, cols)
    ex = [(e, poly_columns(e.poly, cols)) for e in hits]
    columns = []
    empty_by_domain = np.zeros(len(cols), bool)
    for k, u in enumerate(cols):
        lo, hi, a_tag, b_tag = v0, v1, tb, tt
        if dom_hit:
            if np.isnan(dlo[k]) or dlo[k] >= v1 or dhi[k] <= v0:
                empty_by_domain[k] = True
                columns.append([])
                continue
            if dlo[k] > lo:
                lo, a_tag = dlo[k], "domain"
            if dhi[k] < hi:
                hi, b_tag = dhi[k], "domain"
        ivs = [[lo, hi, a_tag, b_tag]] if hi > lo else []
        for e, (elo, ehi) in ex:
            if not np.isnan(elo[k]) and ivs:
                ivs = _subtract(ivs, elo[k], ehi[k], e.tag)
        columns.append([iv for iv in ivs if iv[1] - iv[0] > 1e-6])
    # Link intervals of neighbouring columns into pieces.
    pieces, open_ = [], []
    for k, u in enumerate(cols):
        nxt = []
        used = set()
        for piece in open_:
            last = piece[-1]
            match = None
            for j, iv in enumerate(columns[k]):
                if j in used:
                    continue
                if iv[0] < last[2] and iv[1] > last[1]:
                    match = j
                    break
            if match is None:
                pieces.append(piece)
            else:
                used.add(match)
                iv = columns[k][match]
                piece.append((u, iv[0], iv[1], iv[2], iv[3]))
                nxt.append(piece)
        for j, iv in enumerate(columns[k]):
            if j not in used:
                nxt.append([(u, iv[0], iv[1], iv[2], iv[3])])
        open_ = nxt
    pieces.extend(open_)
    out = []
    for piece in pieces:
        if len(piece) < 2:
            continue
        us = np.array([c[0] for c in piece])
        los = np.array([c[1] for c in piece])
        his = np.array([c[2] for c in piece])
        width = us[-1] - us[0]
        if width < min_width or (his - los).max() < min_height:
            continue
        area = float(np.sum(0.5 * (his[1:] - los[1:] + his[:-1] - los[:-1]) * np.diff(us)))
        if area < min_area:
            continue
        k0 = int(np.searchsorted(cols, us[0]))
        k1 = int(np.searchsorted(cols, us[-1]))
        left_tag = tl if abs(us[0] - u0) < 1e-6 else ("domain" if dom_hit and empty_by_domain[max(k0 - 1, 0)] else "excl")
        right_tag = tr if abs(us[-1] - u1) < 1e-6 else ("domain" if dom_hit and empty_by_domain[min(k1 + 1, len(cols) - 1)] else "excl")
        bottom = [(us[i], los[i], piece[i][3]) for i in range(len(us))]
        top = [(us[i], his[i], piece[i][4]) for i in range(len(us))][::-1]
        pts, tags = [], []
        for i, (u, v, tag) in enumerate(bottom):
            pts.append((u, v))
            tags.append(right_tag if i == len(bottom) - 1 else tag)
        for i, (u, v, tag) in enumerate(top):
            pts.append((u, v))
            nxt_tag = left_tag if i == len(top) - 1 else top[i + 1][2]
            tags.append(nxt_tag)
        poly, tags = _simplify(np.asarray(pts), np.asarray(tags, dtype=object))
        if len(poly) >= 3 and pm.signed_area(poly) > min_area * 0.5:
            out.append((poly, tags))
    return out


def _rect_inside(region, u0, u1, v0, v1):
    lo, hi = poly_columns(region.poly, np.array([u0 + EPS, 0.5 * (u0 + u1), u1 - EPS]))
    return bool(np.all(np.isfinite(lo)) and np.all(lo <= v0 + 1e-6) and np.all(hi >= v1 - 1e-6))


def _simplify(poly, tags, tol=1e-3):
    """Drop repeated and collinear points (keeping tag changes)."""
    keep = []
    n = len(poly)
    for i in range(n):
        a, b, c = poly[i - 1], poly[i], poly[(i + 1) % n]
        if np.linalg.norm(b - a) < 0.05:
            continue
        cross = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0])
        if abs(cross) < tol * max(np.linalg.norm(c - a), 1.0) and tags[i - 1] == tags[i]:
            continue
        keep.append(i)
    if len(keep) < 3:
        return poly, tags
    return poly[keep], tags[keep]


# ===================================================================================== units

def _inset(poly, dist):
    """Move each edge i (vertex i to i + 1) inward by dist[i]; mitred, robust for collinear edges."""
    p = np.asarray(poly, np.float64)
    n = len(p)
    e = np.roll(p, -1, axis=0) - p
    length = np.maximum(np.linalg.norm(e, axis=1, keepdims=True), 1e-12)
    d = e / length
    nrm = np.stack([-d[:, 1], d[:, 0]], 1)            # inward (left of a CCW edge)
    out = np.empty_like(p)
    for i in range(n):
        j = i - 1
        n1, n2 = nrm[j], nrm[i]
        d1, d2 = dist[j], dist[i]
        # Lines: x . n1 = p_i . n1 + d1 and x . n2 = p_i . n2 + d2.
        a = np.array([n1, n2])
        det = np.linalg.det(a)
        if abs(det) < 0.15:
            out[i] = p[i] + 0.5 * (n1 * d1 + n2 * d2) / max(0.5 * (1.0 + float(n1 @ n2)), 0.5)
        else:
            out[i] = np.linalg.solve(a, np.array([p[i] @ n1 + d1, p[i] @ n2 + d2]))
    return out


def prism(poly, tags, depth, chamfer, proud=0.0, back=False, chamfer_tags=("joint", "excl"), uv_origin=(0.0, 0.0)):
    """A chamfered prism from a CCW outline in the wall plane: front face at x = proud, a
    chamfer of `chamfer` cm on edges whose tag is in chamfer_tags, sides back to x = proud - depth.
    Returns (positions (N, 3) as (x, u, v), faces, uvs) with flat-shading vertex groups."""
    p = np.asarray(poly, np.float64)
    if pm.signed_area(p) < 0:
        p = p[::-1]
        tags = np.roll(tags[::-1], -1)
    k = len(p)
    c = min(chamfer, depth * 0.45)
    dist = np.array([c if t in chamfer_tags else 0.0 for t in tags])
    inner = _inset(p, dist) if c > 0 else p.copy()
    if c > 0 and (pm.signed_area(inner) <= 0.2 * pm.signed_area(p) or not np.all(np.isfinite(inner))):
        inner, dist, c = p.copy(), np.zeros(k), 0.0
    tris = pm.triangulate_polygon(inner)
    if len(tris) < k - 2:
        tris = pm.triangulate_polygon(p)
        inner = p.copy()
        dist[:] = 0.0
    pos, faces, uvs = [], [], []
    base = 0
    ou, ov = uv_origin
    # Front.
    pos.append(np.column_stack([np.full(k, proud), inner]))
    faces.append(tris)
    uvs.append(np.column_stack([inner[:, 0] - ou, -(inner[:, 1] - ov)]))
    base += k
    # Chamfer ring and sides: one quad per edge, own vertices (flat shading).
    nxt = np.roll(np.arange(k), -1)
    x0, x1, x2 = proud, proud - c, proud - depth
    rings = []
    if c > 0:
        rings.append((inner, x0, p, x1))
    rings.append((p, x1 if c > 0 else x0, p, x2))
    perim = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(np.vstack([p, p[:1]]), axis=0), axis=1))])
    for (ra, xa, rb, xb) in rings:
        a0, a1 = ra, ra[nxt]
        b0, b1 = rb, rb[nxt]
        quad = np.stack([np.column_stack([np.full(k, xa), a0]), np.column_stack([np.full(k, xa), a1]),
                         np.column_stack([np.full(k, xb), b1]), np.column_stack([np.full(k, xb), b0])], 1)
        keep = np.linalg.norm(a1 - a0, axis=1) > 1e-6
        quad = quad[keep]
        idx = np.nonzero(keep)[0]
        m = len(quad)
        pos.append(quad.reshape(-1, 3))
        q = base + 4 * np.arange(m)
        # Front-to-back along the outline: (a0, a1, b1) faces outward for a CCW outline.
        faces.append(np.concatenate([np.stack([q, q + 2, q + 1], 1), np.stack([q, q + 3, q + 2], 1)]))
        s0, s1 = perim[idx], perim[idx + 1]
        dx = np.full(m, -(xa - xb))
        uvs.append(np.stack([np.stack([s0, 0.0 * s0], 1), np.stack([s1, 0.0 * s1], 1),
                             np.stack([s1, dx], 1), np.stack([s0, dx], 1)], 1).reshape(-1, 2))
        base += 4 * m
    if back:
        pos.append(np.column_stack([np.full(k, x2), p]))
        faces.append(pm.triangulate_polygon(p)[:, ::-1] + base)
        uvs.append(np.column_stack([p[:, 0] - ou, -(p[:, 1] - ov)]))
        base += k
    positions = np.concatenate(pos)
    face_arr = np.concatenate([f for f in faces if len(f)])
    return positions, face_arr, np.concatenate(uvs)


def prisms_to_mesh(items, slot):
    """items: [(positions, faces, uvs, b_value, proud_shift)] -> one Mesh in the wall frame
    (x, u, v); flat normals; colour B per unit."""
    if not items:
        return Mesh.empty(slot)
    pos, faces, uvs, cols = [], [], [], []
    base = 0
    for p, f, uv, b in items:
        pos.append(p)
        faces.append(f + base)
        uvs.append(uv)
        cols.append(np.full(len(p), b))
        base += len(p)
    positions = np.concatenate(pos)
    face_arr = np.concatenate(faces)
    mesh = Mesh(positions, face_arr, uvs=np.concatenate(uvs), slot=slot)
    mesh.colors[:, 2] = np.concatenate(cols)
    mesh.remove_degenerate(1e-6)
    return _flat_normals(mesh)


def _flat_normals(mesh):
    """Face normals copied to vertices; vertices shared by faces of different normals are split."""
    fn, _ = mesh.face_normals()
    corner_vertex = mesh.faces.reshape(-1)
    corner_n = np.repeat(fn, 3, axis=0)
    key = np.concatenate([corner_vertex[:, None], np.round(corner_n * 1e3).astype(np.int64)], axis=1)
    _, first, inverse = np.unique(key, axis=0, return_index=True, return_inverse=True)
    src = corner_vertex[first]
    out = Mesh(mesh.positions[src], inverse.reshape(-1, 3), corner_n[first], mesh.uvs[src], mesh.colors[src],
               mesh.face_slots, mesh.slot_names)
    return out


def hash01(*keys):
    """A deterministic value in [0, 1) from integer keys (per-unit random choices)."""
    return float(np.random.default_rng([abs(int(k)) % (2 ** 31) for k in keys]).random())


# =================================================================================== courses

def fit_courses(zones, nominal, jitter=0.0, seed=0, start_index=0):
    """Course rows filling each zone (v0, v1) with near-nominal heights summing exactly to the
    zone. Returns [(v0, v1, course_index)]; indices continue across zones."""
    rows = []
    index = start_index
    for z0, z1 in zones:
        h = z1 - z0
        if h <= 1.0:
            continue
        n = max(1, int(round(h / nominal)))
        if jitter > 0:
            w = np.array([1.0 + jitter * (2.0 * hash01(seed, 31, index + i) - 1.0) for i in range(n)])
        else:
            w = np.ones(n)
        edges = z0 + h * np.concatenate([[0.0], np.cumsum(w)]) / w.sum()
        for i in range(n):
            rows.append((float(edges[i]), float(edges[i + 1]), index))
            index += 1
    return rows


def course_pattern(bond, course, period, length, seed):
    """Unit boundaries in [0, period] for one course (period-periodic), plus the course's phase.
    bond: "ashlar" (random lengths in `length` = [min, max]), "running", "english", "flemish"
    (brick bonds; length = the stretcher module), "stack"."""
    if bond in ("ashlar", "rubble"):
        lo, hi = length
        rng = np.random.default_rng([seed, 101, course])
        cuts = [0.0]
        while period - cuts[-1] > hi:
            cuts.append(cuts[-1] + rng.uniform(lo, hi))
        if period - cuts[-1] < lo and len(cuts) > 1:
            cuts.pop()
        cuts.append(period)
        # Spread the remainder so no unit falls far outside [lo, hi].
        cuts = np.asarray(cuts)
        phase = rng.uniform(0.0, period)
        return cuts, phase
    module = float(length if np.isscalar(length) else length[0])
    n = max(1, int(round(period / module)))
    module = period / n
    if bond == "stack":
        return np.linspace(0.0, period, n + 1), 0.0
    if bond == "running":
        return np.linspace(0.0, period, n + 1), (module * 0.5 if course % 2 else 0.0)
    if bond == "english":
        if course % 2:
            return np.linspace(0.0, period, 2 * n + 1), module * 0.25
        return np.linspace(0.0, period, n + 1), 0.0
    if bond == "flemish":
        # Stretcher + header = 1.5 modules: refit the period to whole pairs.
        pairs = max(1, int(round(period / (1.5 * module))))
        pair = period / pairs
        s = pair * 2.0 / 3.0
        cuts = [0.0]
        for _ in range(pairs):
            cuts += [cuts[-1] + s, cuts[-1] + pair]
        return np.asarray(cuts), (pair * 0.75 if course % 2 else 0.0) + pair * 0.25
    raise ValueError(f"unknown bond '{bond}'")


def lay_units(rows, u_min, u_max, bond, period, length, seed, joint, edge_tags=("domain", "domain")):
    """Unit rectangles for course rows across [u_min, u_max]. A unit crossing the bay ends is cut
    there with the given tags (square, no joint); every other edge sits half a joint inside.
    Returns [(u0, u1, v0, v1, left_tag, right_tag, bottom_tag, top_tag, key)] with key =
    (course, unit index in the period) for per-unit random choices."""
    out = []
    j = joint / 2.0
    for v0, v1, course in rows:
        cuts, phase = course_pattern(bond, course, period, length, seed)
        m0 = int(math.floor((u_min - phase - u_min) / period)) - 1
        m1 = int(math.ceil((u_max - u_min) / period)) + 1
        for m in range(m0, m1 + 1):
            for k in range(len(cuts) - 1):
                a = u_min + phase + m * period + cuts[k]
                b = u_min + phase + m * period + cuts[k + 1]
                if b <= u_min + 1e-6 or a >= u_max - 1e-6:
                    continue
                left = "joint"
                right = "joint"
                # A unit crossing a bay end is cut there, square; a joint that falls on the end
                # stays a joint (half of it in each bay).
                if a < u_min - 1e-3:
                    a, left = u_min, edge_tags[0]
                else:
                    a += j
                if b > u_max + 1e-3:
                    b, right = u_max, edge_tags[1]
                else:
                    b -= j
                # A unit cut by a bay end keeps any width: its other part is in the next bay.
                if b - a < (0.05 if "joint" not in (left, right) or left != right else 1.0):
                    continue
                out.append((a, b, v0 + j, v1 - j, left, right, "joint", "joint", (course, k)))
    return out


# ================================================================================ wall frame

def wall_to_world(mesh, path=None, origin=(0.0, 0.0, 0.0), yaw_deg=0.0):
    """Map a mesh built in the wall frame (x, u, v) to the piece frame.

    path None: a straight wall, (x, u, v) -> (x, u, v) rotated by yaw about Z then moved to origin.
    path: a callable u -> (points (N, 2), unit normals (N, 2)) in the piece's XY plane; the wall
    follows it (a curved bow, a tower face), x along the normal, v up. Normals are recomputed."""
    m = mesh.copy()
    if path is None:
        if yaw_deg:
            m.rotate("z", yaw_deg)
        m.translate(origin)
        return m
    x, u, v = m.positions[:, 0], m.positions[:, 1], m.positions[:, 2]
    pts, nrm = path(u)
    m.positions = np.column_stack([pts[:, 0] + x * nrm[:, 0], pts[:, 1] + x * nrm[:, 1], v]) + np.asarray(origin)
    # Rotate normals: the wall frame's +x is the path normal, +u the tangent (the normal turned
    # +90 degrees about Z, the direction the path runs as u grows for a path with +u to the right
    # of someone facing the wall).
    n = m.normals
    tangent = np.stack([-nrm[:, 1], nrm[:, 0]], 1)
    m.normals = np.column_stack([n[:, 0] * nrm[:, 0] + n[:, 1] * tangent[:, 0], n[:, 0] * nrm[:, 1] + n[:, 1] * tangent[:, 1], n[:, 2]])
    m.normals /= np.maximum(np.linalg.norm(m.normals, axis=1, keepdims=True), 1e-12)
    return m


def arc_path(radius, centre=(0.0, 0.0), start_deg=0.0, outward=True):
    """A circular wall path: u is arc length from start_deg (counter-clockwise seen from +Z),
    normals point away from the centre (outward=True, a convex face) or towards it."""
    c = np.asarray(centre, np.float64)

    def path(u):
        a = math.radians(start_deg) + np.asarray(u, np.float64) / radius
        d = np.stack([np.cos(a), np.sin(a)], 1)
        n = d if outward else -d
        return c + radius * d, n
    return path
