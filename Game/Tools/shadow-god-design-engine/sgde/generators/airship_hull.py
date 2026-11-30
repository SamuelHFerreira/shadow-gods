"""Airship hulls: a loft of station sections with planking, sheathing, wales, castles, galleries,
decks, rails and the fittings that give a hull its scale (airships review sections 7.2-7.3).

Frame (shared with AddAirship in the game): centimetres, bow along +X, starboard +Y, up +Z;
the origin is the deck's edge amidships, so the main deck is at z = 0 at x = 0 and follows the
sheer elsewhere. t in [0, 1] runs from the stern (x = -L/2) to the stem (x = +L/2); s in [0, 1]
is the girth fraction round a half-section from the keel (s = 0) to the top of the shell.

The hull is built for the starboard side and mirrored. Planks are panels lying on the shell:
each strake is a band of girth, each plank a run of stations, with chamfered edges dropping into
a caulking groove, its own UV island (U along the plank, V across it, cm) and a random colour B.
"""
import math

import numpy as np

from .. import parametric as pm
from ..mesh import Mesh, merge, smoothstep
from . import airship_parts as ap

FAMILIES = {
    #             deadrise  bilge  tumblehome  max-breadth drop  hollow garboard
    "dory": dict(beta=0.0, bilge=0.05, th=-0.12, mb=0.0, hollow=False),
    "cutter": dict(beta=32.0, bilge=0.3, th=-0.06, mb=0.15, hollow=False),
    "round": dict(beta=8.0, bilge=0.6, th=0.06, mb=0.3, hollow=False),
    "wineglass": dict(beta=20.0, bilge=0.45, th=0.13, mb=0.36, hollow=True),
}


def _bezier(p0, p1, p2, p3, n):
    t = np.linspace(0.0, 1.0, n)[:, None]
    return (1 - t) ** 3 * p0 + 3 * (1 - t) ** 2 * t * p1 + 3 * (1 - t) * t ** 2 * p2 + t ** 3 * p3


def _smax(a, b, k):
    h = np.clip(0.5 + 0.5 * (a - b) / k, 0.0, 1.0)
    return b + (a - b) * h + k * h * (1.0 - h)


class HullModel:
    """The hull's lines: longitudinal curves, half-sections and the shell surface."""

    def __init__(self, hp):
        self.p = hp
        self.L = float(hp["length"])
        self.B = float(hp["beam"])
        rail = hp["rail"]
        self.rail_h = float(rail["height"])
        self.bulwark = float(min(rail.get("bulwark", rail["height"]), rail["height"]))
        self.depth = float(hp["depth"])
        self.Dk = self.depth - self.rail_h          # keel below the deck at midships
        fam = dict(FAMILIES[hp.get("section_family", "round")])
        for key, name in (("beta", "deadrise_deg"), ("bilge", "bilge_r"), ("th", "tumblehome")):
            if hp.get(name) is not None:
                fam[key] = float(hp[name])
        self.fam = fam
        self.family = hp.get("section_family", "round")
        curves = hp.get("curves") or {}
        self.hb = ap.curve(curves.get("half_breadth", [[0, 0.72], [0.15, 0.92], [0.4, 1.0], [0.65, 0.96], [0.85, 0.68], [1.0, 0.0]]))
        self.dk = ap.curve(curves.get("depth", [[0, 0.92], [0.4, 1.0], [0.85, 0.95], [1.0, 0.85]]))
        sa, sf = float(hp["sheer_aft"]) * self.L, float(hp["sheer_fore"]) * self.L
        self.sheer = ap.curve([[0, sa], [0.25, 0.28 * sa], [0.55, 0.0], [0.8, 0.3 * sf], [1.0, sf]])
        self.sheer_mid = float(self.sheer(0.5))
        stem = hp.get("stem") or {}
        self.stem_rake = math.radians(float(stem.get("rake_deg", 20.0)))
        stern = hp.get("stern") or {}
        self.transom_rake = math.radians(float(stern.get("transom_rake_deg", 10.0)))
        self.overhang = float(stern.get("counter_overhang", 0.04)) * self.L
        self.counter_rise = float(stern.get("counter_rise", 0.45))
        self.bow_flare = float(hp.get("bow_flare", self.fam["th"]))
        castles = hp.get("castles") or {}
        self.fore_steps = [tuple(map(float, s)) for s in self._steps(castles.get("forecastle"))]
        self.aft_steps = [tuple(map(float, s)) for s in self._steps(castles.get("stern_castle"))]

    @staticmethod
    def _steps(value):
        if not value:
            return []
        if isinstance(value[0], (int, float)):
            value = [value]
        return [s for s in value if s[0] > 0 and s[1] > 0]

    # --- longitudinal curves ---------------------------------------------------------------

    def x(self, t):
        return -self.L / 2.0 + np.asarray(t, np.float64) * self.L

    def deck(self, t):
        """Main deck height (its edge) at station t."""
        return self.sheer(t) - self.sheer_mid

    def castle(self, t):
        """Castle deck height above the main deck at t (0 outside castles); steps are crisp."""
        t = np.asarray(t, np.float64)
        rise = np.zeros_like(t)
        edge = 0.004
        for length, height in self.aft_steps:
            rise = np.maximum(rise, height * (1.0 - smoothstep(length - edge, length + edge, t)))
        for length, height in self.fore_steps:
            rise = np.maximum(rise, height * smoothstep(1.0 - length - edge, 1.0 - length + edge, t))
        return rise

    def deck_level(self, t):
        return self.deck(t) + self.castle(t)

    def top(self, t):
        """Top of the shell (under the cap rail)."""
        return self.deck_level(t) + self.bulwark

    def main_top(self, t):
        return self.deck(t) + self.bulwark

    def keel(self, t):
        """Bottom of the hull: the keel line rising into the raked stem and the stern's counter."""
        t = np.asarray(t, np.float64)
        x = self.x(t)
        base = -self.Dk * self.dk(t)
        stem_top = float(self.deck(1.0))
        stem_line = stem_top - (self.L / 2.0 - x) / max(math.tan(self.stem_rake), 0.05)
        z = _smax(base, stem_line, 0.22 * self.Dk)
        x_sp = -self.L / 2.0 + self.overhang
        rise = self.counter_rise * self.Dk * np.clip((x_sp - x) / max(self.overhang, 1.0), 0.0, 1.0) ** 0.8
        z = _smax(z, base + rise, 0.1 * self.Dk) if self.overhang > 0 else z
        return np.minimum(z, self.deck(t) - 2.0)

    def half_breadth(self, t):
        return 0.5 * self.B * np.maximum(self.hb(t), 0.0)

    def tumblehome(self, t):
        return self.fam["th"] + (self.bow_flare - self.fam["th"]) * smoothstep(0.55, 0.95, np.asarray(t, np.float64))

    def stations(self, count, extra=()):
        u = np.linspace(0.0, 1.0, count)
        t = 0.55 * u + 0.45 * (0.5 - 0.5 * np.cos(np.pi * u))
        bounds = []
        for length, _ in self.aft_steps:
            bounds += [length - 0.004, length + 0.004]
        for length, _ in self.fore_steps:
            bounds += [1.0 - length - 0.004, 1.0 - length + 0.004]
        t = np.unique(np.round(np.concatenate([t, bounds, list(extra)]), 6))
        return t[(t >= 0.0) & (t <= 1.0)]

    # --- sections ----------------------------------------------------------------------------

    def section(self, t, n=160, top=None):
        """Half-section at station t: (n, 2) (y, z) from the keel to the top of the shell,
        evenly spaced by girth."""
        t = float(t)
        b = float(self.half_breadth(t))
        zk = float(self.keel(t))
        zt = float(self.top(t) if top is None else top)
        dk = float(self.deck(t))
        fam = self.fam
        if b < 0.5 or zt - zk < 1.0:
            return np.stack([np.zeros(n), np.linspace(zk, max(zt, zk + 1.0), n)], 1)
        th = float(self.tumblehome(t))
        beta = math.radians(fam["beta"])
        if self.family == "dory":
            yb = 0.55 * b
            r = max(fam["bilge"] * b, 2.0)
            side = np.array([b, zt]) - np.array([yb, zk])
            side_dir = side / np.linalg.norm(side)
            p0 = np.array([0.0, zk])
            c = np.array([yb, zk])
            a = c - np.array([r, 0.0])
            e = c + side_dir * r
            parts = [np.stack([np.linspace(0, a[0], 8), np.full(8, zk)], 1), _bezier(a, c, c, e, 8),
                     np.stack([np.linspace(e[0], b, 12), np.linspace(e[1], zt, 12)], 1)]
            pts = np.vstack([p0[None], *parts])
        else:
            zw = dk - fam["mb"] * (dk - zk)
            zw = min(max(zw, zk + 0.1 * (zt - zk)), zt - 0.05 * (zt - zk))
            p0 = np.array([0.0, zk])
            p3 = np.array([b, zw])
            k = float(np.clip(fam["bilge"], 0.02, 0.95))
            parts = []
            start = p0
            if fam["hollow"]:
                ym = 0.32 * b
                zm = zk + ym * math.tan(beta) + 0.12 * (zw - zk)
                m = np.array([ym, min(zm, zk + 0.45 * (zw - zk))])
                a = 0.4 * ym
                steep = math.radians(62.0)
                parts.append(_bezier(p0, p0 + a * np.array([math.cos(steep), math.sin(steep)]),
                                     m - a * np.array([math.cos(beta), math.sin(beta)]), m, 14))
                start = m
            corner = np.array([b, start[1] + (b - start[0]) * math.tan(beta)])
            corner[1] = min(corner[1], zw - 0.06 * (zw - zk))
            parts.append(_bezier(start, start + (corner - start) * (1 - k), p3 + (corner - p3) * (1 - k), p3, 28))
            h = zt - zw
            p6 = np.array([b * (1.0 - th), zt])
            p4 = p3 + np.array([0.0, 0.4 * h])
            p5 = p6 + np.array([0.6 * th * b, -0.35 * h])
            parts.append(_bezier(p3, p4, p5, p6, 20))
            pts = np.vstack(parts)
        pts[:, 0] = np.maximum(pts[:, 0], 0.0)
        keep = np.r_[True, np.linalg.norm(np.diff(pts, axis=0), axis=1) > 1e-6]
        return pm.resample_polyline(pts[keep], n, closed=False)

    def shear_x(self, t, z):
        """Transom rake: the top of the stern stays at x = -L/2, lower parts move forward."""
        w = 1.0 - smoothstep(0.0, 0.035, t)
        return (self.top(0.0) - z) * math.tan(self.transom_rake) * w

    def surface(self, ts, n=160, top=None):
        """Starboard shell points (T, n, 3) for stations ts; s evenly spaced by girth."""
        ts = np.asarray(ts, np.float64)
        out = np.zeros((len(ts), n, 3))
        for i, t in enumerate(ts):
            sec = self.section(t, n, None if top is None else top[i])
            out[i, :, 0] = self.x(t) + self.shear_x(t, sec[:, 1])
            out[i, :, 1] = sec[:, 0]
            out[i, :, 2] = sec[:, 1]
        return out

    def girth_at_z(self, sec, z):
        """Girth fraction s where a section (n, 2) reaches height z (z is monotone along it)."""
        zz = np.maximum.accumulate(sec[:, 1] + np.arange(len(sec)) * 1e-9)
        s = np.linspace(0.0, 1.0, len(sec))
        return float(np.interp(z, zz, s))

    def y_at_z(self, t, z, inset=0.0):
        sec = self.section(t)
        zz = np.maximum.accumulate(sec[:, 1] + np.arange(len(sec)) * 1e-9)
        return max(float(np.interp(z, zz, sec[:, 0])) - inset, 0.0)


# =============================================================================== the builder

class HullBuild:
    """Builds every hull part. `slot(role)` maps livery roles to material families."""

    def __init__(self, hp, deck_p, slot, rng, detail=1.0):
        self.hp = hp
        self.deck_p = deck_p
        self.m = HullModel(hp)
        self.slot = slot
        self.rng = rng
        self.detail = detail
        m = self.m
        n_st = int(np.clip(m.L / 16.0 * detail, 70, 220))
        self.ts = m.stations(n_st)
        self.n_s = 160
        self.grid = m.surface(self.ts, self.n_s)                 # (T, S, 3)
        self.normals = self._grid_normals(self.grid)
        self.s = np.linspace(0.0, 1.0, self.n_s)
        # Girth fractions of the main top (deck + bulwark), the deck and the sheathing line.
        self.s_main = np.zeros(len(self.ts))
        self.s_deck = np.zeros(len(self.ts))
        self.s_sheath = np.zeros(len(self.ts))
        sheath = hp.get("sheathing") or {}
        self.z_sheath = float(m.deck(0.5) - float(sheath.get("below", 0.55)) * m.Dk) if sheath.get("type", "copper") != "none" else -1e9
        for i, t in enumerate(self.ts):
            sec = self.grid[i, :, 1:]
            self.s_main[i] = m.girth_at_z(sec, float(m.main_top(t)))
            self.s_deck[i] = m.girth_at_z(sec, float(m.deck_level(t)))
            self.s_sheath[i] = m.girth_at_z(sec, self.z_sheath) if sec[0, 1] < self.z_sheath else 0.0
        self.anchors = {}
        self.parts = []       # (mesh) starboard-only parts are mirrored at the end
        self.center_parts = []
        self.completion = 1.0     # < 1: a hull on the slipway, planked from the keel up to here

    # --- helpers ---------------------------------------------------------------------------

    @staticmethod
    def _grid_normals(g):
        ds = np.gradient(g, axis=1)
        dt = np.gradient(g, axis=0)
        n = np.cross(ds, dt)
        bad = np.linalg.norm(n, axis=-1) < 1e-9
        n[bad] = [0.0, 1.0, 0.0]
        return ap.unit(n)

    def at(self, i_or_rows, s_vals):
        """Positions and normals at station rows and girth fractions s_vals ((R, K) or (K,))."""
        rows = np.atleast_1d(i_or_rows)
        s_vals = np.asarray(s_vals, np.float64)
        if s_vals.ndim == 1:
            s_vals = np.broadcast_to(s_vals, (len(rows), len(s_vals)))
        pos = np.zeros(s_vals.shape + (3,))
        nrm = np.zeros(s_vals.shape + (3,))
        for j, r in enumerate(rows):
            for k in range(3):
                pos[j, :, k] = np.interp(s_vals[j], self.s, self.grid[r, :, k])
                nrm[j, :, k] = np.interp(s_vals[j], self.s, self.normals[r, :, k])
        return pos, ap.unit(nrm)

    def station_index(self, t):
        return int(np.argmin(np.abs(self.ts - t)))

    def point(self, t, s, offset=0.0):
        """A point on the starboard shell (cm), offset along the normal."""
        i = self.station_index(t)
        p, n = self.at([i], [s])
        return p[0, 0] + n[0, 0] * offset, n[0, 0]

    def point_z(self, t, z, offset=0.0):
        i = self.station_index(t)
        s = self.m.girth_at_z(self.grid[i, :, 1:], z)
        return self.point(self.ts[i], s, offset)

    # --- shell ---------------------------------------------------------------------------

    def build_shell(self):
        m = self.m
        S = self.slot
        # Base shell under the planks (seen only in the seams): planked region, then the castle
        # walls above the main top in the upperworks colour.
        rows = len(self.ts)
        k1 = 40
        frac = np.linspace(0.0, 1.0, k1)
        s_lo = np.zeros((rows, k1))
        s_main = s_lo + self.s_main[:, None] * frac[None, :]
        pos, nrm = self.at(np.arange(rows), s_main)
        base = ap.grid(pos - nrm * 1.2, S("hull_topsides"))
        self.parts.append(base)
        castle = m.castle(self.ts) > 1.0
        if castle.any():
            k2 = 16
            s_c = self.s_main[:, None] + (1.0 - self.s_main[:, None]) * np.linspace(0.0, 1.0, k2)[None, :]
            pos_c, _ = self.at(np.arange(rows), s_c)
            # Only the castle runs (rows where the top is above the main top), with one row of margin.
            mask = np.convolve(castle.astype(int), [1, 1, 1], mode="same") > 0
            for run in _runs(mask):
                if len(run) < 2:
                    continue
                self.parts.append(ap.grid(pos_c[run], S("upperworks")))
        self._planks()
        self._sheathing()
        self._wales()
        self._inner_bulwark()
        self._cap_rail()
        self._transom()
        self._keel_and_stem()

    def _planks(self):
        hp = self.hp
        S = self.slot
        pl = hp.get("planking") or {}
        width = float(pl.get("strake_width", 22.0))
        seam = float(pl.get("seam", 0.8))
        chamfer = 0.7
        lengths = pl.get("plank_length", [400, 700])
        i_mid = self.station_index(0.5)
        girth_mid = float(np.linalg.norm(np.diff(self.grid[i_mid], axis=0), axis=1).sum()) * self.s_main[i_mid]
        n_strakes = max(4, int(round(girth_mid / width)))
        paint = hp.get("paint") or []
        rows = len(self.ts)
        girth = np.linalg.norm(np.diff(self.grid, axis=1), axis=2).sum(axis=1)   # cm per s
        x_rows = self.grid[:, -1, 0]
        meshes = {}
        for j in range(n_strakes):
            sig0, sig1 = j / n_strakes, (j + 1) / n_strakes
            role = "hull_topsides"
            mid = 0.5 * (sig0 + sig1)
            for band in paint:
                if band["from"] <= mid < band["to"]:
                    role = band["role"]
            if sig0 >= self.completion:
                break
            lo = np.maximum(sig0 * self.s_main, self.s_sheath)
            hi = sig1 * self.s_main
            exists = (hi - lo) * girth > 3.0
            ragged = sig1 > self.completion - 0.12
            # Planks: runs of stations, cut at butts every plank_length (staggered per strake).
            offset = self.rng.uniform(0.0, lengths[1]) if j % 2 else self.rng.uniform(0.0, lengths[0] * 0.5)
            butts = [x_rows[0] - offset]
            while butts[-1] < x_rows[-1]:
                butts.append(butts[-1] + self.rng.uniform(*lengths))
            for run in _runs(exists):
                if len(run) < 2:
                    continue
                cuts = np.searchsorted(butts, x_rows[run])
                for value in np.unique(cuts):
                    seg = run[cuts == value]
                    if len(seg) < 2:
                        continue
                    # Share the butt station with the next plank (a small gap is the end seam).
                    if seg[-1] + 1 < rows and exists[seg[-1] + 1] and seg[-1] + 1 in run:
                        seg = np.r_[seg, seg[-1] + 1]
                    g = girth[seg]
                    c = chamfer / np.maximum(g, 1.0)
                    sd = seam * 0.5 / np.maximum(g, 1.0)
                    a, b = lo[seg] + sd, hi[seg] - sd
                    ok = b - a > 2 * c + 1e-4
                    if ok.sum() < 2:
                        continue
                    seg, a, b, c = seg[ok], a[ok], b[ok], c[ok]
                    if ragged and self.rng.random() < 0.55:
                        continue     # the unfinished top edge: planks still missing
                    sv = np.stack([a, a + c, a + (b - a) * 0.35, a + (b - a) * 0.65, b - c, b], 1)
                    lift = np.array([-0.9, 0.0, 0.15, 0.15, 0.0, -0.9])
                    pos, nrm = self.at(seg, sv)
                    pos = pos + nrm * lift[None, :, None]
                    # Butt-end gap: pull the plank ends in by 0.4 cm.
                    along = pos[-1, :, :] - pos[-2, :, :]
                    pos[-1] -= ap.unit(along) * 0.4
                    pos[0] += ap.unit(pos[1] - pos[0]) * 0.4
                    u = ap.arc_length(pos[:, 2], axis=0)
                    v = ap.arc_length(pos[len(seg) // 2], axis=0)
                    uv0 = self.rng.uniform(0, 400), self.rng.uniform(0, 400)
                    uv = np.stack([np.broadcast_to(u[:, None], sv.shape) + uv0[0], -np.broadcast_to(v[None, :], sv.shape) + uv0[1]], -1)
                    mesh = ap.grid(pos, S(role), uvs=uv)
                    mesh.colors[:, 2] = self.rng.random()
                    meshes.setdefault(role, []).append(mesh)
        for role, items in meshes.items():
            self.parts.append(merge(items))
        self.n_strakes = n_strakes

    def _sheathing(self):
        sh = self.hp.get("sheathing") or {}
        if sh.get("type", "copper") == "none" or self.s_sheath.max() <= 0:
            return
        S = self.slot
        plate_l, plate_h = (float(v) for v in sh.get("plate", [120, 40]))
        rows = len(self.ts)
        girth = np.linalg.norm(np.diff(self.grid, axis=1), axis=2).sum(axis=1)
        i_mid = self.station_index(0.5)
        n_rows = max(2, int(round(self.s_sheath[i_mid] * girth[i_mid] / plate_h)))
        x_rows = self.grid[:, 0, 0]
        exists = self.s_sheath * girth > 10.0
        items = []
        for r in range(n_rows):
            f0, f1 = r / n_rows, (r + 1) / n_rows
            shift = self.rng.uniform(0, plate_l)
            edges = np.arange(x_rows[0] - shift, x_rows[-1] + plate_l, plate_l)
            for run in _runs(exists):
                cuts = np.searchsorted(edges, x_rows[run])
                for value in np.unique(cuts):
                    seg = run[cuts == value]
                    if seg[-1] + 1 < rows and exists[seg[-1] + 1]:
                        seg = np.r_[seg, seg[-1] + 1]
                    if len(seg) < 2:
                        continue
                    a = self.s_sheath[seg] * f0
                    b = self.s_sheath[seg] * f1 + 1.5 / np.maximum(girth[seg], 1.0)   # rows overlap downward
                    b = np.minimum(b, self.s_sheath[seg])
                    if (b - a).max() * girth[seg].max() < 4:
                        continue
                    sv = np.stack([a, a + (b - a) * 0.05, b - (b - a) * 0.05, b], 1)
                    lift = np.array([0.0, 0.45, 0.45, 0.0]) + 0.25 * (r % 2)
                    pos, nrm = self.at(seg, sv)
                    pos = pos + nrm * lift[None, :, None]
                    # The aft plate overlaps the forward one: lift the aft end of each plate a little.
                    pos[0] += nrm[0] * 0.5
                    mesh = ap.grid(pos, S("belly"))
                    mesh.colors[:, 2] = self.rng.random()
                    items.append(mesh)
        if items:
            self.parts.append(merge(items))

    def _wales(self):
        wl = self.hp.get("wales") or {}
        count = int(wl.get("count", 0))
        if not count:
            return
        S = self.slot
        size = float(wl.get("size", 15.0))
        zs = wl.get("z", [0.6, 0.8])[:count]
        prof = ap.half_round_profile(size, size * 0.55, 6)
        paths, ups = [], []
        for frac in zs:
            s_vals = np.maximum(self.s_main * float(frac), self.s_sheath + 0.01)
            exists = self.m.half_breadth(self.ts) > size
            idx = np.nonzero(exists)[0]
            pos, nrm = self.at(idx, s_vals[idx][:, None])
            paths.append(pos[:, 0] + nrm[:, 0] * 0.5)
            ups.append(nrm[:, 0])
        n = min(len(p) for p in paths)
        paths = np.stack([ap.resample(p, n) for p in paths])
        ups = np.stack([ap.resample(u, n) for u in ups])
        mesh = ap.sweep(paths, prof, up=ups, slot=S("hull_wales"), caps=True)
        self.parts.append(mesh)

    def _inner_bulwark(self):
        """Inner face of the bulwark from the deck up to the top, a wall thickness inside."""
        m = self.m
        S = self.slot
        w = float(self.hp["rail"].get("wall", 9.0))
        rows = len(self.ts)
        k = 8
        s_vals = self.s_deck[:, None] - 0.004 + (1.0 - self.s_deck[:, None] + 0.004) * np.linspace(0.0, 1.0, k)[None, :]
        pos, nrm = self.at(np.arange(rows), s_vals)
        inner = pos - nrm * w
        inner[:, :, 1] = np.maximum(inner[:, :, 1], 0.0)
        exists = m.half_breadth(self.ts) > w * 1.5
        for run in _runs(exists):
            if len(run) < 2:
                continue
            self.parts.append(ap.grid(inner[run], S("hull_topsides"), flip=True))
        self.inner_top = inner[:, -1]

    def _cap_rail(self):
        S = self.slot
        w = float(self.hp["rail"].get("wall", 9.0))
        pos, nrm = self.at(np.arange(len(self.ts)), np.ones((len(self.ts), 1)))
        top = pos[:, 0]
        nr = nrm[:, 0]
        exists = self.m.half_breadth(self.ts) > 2.0
        idx = np.nonzero(exists)[0]
        # Rail centre: half a wall inboard of the shell top, a little above it.
        centre = top[idx] - nr[idx] * (w * 0.5 - 1.5)
        centre[:, 2] += 2.5
        centre[:, 1] = np.maximum(centre[:, 1], 0.0)
        prof = ap.rect_profile(w + 6.0, 7.0, 1.6)
        self.parts.append(ap.sweep(centre[None], prof, slot=S("rail"), flat=True))
        self.rail_line = centre + [0.0, 0.0, 3.5]
        self.rail_idx = idx
        # A moulding at the main top where castles rise above it (the old sheer line).
        castle = self.m.castle(self.ts[idx]) > 1.0
        if castle.any():
            p2, n2 = self.at(idx, self.s_main[idx][:, None])
            for run in _runs(castle):
                if len(run) < 3:
                    continue
                path = p2[run, 0] + n2[run, 0] * 0.5
                self.parts.append(ap.sweep(path[None], ap.half_round_profile(14.0, 8.0, 5), up=n2[run, 0][None],
                                           slot=S("gilt") if self.hp.get("gilt_castles") else S("rail")))

    def _transom(self):
        """Flat raked transom over the stern section (hb(0) > 0), facing aft."""
        S = self.slot
        sec = self.grid[0]
        if sec[:, 1].max() < 1.0:
            return
        pts = np.vstack([sec, (sec * [1, -1, 1])[::-1]])
        keep = np.r_[True, np.linalg.norm(np.diff(pts, axis=0), axis=1) > 0.5]
        pts = pts[keep]
        normal = ap.unit([-1.0, 0.0, math.tan(self.m.transom_rake)])
        cap = ap.polygon_cap(pts, normal, S("hull_topsides"))
        self.center_parts.append(cap)
        # Inner face above the aft deck (seen from the deck).
        z0 = float(self.m.deck_level(0.0))
        inner = pts[pts[:, 2] >= z0 - 1.0].copy()
        if len(inner) >= 3:
            inner[:, 0] += 9.0
            self.center_parts.append(ap.polygon_cap(inner, -normal, S("hull_topsides")))
        self.anchors["transom"] = pts

    def _keel_and_stem(self):
        S = self.slot
        m = self.m
        ts = np.linspace(0.0, 1.0, 120)
        x = m.x(ts)
        zk = m.keel(ts)
        x_sp = -m.L / 2.0 + m.overhang
        sel = x >= x_sp - 5.0
        keel = np.stack([x[sel], np.zeros(sel.sum()), zk[sel] - 7.0], 1)
        # Up the stem to the deck line.
        keel_w = max(12.0, m.B * 0.03)
        prof = ap.rect_profile(keel_w, 22.0, 2.0)
        self.center_parts.append(ap.sweep(keel[None], prof, slot=S("hull_topsides"), flat=True))
        stem_top = np.array([m.L / 2.0, 0.0, float(m.top(1.0))])
        self.anchors["stem_head"] = stem_top
        self.anchors["forefoot"] = keel[-1]
        # Cutwater: a tapered blade on the stem's leading edge.
        stem = self.hp.get("stem") or {}
        if stem.get("cutwater", True):
            tt = np.linspace(0.86, 1.0, 30)
            pts = np.stack([m.x(tt) + 6.0, np.zeros(len(tt)), m.keel(tt)], 1)
            pts[-1, 2] = float(m.top(1.0))
            prof = np.array([[3.0, -12.0], [8.0, 0.0], [3.0, 12.0], [-3.0, 12.0], [-8.0, 0.0], [-3.0, -12.0]])
            self.center_parts.append(ap.sweep(pts[None], prof * [keel_w / 16.0, 1.0], up=np.array([0.0, 1.0, 0.0]),
                                              slot=S("hull_topsides"), flat=True))
        # Sternpost.
        zb = float(m.keel(m.overhang / m.L)) - 7.0
        sp = np.array([[x_sp, 0.0, zb], [x_sp - 4.0, 0.0, float(m.deck(0.03))]])
        self.center_parts.append(ap.sweep(ap.resample(sp, 6)[None], ap.rect_profile(keel_w, 24.0, 2.0),
                                          up=np.array([1.0, 0.0, 0.0]), slot=S("hull_topsides"), flat=True))
        self.anchors["sternpost"] = sp

    # --- decks ---------------------------------------------------------------------------

    def build_decks(self, holes=()):
        """Plank decks: the main deck where no castle covers it, and each castle deck."""
        m = self.m
        S = self.slot
        dp = self.deck_p
        pw = float(dp.get("plank_width", 17.0))
        thick = 5.0
        w = float(self.hp["rail"].get("wall", 9.0))
        ts = self.ts
        levels = [(None, 0.0)]
        for length, h in m.aft_steps:
            levels.append(("aft", h))
        for length, h in m.fore_steps:
            levels.append(("fore", h))
        boards = []
        for kind, height in levels:
            if kind is None:
                rise = m.castle(ts)
                valid = rise < 1.0
                z = m.deck(ts)
            else:
                rise = m.castle(ts)
                valid = np.abs(rise - height) < 1.0
                z = m.deck(ts) + height
            hw = np.array([m.y_at_z(t, zz, w) if v else 0.0 for t, zz, v in zip(ts, z, valid)])
            if hw.max() < pw:
                continue
            n_rows = int(hw.max() * 2.0 / pw) + 1
            ys = (np.arange(n_rows) - (n_rows - 1) / 2.0) * pw
            x_rows = m.x(ts)
            for j, y in enumerate(ys):
                ok = valid & (hw > abs(y) + pw * 0.5)
                for hole in holes:
                    hx0, hx1, hy0, hy1 = hole
                    ok &= ~((x_rows > hx0) & (x_rows < hx1) & (y > hy0) & (y < hy1))
                for run in _runs(ok):
                    if len(run) < 2:
                        continue
                    x0, x1 = x_rows[run[0]], x_rows[run[-1]]
                    shift = self.rng.uniform(0.0, 600.0)
                    cuts = np.arange(x0 - shift, x1 + 600.0, 600.0)
                    seg_ids = np.searchsorted(cuts, x_rows[run])
                    for value in np.unique(seg_ids):
                        seg = run[seg_ids == value]
                        if len(seg) < 2:
                            continue
                        path = np.stack([x_rows[seg], np.full(len(seg), y), z[seg] + 0.5 - thick / 2.0], 1)
                        path[0, 0] += 0.4
                        path[-1, 0] -= 0.4
                        boards.append(path)
        if not boards:
            return
        # Group by sample count for the batched sweep.
        by_len = {}
        for b in boards:
            by_len.setdefault(len(b), []).append(b)
        prof = ap.rect_profile(pw - 0.8, thick, 0.6)
        for count, group in sorted(by_len.items()):
            uv0 = self.rng.uniform(0.0, 500.0, (len(group), 2))
            self.center_parts.append(ap.sweep(np.stack(group), prof, slot=S("deck"), flat=True, uv_offset=uv0,
                                              values=self.rng.random(len(group))))

    def build_castle_fronts(self):
        """Bulkheads where a castle deck meets the deck below: a wall across the ship with a door,
        windows, a rail along its edge and a ladder."""
        m = self.m
        S = self.slot
        w = float(self.hp["rail"].get("wall", 9.0))
        items = []
        fronts = []
        below = 0.0
        for length, height in sorted(m.aft_steps, key=lambda s: -s[0]):
            fronts.append((length, below, height, 1.0))
            below = height
        below = 0.0
        for length, height in sorted(m.fore_steps, key=lambda s: -s[0]):
            fronts.append((1.0 - length, below, height, -1.0))
            below = height
        for t, z_lo_rel, z_hi_rel, facing in fronts:
            z0 = float(m.deck(t)) + z_lo_rel
            z1 = float(m.deck(t)) + z_hi_rel
            x = float(m.x(t)) + facing * 0.0
            zs = np.linspace(z0, z1, 12)
            ys = np.array([m.y_at_z(t, z, w) for z in zs])
            pts = np.vstack([np.stack([np.full(12, x), ys, zs], 1), np.stack([np.full(12, x), -ys, zs], 1)[::-1]])
            wall = ap.polygon_cap(pts, [facing, 0.0, 0.0], S("upperworks"))
            back = ap.polygon_cap(pts - [facing * 12.0, 0, 0], [-facing, 0.0, 0.0], S("upperworks"))
            items += [wall, back]
            # Door (190 x 80) in the middle, windows either side when there is room.
            hgt = z1 - z0
            if hgt > 150:
                door_h = min(190.0, hgt - 15.0)
                items.append(_framed_opening((x + facing * 1.0, 0.0, z0 + door_h / 2.0), (facing, 0.0, 0.0), 80.0, door_h,
                                             S("trim"), S("dark"), self.rng, panel=True))
                span = ys.min()
                for k in (-1, 1):
                    if span > 200:
                        items.append(_framed_opening((x + facing * 1.0, k * min(span * 0.55, 220.0), z0 + hgt * 0.58),
                                                     (facing, 0.0, 0.0), 70.0, min(90.0, hgt * 0.4), S("trim"), S("window"), self.rng))
            # Rail along the castle edge.
            yr = float(m.y_at_z(t, z1, w))
            n = max(3, int(2 * yr / 120.0) + 1)
            line = np.stack([np.full(n, x - facing * 6.0), np.linspace(-yr, yr, n), np.full(n, z1)], 1)
            items.append(_open_rail(line, 100.0, S("rail"), S("trim"), self.rng))
            # Ladder up to the castle deck (on the port side of the centreline).
            if hgt > 80:
                items.append(_ladder((x + facing * 40.0, -min(yr * 0.45, 160.0), z0), facing, hgt, S("rail")))
        if items:
            self.center_parts.append(merge(items))

    def build_rails(self):
        """Open rails (stanchions and a handrail) above the cap rail where the rail is taller than
        the bulwark."""
        extra = self.m.rail_h - self.m.bulwark
        if extra < 20.0:
            return
        S = self.slot
        line = self.rail_line
        along = ap.arc_length(line, axis=0)
        spacing = float(self.hp["rail"].get("stanchion_spacing", 120.0))
        n = max(2, int(along[-1] / spacing) + 1)
        pts = np.stack([np.interp(np.linspace(0, along[-1], n), along, line[:, k]) for k in range(3)], 1)
        self.parts.append(_open_rail(pts, extra, S("rail"), S("trim"), self.rng))

    # --- assembly --------------------------------------------------------------------------

    def finish(self):
        """Starboard parts mirrored to port, plus the centreline parts."""
        star = merge(self.parts) if self.parts else Mesh.empty()
        port = star.copy().mirror("y")
        return merge([star, port] + self.center_parts)


def _runs(mask):
    """Index arrays of the consecutive True runs in a boolean array."""
    mask = np.asarray(mask, bool)
    idx = np.nonzero(mask)[0]
    if not len(idx):
        return []
    splits = np.nonzero(np.diff(idx) > 1)[0] + 1
    return np.split(idx, splits)


# ---------------------------------------------------------------------------- small fittings

def _framed_opening(center, normal, width, height, frame_slot, fill_slot, rng, panel=False, frame_w=8.0, arched=False):
    """A window or door on a wall: a proud frame, the glass or door panel, mullions."""
    c = np.asarray(center, np.float64)
    nrm = ap.unit(normal)
    r = ap.z_to(nrm, roll_hint=(0.0, 0.0, 1.0))      # local Z = normal, local X = up the wall
    up = r[:, 0]
    side = r[:, 1]
    parts = []
    # Fill (glass or door) 1.5 cm proud of the wall.
    fill = ap.boxes([c + nrm * 1.0], [width, height, 2.0], [np.stack([side, up, nrm], 1)], fill_slot)
    parts.append(fill)
    fw = frame_w
    centers = [c + up * (height / 2.0 + fw / 2.0) + nrm * 2.5, c - up * (height / 2.0 + fw / 2.0) + nrm * 2.5,
               c + side * (width / 2.0 + fw / 2.0) + nrm * 2.5, c - side * (width / 2.0 + fw / 2.0) + nrm * 2.5]
    sizes = [[width + 2 * fw, fw, 5.0], [width + 2 * fw + 6, fw * 1.4, 6.0], [fw, height, 5.0], [fw, height, 5.0]]
    rots = [np.stack([side, up, nrm], 1)] * 4
    parts.append(ap.boxes(centers, sizes, rots, frame_slot))
    if not panel:
        # Mullion cross.
        parts.append(ap.boxes([c + nrm * 2.5, c + nrm * 2.5], [[3.0, height, 3.0], [width, 3.0, 3.0]], rots[:2], frame_slot))
    else:
        parts.append(ap.boxes([c + nrm * 2.4 + side * (width * 0.3)], [[4.0, 4.0, 3.0]], rots[:1], frame_slot))
    if arched:
        arc_t = np.linspace(0.0, np.pi, 10)
        arc = c[None] + up[None] * (height / 2.0 + fw * 0.5) + (np.cos(arc_t)[:, None] * side[None] * (width / 2.0 + fw * 0.5)
                                                              + np.sin(arc_t)[:, None] * up[None] * width * 0.45) + nrm * 2.5
        parts.append(ap.sweep(arc[None], ap.rect_profile(fw, 5.0, 0.8), up=nrm, slot=frame_slot, flat=True))
        fan = ap.polygon_cap(np.vstack([arc - nrm * 1.5]), nrm, fill_slot)
        parts.append(fan)
    return merge(parts)


def _open_rail(points, height, rail_slot, post_slot, rng, spacing=None):
    """Stanchions at each point plus a handrail and a mid-rail."""
    pts = np.asarray(points, np.float64)
    post = pm.lathe([[0, 0], [3.2, 0], [3.2, 4], [2.2, 6], [2.0, height - 8], [2.8, height - 5], [2.8, height - 2], [0, height]],
                    8, slot=post_slot, crease_deg=50.0)
    mats = np.stack([ap.matrix(p) for p in pts])
    parts = [ap.instance(post, mats)]
    hand = pts + [0.0, 0.0, height]
    if len(hand) >= 2:
        dense = ap.resample(hand, max(2, len(hand) * 3))
        parts.append(ap.sweep(dense[None], ap.rect_profile(7.0, 5.0, 1.8), slot=rail_slot))
        mid = ap.resample(pts + [0.0, 0.0, height * 0.5], max(2, len(pts) * 3))
        parts.append(ap.tubes(mid[None], 1.4, 6, slot=post_slot))
    return merge(parts)


def _ladder(base, facing, height, slot):
    """A ship's ladder leaning against a bulkhead: two stringers and treads every 25 cm."""
    b = np.asarray(base, np.float64)
    lean = 0.35
    top = b + np.array([-facing * height * lean, 0.0, height])
    rails = []
    for dy in (-28.0, 28.0):
        rails.append(np.stack([b + [0, dy, 0], top + [0, dy, 0]]))
    parts = [ap.sweep(np.stack([ap.resample(r, 4) for r in rails]), ap.rect_profile(5.0, 12.0, 1.0), slot=slot, flat=True)]
    n = int(height / 25.0)
    centers = [b + (top - b) * (k + 0.5) / n for k in range(n)]
    parts.append(ap.boxes(centers, [18.0, 56.0, 3.0], None, slot))
    return merge(parts)
