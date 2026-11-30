"""Airship envelopes: a gored loft with pillows, tapes, frames, a load band, a net, nose and tail
architecture, framed fins and armour (airships review section 7.4), plus the spine truss that
hangs under it.

Local frame: the envelope's axis runs along +X through `center`; theta is the angle round the
axis measured from the top (+Z) towards port (-Y), so a grid with rows along +X and columns
along theta faces outward. Positions: y = -r sin(theta), z = r cos(theta) x flatten.
"""
import math

import numpy as np

from ..mesh import merge, smoothstep
from ..noise import Noise
from . import airship_parts as ap


class EnvelopeModel:
    def __init__(self, ep, center):
        self.p = ep
        self.c = np.asarray(center, np.float64)
        self.L = float(ep["length"])
        self.D = float(ep["diameter"])
        self.R0 = self.D / 2.0
        self.flatten = float(ep.get("flatten", 0.94))
        self.nose = float(ep.get("nose_fraction", 0.25)) * self.L
        self.tail = float(ep.get("tail_fraction", 0.4)) * self.L
        self.tail_r = float(ep.get("tail_radius", 0.04)) * self.D
        self.tail_power = float(ep.get("tail_power", 0.85))
        self.gores = int(ep.get("gores", 20))
        self.sag = float(ep.get("gore_sag", 0.01))
        frames = ep.get("frames") or {}
        self.frame_spacing = float(frames.get("spacing", 0.08)) * self.L
        self.frame_bulge = float(frames.get("bulge", 0.006))

    # local coordinate a in [-L/2, L/2]: tail at -L/2, nose at +L/2
    def radius(self, a):
        a = np.asarray(a, np.float64)
        dn = self.L / 2.0 - a
        dt = a + self.L / 2.0
        r = np.full_like(a, self.R0)
        q = np.clip((self.nose - dn) / max(self.nose, 1e-6), 0.0, 1.0)
        r = np.where(dn < self.nose, self.R0 * np.sqrt(np.clip(1.0 - q * q, 0.0, 1.0)), r)
        qt = np.clip(dt / max(self.tail, 1e-6), 0.0, 1.0)
        rt = self.tail_r + (self.R0 - self.tail_r) * (1.0 - (1.0 - qt) ** 2) ** self.tail_power
        r = np.where(dt < self.tail, np.minimum(rt, r), r)
        return r

    def frames_x(self):
        """Local x of the ring frames (ends excluded)."""
        n = int(self.L / self.frame_spacing)
        xs = (np.arange(1, n) - n / 2.0) * self.frame_spacing
        return xs[np.abs(xs) < self.L / 2.0 - 0.06 * self.L]

    def r_full(self, a, theta):
        """Radius with gore pillows and frame pillows: (A,) x (T,) -> (A, T)."""
        a = np.asarray(a, np.float64)[:, None]
        th = np.asarray(theta, np.float64)[None, :]
        r = self.radius(a[:, 0])[:, None]
        pillow = 1.0 + self.sag * (1.0 - np.cos(self.gores * th)) / 2.0
        fx = self.frames_x()
        if len(fx):
            d = np.min(np.abs(a - fx[None, :]), axis=1, keepdims=True)
            fr = 1.0 + self.frame_bulge * np.clip(d / (self.frame_spacing / 2.0), 0.0, 1.0) ** 0.6
        else:
            fr = 1.0
        return r * pillow * fr

    def point(self, a, theta, r=None, lift=0.0):
        """Points at local a (A,) and theta (A,) (paired), lifted along the radius."""
        a = np.asarray(a, np.float64)
        th = np.asarray(theta, np.float64)
        rr = (self.radius(a) if r is None else r) + lift
        y = -rr * np.sin(th)
        z = rr * np.cos(th) * self.flatten
        z = self._flat_bottom(z, rr)
        return np.stack([self.c[0] + a, self.c[1] + y, self.c[2] + z], -1)

    def _flat_bottom(self, z, r):
        zf = -r * self.flatten * 0.965
        k = 0.05 * np.maximum(r, 1.0)
        h = np.clip(0.5 + 0.5 * (z - zf) / k, 0.0, 1.0)
        return zf + (z - zf) * h + k * h * (1.0 - h)

    def normal(self, a, theta):
        """Approximate outward normals (ellipse normal tilted by the profile slope)."""
        a = np.asarray(a, np.float64)
        th = np.asarray(theta, np.float64)
        h = 2.0
        slope = (self.radius(a + h) - self.radius(a - h)) / (2 * h)
        ny = -np.sin(th)
        nz = np.cos(th) / max(self.flatten, 1e-3)
        nr = ap.unit(np.stack([np.zeros_like(a), ny, nz], -1))
        n = nr + np.stack([-slope, np.zeros_like(a), np.zeros_like(a)], -1)
        return ap.unit(n)

    def bottom_z(self, a):
        return self.c[2] - self.radius(np.asarray(a, np.float64)) * self.flatten * 0.965

    def theta_at_height(self, frac):
        """theta (starboard side, > pi) where the surface sits frac x D_v above the bottom."""
        zc = -1.0 + 2.0 * frac
        return 2.0 * math.pi - math.acos(np.clip(zc, -1.0, 1.0))


class EnvelopeBuild:
    def __init__(self, ep, center, slot, rng, detail=1.0, livery_role="envelope", mirror_y=False):
        self.ep = ep
        self.m = EnvelopeModel(ep, center)
        self.slot = slot
        self.rng = rng
        self.detail = detail
        self.parts = []
        self.anchors = {}
        self.role = livery_role

    def build(self, armour_slot=None, tape_slot_role="envelope_tape"):
        m = self.m
        S = self.slot
        ep = self.ep
        n_rows = int(np.clip(m.L / 11.0 * self.detail, 120, 520))
        per_gore = int(np.clip(round(10 * self.detail), 6, 12))
        n_cols = m.gores * per_gore
        u = np.linspace(0.0, 1.0, n_rows)
        # Rows dense at both ends (tail -> nose).
        u = 0.5 - 0.5 * np.cos(np.pi * u) * 0.35 - (0.5 - u) * 0.65
        a = -m.L / 2.0 + u * m.L
        a[-1] = m.L / 2.0
        theta = np.linspace(0.0, 2.0 * np.pi, n_cols, endpoint=False)
        r = m.r_full(a, theta)
        A = np.broadcast_to(a[:, None], r.shape)
        T = np.broadcast_to(theta[None, :], r.shape)
        pts = m.point(A.ravel(), T.ravel(), r.ravel()).reshape(n_rows, n_cols, 3)
        # The nose tip is a pole.
        pts[-1] = m.point(np.array([m.L / 2.0]), np.array([0.0]), np.array([0.0]))[0]
        # Aged lower third: split the skin into the lit field and the weathered belly.
        env_slot = S(self.role)
        aged = S("envelope_aged")
        skin = ap.grid(pts, env_slot, wrap=True)
        if aged != env_slot:
            zc = skin.positions[skin.faces].mean(axis=1)[:, 2]
            low = zc < m.c[2] - m.R0 * m.flatten * 0.55
            skin.face_slots = low.astype(np.int32)
            skin.slot_names = [env_slot, aged]
        skin.colors[:, 2] = self.rng.random() * 0.2
        self.parts.append(skin)
        self.a_rows = a
        self._tapes(S(tape_slot_role))
        self._frames(S(tape_slot_role) if (ep.get("frames") or {}).get("material", "brass") != "brass" else S("trim"))
        self._load_band(S(tape_slot_role))
        if (ep.get("net") or {}).get("cell", 0):
            self._net(S("rope"))
        if (ep.get("armour") or {}).get("cover", 0) > 0:
            self._armour(armour_slot or S("iron"))
        self._nose(S("trim"))
        self._tail(S("trim"), S("iron"), S("pennant"))
        patch = ep.get("patch")
        if patch:
            self._patch(S(patch.get("role", "envelope_aged")), patch)
        if (ep.get("fins") or {}).get("count", 0):
            self._fins()
        return merge(self.parts)

    # --- surface details -------------------------------------------------------------------

    def _seam_paths(self, thetas, a0, a1, n, lift):
        m = self.m
        a = np.linspace(a0, a1, n)
        paths, ups = [], []
        for th in thetas:
            r = m.r_full(a, np.array([th]))[:, 0]
            paths.append(m.point(a, np.full(n, th), r, lift))
            ups.append(m.normal(a, np.full(n, th)))
        return np.stack(paths), np.stack(ups)

    def _tapes(self, slot):
        m = self.m
        tp = self.ep.get("tapes") or {}
        width = float(tp.get("width", 8.0))
        thetas = 2.0 * np.pi * np.arange(m.gores) / m.gores
        n = int(np.clip(m.L / 18.0, 80, 360))
        a0 = -m.L / 2.0 + 0.004 * m.L
        a1 = m.L / 2.0 - 0.012 * m.L
        paths, ups = self._seam_paths(thetas, a0, a1, n, 0.2)
        # Taper the tape width where the gores converge at the nose and tail.
        rad = m.radius(np.linspace(a0, a1, n))
        scale = np.clip(rad / m.R0 * 1.6, 0.25, 1.0)
        prof = ap.rect_profile(width, 1.0, 0.3)
        self.parts.append(ap.sweep(paths, prof, up=ups, slot=slot, flat=True, scale=np.broadcast_to(scale, (len(thetas), n))))
        # Dorsal livery stripe: a wide band over the top (the Tern's teal stripe).
        stripe = float(self.ep.get("dorsal_stripe", 0.0))
        if stripe > 0:
            half = stripe / 2.0 / m.R0
            ths = np.linspace(-half, half, 9)
            ps, _ = self._seam_paths(ths, a0 + 0.06 * m.L, a1 - 0.08 * m.L, n, 0.35)
            self.parts.append(ap.grid(np.transpose(ps, (1, 0, 2)), slot, flip=False))

    def _frames(self, slot):
        m = self.m
        fr = self.ep.get("frames") or {}
        bw = float(fr.get("band_width", 16.0))
        xs = m.frames_x()
        if not len(xs):
            return
        n = m.gores * 6
        th = np.linspace(0.0, 2.0 * np.pi, n, endpoint=False)
        paths, ups = [], []
        for x in xs:
            r = m.r_full(np.array([x]), th)[0]
            paths.append(m.point(np.full(n, x), th, r, 0.6))
            ups.append(m.normal(np.full(n, x), th))
        prof = ap.rect_profile(bw, 1.6, 0.5)
        # Ring paths run round the axis; the sweep's "up" is the surface normal.
        ring = ap.sweep(np.stack(paths), prof, up=np.stack(ups), slot=slot, flat=True, closed_path=True, caps=False)
        self.parts.append(ring)
        # Rivet heads on brass bands (1.2 cm domes at 8 cm pitch would be ~50k per ring; use 24 cm).
        if slot == self.slot("trim") and self.detail >= 0.8:
            dome = ap.lathe([[0, 0], [1.4, 0], [1.1, 0.7], [0, 1.0]], 8, slot=slot)
            mats = []
            for x, p_ring in zip(xs, paths):
                circ = np.linalg.norm(np.diff(np.vstack([p_ring, p_ring[:1]]), axis=0), axis=1).sum()
                k = int(circ / 24.0)
                tt = np.linspace(0.0, 2.0 * np.pi, k, endpoint=False)
                pr = m.point(np.full(k, x), tt, m.r_full(np.array([x]), tt)[0], 1.4)
                nr = m.normal(np.full(k, x), tt)
                for side in (-bw * 0.32, bw * 0.32):
                    for p, nn in zip(pr, nr):
                        mats.append(ap.matrix(p + [side, 0, 0], ap.z_to(nn)))
            if mats:
                self.parts.append(ap.instance(dome, np.stack(mats)))

    def _load_band(self, slot):
        m = self.m
        lb = self.ep.get("load_band") or {}
        h = float(lb.get("height", 0.38))
        width = float(lb.get("width", 34.0))
        th_s = m.theta_at_height(h)
        th_p = 2.0 * math.pi - th_s
        self.theta_band = (th_s, th_p)
        a = np.linspace(-m.L / 2.0, m.L / 2.0, 400)
        live = m.radius(a) > 0.55 * m.R0
        a = np.linspace(a[live][0], a[live][-1], int(np.clip(m.L / 20, 60, 300)))
        paths, ups = self._seam_paths([th_s, th_p], a[0], a[-1], len(a), 0.4)
        self.parts.append(ap.sweep(paths, ap.rect_profile(width, 2.4, 0.8), up=ups, slot=slot, flat=True))
        self.band_range = (a[0], a[-1])

    def band_points(self, xs_world, side):
        """Attachment points on the load band (world x, side +1 starboard / -1 port)."""
        m = self.m
        th = self.theta_band[0] if side > 0 else self.theta_band[1]
        a = np.clip(np.asarray(xs_world, np.float64) - m.c[0], self.band_range[0], self.band_range[1])
        r = m.r_full(a, np.array([th]))[:, 0]
        return m.point(a, np.full(len(a), th), r, 2.0)

    def _net(self, slot):
        m = self.m
        net = self.ep.get("net") or {}
        cell = float(net.get("cell", 60.0))
        th_s, th_p = self.theta_band
        half = 2.0 * math.pi - th_s           # angle from the top to the band
        a0, a1 = self.band_range
        a0 += 0.02 * m.L
        a1 -= 0.03 * m.L
        # Diamond lattice in (a, arc) at the nominal radius: lines at +-45 degrees.
        arc_half = half * m.R0
        pitch = cell * math.sqrt(2.0)
        lines = []
        for sign in (1.0, -1.0):
            k_min = int(math.floor((-arc_half - sign * (a1 - a0)) / pitch)) - 1
            k_max = int(math.ceil((arc_half + abs(a1 - a0)) / pitch)) + 1
            for k in range(k_min, k_max + 1):
                # arc = sign * (a - a0) + k * pitch - arc_half ... clip to the rectangle.
                c0 = k * pitch - arc_half
                aa = np.linspace(a0, a1, 600)
                arc = sign * (aa - a0) + c0
                ok = np.abs(arc) <= arc_half
                if ok.sum() < 3:
                    continue
                aa, arc = aa[ok], arc[ok]
                length = math.hypot(aa[-1] - aa[0], arc[-1] - arc[0])
                count = int(np.clip(length / 28.0, 4, 200))
                aa_r = np.linspace(aa[0], aa[-1], count)
                arc_r = np.interp(aa_r, aa, arc) if sign > 0 else np.interp(aa_r, aa[::-1], arc[::-1])
                th = -arc_r / m.R0
                r = m.r_full(aa_r, np.array([0.0]))[:, 0]
                lines.append(m.point(aa_r, th, r, 1.6))
        by = {}
        for ln in lines:
            by.setdefault(len(ln), []).append(ln)
        for _, group in sorted(by.items()):
            self.parts.append(ap.tubes(np.stack(group), 1.6, 4, slot=slot, caps=False))

    def _armour(self, slot):
        """Riveted scale plates over the lower third."""
        m = self.m
        ar = self.ep.get("armour") or {}
        cover = float(ar.get("cover", 0.33))
        pw, ph = (float(v) for v in ar.get("plate", [60, 40]))
        half = cover * math.pi
        a_live = np.linspace(-m.L / 2.0, m.L / 2.0, 500)
        live = a_live[m.radius(a_live) > 0.7 * m.R0]
        a0, a1 = live[0], live[-1]
        rows = int((a1 - a0) / (ph * 0.85))
        cols = int(2 * half * m.R0 / pw)
        patches, values = [], []
        for i in range(rows):
            ac = a0 + (i + 0.5) * (a1 - a0) / rows
            shift = 0.5 * (i % 2)
            for j in range(cols):
                tc = math.pi - half + (j + 0.5 + shift) * 2 * half / cols
                if abs(tc - math.pi) > half:
                    continue
                da = np.array([-ph * 0.55, -ph * 0.2, ph * 0.2, ph * 0.55])
                dt = np.array([-0.5, -0.17, 0.17, 0.5]) * (2 * half / cols) * 0.98
                A = ac + da[:, None] + 0 * dt[None, :]
                T = tc + 0 * da[:, None] + dt[None, :]
                lift = 2.0 + 1.2 * (1.0 - np.abs(da[:, None]) / (ph * 0.55)) * (1.0 - np.abs(dt[None, :]) / np.abs(dt).max()) ** 0.3
                lift = lift + (ph * 0.55 - da[:, None]) / ph * 1.5     # the forward edge tucks under the plate ahead
                r = np.array([m.r_full(A[k], T[k]).diagonal() for k in range(4)])
                P = m.point(A.ravel(), T.ravel(), r.ravel() + lift.ravel()).reshape(4, 4, 3)
                patches.append(P)
                values.append(self.rng.random())
        if patches:
            self.parts.append(ap.grids(np.stack(patches), slot, values))

    def _nose(self, slot):
        m = self.m
        npar = self.ep.get("nose_cap") or {}
        cap_d = float(npar.get("diameter", 0.2)) * m.D
        # Cap: from the tip back to where the radius reaches cap_d / 2.
        a = np.linspace(m.L / 2.0 - m.nose, m.L / 2.0, 200)
        r = m.radius(a)
        k = np.nonzero(r <= cap_d / 2.0)[0]
        a_cap = a[k[0]] if len(k) else m.L / 2.0 - 10.0
        aa = np.linspace(a_cap, m.L / 2.0, 14)
        rr = m.radius(aa) * 1.012 + 1.5
        rr[-1] = 0.0
        prof = np.stack([rr, aa - aa[0]], 1)
        prof = np.vstack([[[rr[0] - 4.0, -6.0], [rr[0] + 3.0, -6.0], [rr[0] + 3.0, 0.0]], prof])
        cap = ap.lathe(prof, 32, slot=slot, crease=40.0)
        cap.transform(ap.matrix((m.c[0] + aa[0], m.c[1], m.c[2]), ap.z_to([1.0, 0.0, 0.0]), [1.0, 1.0, 1.0]))
        cap.positions[:, 2] = m.c[2] + (cap.positions[:, 2] - m.c[2]) * m.flatten
        self.parts.append(cap)
        tip = np.array([m.c[0] + m.L / 2.0, m.c[1], m.c[2]])
        if npar.get("mooring_cone", True):
            cl = 0.1 * m.D
            cone = ap.lathe([[0.06 * m.D, 0], [0.065 * m.D, 4], [0.02 * m.D, cl * 0.8], [0.012 * m.D, cl * 0.8], [0.012 * m.D, cl],
                             [0.03 * m.D, cl + 4], [0.0, cl + 10]], 24, slot=slot)
            cone.transform(ap.matrix(tip - [6.0, 0, 0], ap.z_to([1.0, 0.0, 0.0])))
            self.parts.append(cone)
            ring = ap.tube(np.array([[0, -1, 0], [0, 0, 1], [0, 1, 0], [0, 0, -1], [0, -1, 0]], float) * 9.0, 2.0, 6, slot=slot, smooth=4)
            ring.translate(tip + [cl + 14.0, 0, 0])
            self.parts.append(ring)
            tip = tip + [cl + 23.0, 0, 0]
        self.anchors["bridle"] = tip

    def _tail(self, trim_slot, iron_slot, pennant_slot):
        m = self.m
        tp = self.ep.get("tail") or {}
        end = np.array([m.c[0] - m.L / 2.0, m.c[1], m.c[2]])
        rt = m.tail_r
        cone = ap.lathe([[rt * 1.15, 0], [rt * 1.2, 6], [rt * 0.7, rt * 1.6], [rt * 0.25, rt * 2.4], [0, rt * 2.6]], 24, slot=trim_slot)
        cone.transform(ap.matrix(end + [rt * 0.4, 0, 0], ap.z_to([-1.0, 0.0, 0.0])))
        self.parts.append(cone)
        staff_len = float(tp.get("staff", 0.05)) * m.L
        if staff_len > 0:
            p0 = end - [rt * 2.0, 0, 0]
            p1 = p0 - [staff_len, 0, 0]
            self.parts.append(ap.tube(np.stack([p0, p1]), 3.0, 8, slot=iron_slot))
            self.anchors["tail_staff"] = p1
            if tp.get("pennant", True):
                self.parts.append(pennant(p1 + [8.0, 0, 6.0], float(tp.get("pennant_length", staff_len * 1.6)),
                                          max(30.0, 0.05 * m.D), pennant_slot, self.rng, direction=(-1.0, 0.0, -0.08)))

    def _patch(self, slot, patch):
        """A patched gore: a rectangle of a different canvas sewn over the skin (asymmetry)."""
        m = self.m
        at = float(patch.get("at", 0.3))
        size = patch.get("size", [300.0, 220.0])
        th0 = float(patch.get("theta", 4.2))
        a0 = -m.L / 2.0 + at * m.L
        da = np.linspace(-size[0] / 2, size[0] / 2, 8)
        dt = np.linspace(-size[1] / 2, size[1] / 2, 6) / m.R0
        A = a0 + da[:, None] + 0 * dt[None, :]
        T = th0 + 0 * da[:, None] + dt[None, :]
        r = m.r_full(A[:, 0], T[0])
        P = m.point(A.ravel(), T.ravel(), r.ravel() + 0.6).reshape(A.shape + (3,))
        self.parts.append(ap.grid(P, slot))
        # Stitching: a cord along each edge.
        edges = [P[:, 0], P[-1, :], P[::-1, -1], P[0, ::-1]]
        self.parts.append(ap.tubes(np.stack([ap.resample(e, 8) for e in edges]), 1.2, 4, slot=self.slot("envelope_tape")))

    # --- fins ----------------------------------------------------------------------------

    def _fins(self):
        m = self.m
        fp = self.ep["fins"]
        layout = fp.get("layout", "cruciform")
        count = int(fp.get("count", 4))
        if layout == "y_tail":
            angles = [0.0, math.radians(120.0), math.radians(240.0)]
        elif layout == "v_tail":
            angles = [math.radians(-55.0), math.radians(55.0)]
        elif layout == "x_tail":
            angles = [math.radians(a) for a in (45.0, 135.0, 225.0, 315.0)]
        else:
            angles = [k * 2.0 * math.pi / max(count, 1) for k in range(count)]
        angles = angles if layout in ("y_tail", "v_tail") else angles[:count]
        chord = float(fp.get("chord", 0.15)) * m.L
        span = float(fp.get("span", 0.45)) * m.D
        for k, phi in enumerate(angles):
            self.parts.append(framed_fin(m, phi, chord, span, fp, self.slot, self.rng, k))


def framed_fin(m, phi, chord, span, fp, S, rng, index=0):
    """A fin at roll angle phi near the tail: leading-edge spar, ribs every 60-90 cm, a sagging
    membrane between them, a hinged flap on the trailing 30 %, scalloped or tattered edge."""
    sweep_deg = float(fp.get("sweep_deg", 40.0))
    edge = fp.get("edge", "straight")
    flap_frac = float(fp.get("flap", 0.3))
    taper = float(fp.get("taper", 0.55))
    a_root_te = -m.L / 2.0 + float(fp.get("root_aft", 0.03)) * m.L
    a_root_le = a_root_te + chord
    er = np.array([0.0, -math.sin(phi), math.cos(phi)])
    er_f = np.array([0.0, -math.sin(phi), math.cos(phi) * m.flatten])
    ex = np.array([1.0, 0.0, 0.0])
    en = np.cross(ex, er)           # the fin's side normal
    spacing = float(fp.get("rib_spacing", 75.0))
    n_ribs = max(3, int(fp.get("ribs", 0)) or int(span / spacing) + 2)
    f = np.linspace(0.0, 1.0, n_ribs)
    tip_chord = chord * taper
    back = span * math.tan(math.radians(sweep_deg))
    r_le = float(m.radius(np.array([a_root_le]))[0])
    r_te = float(m.radius(np.array([a_root_te]))[0])
    le0 = m.c + ex * a_root_le + er_f * (r_le - 2.0)
    te0 = m.c + ex * a_root_te + er_f * (r_te - 2.0)
    le1 = le0 + er * span - ex * back
    te1 = le1 - ex * tip_chord

    def le(fr):
        return le0 + (le1 - le0) * fr

    def te(fr):
        return te0 + (te1 - te0) * fr

    les = np.stack([le(x) for x in f])
    tes = np.stack([te(x) for x in f])
    # Membrane grid: rows = chord samples (LE -> TE), cols = span samples.
    n_c = 14
    n_s = (n_ribs - 1) * 6 + 1
    fs = np.linspace(0.0, 1.0, n_s)
    le_s = np.stack([le(x) for x in fs])
    te_s = np.stack([te(x) for x in fs])
    # Edge cut: scallops between ribs or tattered notches shorten the chord near the TE.
    rib_phase = (fs * (n_ribs - 1)) % 1.0
    cut = np.zeros(n_s)
    if edge == "scalloped":
        cut = 0.08 * np.sin(np.pi * rib_phase)
    elif edge == "tattered":
        noise = Noise(int(rng.integers(1 << 30)))
        cut = 0.06 + 0.16 * np.clip(noise.fbm3(np.stack([fs * 9.0, np.full(n_s, index * 3.1), np.zeros(n_s)], 1), 1.0, 3) + 0.4, 0.0, 1.2)
        cut *= np.where(rib_phase < 0.08, 0.2, 1.0)
    end = 1.0 - cut
    flap_v = 1.0 - flap_frac
    sag_amp = 0.03 * (span / max(n_ribs - 1, 1)) * np.sin(np.pi * rib_phase)
    parts = []
    lin = np.linspace(0.0, 1.0, n_c)[:, None]
    ranges = ((np.zeros(n_s), np.minimum(flap_v - 0.015, end - 0.01)),
              (np.minimum(flap_v + 0.015, end - 0.02), np.maximum(end, flap_v + 0.02)))
    for v0, v1 in ranges:
        slot = S("sail")
        vv = v0[None, :] + (v1 - v0)[None, :] * lin
        P = le_s[None] + (te_s - le_s)[None] * vv[..., None]
        bulge = sag_amp[None, :] * np.sin(np.pi * np.clip(vv, 0, 1))
        P = P + en[None, None] * bulge[..., None]
        sheet = ap.grid(P, slot)
        parts.append(merge([sheet, ap.grid(P - en * 0.8, slot, flip=True)]))
    # Spars: leading edge, ribs, and a thin trailing edge on straight fins.
    spar = S("spar")
    parts.append(ap.tube(les, 6.0, 8, slot=spar))
    ribs = []
    for k in range(n_ribs):
        reach = 1.0 - cut[min(k * 6, n_s - 1)]
        ribs.append(les[k][None] + (tes[k] - les[k])[None] * np.linspace(0.0, reach, 6)[:, None])
    parts.append(ap.tubes(np.stack(ribs), 3.0, 6, slot=spar))
    if edge == "straight":
        parts.append(ap.tube(tes, 2.5, 6, slot=spar))
    # Flap hinge knuckles.
    hinge_pts = le_s + (te_s - le_s) * flap_v
    knuckle = ap.lathe([[0.0, -6.0], [3.0, -6.0], [3.0, 6.0], [0.0, 6.0]], 8, slot=S("trim"))
    mats = []
    for k in range(1, n_s - 1, 5):
        d = ap.unit(hinge_pts[min(k + 1, n_s - 1)] - hinge_pts[k - 1])
        mats.append(ap.matrix(hinge_pts[k], ap.z_to(d)))
    if mats:
        parts.append(ap.instance(knuckle, np.stack(mats)))
    return merge(parts)


def pennant(start, length, width, slot, rng, direction=(-1.0, 0.0, 0.0), tails=True):
    """A streaming pennant: a tapering two-sided ribbon with a gentle wave, forked at the end."""
    d = ap.unit(direction)
    side = ap.unit(np.cross([0.0, 0.0, 1.0], d)) if abs(d[2]) < 0.95 else np.array([0.0, 1.0, 0.0])
    n = 24
    t = np.linspace(0.0, 1.0, n)
    phase = rng.uniform(0, 6.28)
    wave = np.sin(t * 7.0 + phase) * 0.05 * length * t
    centre = np.asarray(start, np.float64)[None] + d[None] * (t * length)[:, None] + side[None] * wave[:, None]
    centre[:, 2] -= 0.04 * length * t ** 2
    w = width * (1.0 - 0.75 * t)
    up = np.array([0.0, 0.0, 1.0])
    pts = np.stack([centre - up * w[:, None] / 2.0, centre + up * w[:, None] / 2.0], 1)
    if tails:
        fork = t > 0.82
        pts[fork, 1] = centre[fork] + up * (w[fork, None] / 2.0) * 0.1
    mesh = ap.grid(pts, slot)
    return merge([mesh, mesh.copy().flip()])


# =========================================================================== spine and truss

def spine_truss(env, x0, x1, depth, width, slot, catwalk_slot=None, rail_slot=None, rng=None):
    """A triangular Warren truss hugging the envelope's underside from x0 to x1 (world):
    two top chords on the skin, a bottom chord `depth` below, zig-zag diagonals, a grating
    catwalk on the bottom chord. Returns (mesh, info) with the bottom chord line."""
    m = env
    n = int(max(8, (x1 - x0) / max(depth, 40.0))) * 2 + 1
    xs = np.linspace(x0, x1, n)
    a = xs - m.c[0]
    zb = m.bottom_z(a)
    z_low = zb.min() - depth
    # Bottom chord: straight at z_low in the middle, rising to the skin at the ends.
    ends = smoothstep(0.0, 0.12, (xs - x0) / (x1 - x0)) * smoothstep(0.0, 0.12, (x1 - xs) / (x1 - x0))
    bottom = np.stack([xs, np.full(n, m.c[1]), zb - (zb - z_low) * ends], 1)
    top_l = np.stack([xs, np.full(n, m.c[1] - width / 2.0), zb + 4.0], 1)
    top_r = np.stack([xs, np.full(n, m.c[1] + width / 2.0), zb + 4.0], 1)
    chord_r = max(3.5, depth * 0.05)
    parts = [ap.tubes(np.stack([bottom, top_l, top_r]), chord_r, 8, slot=slot)]
    members = []
    for i in range(0, n - 1):
        for top in (top_l, top_r):
            a_, b_ = (bottom[i], top[i + 1]) if i % 2 == 0 else (top[i], bottom[i + 1])
            members.append(np.stack([a_, b_]))
    for i in range(0, n, 2):
        members.append(np.stack([top_l[i], top_r[i]]))
        members.append(np.stack([bottom[i], top_l[i] * 0.5 + top_r[i] * 0.5]))
    parts.append(ap.tubes(np.stack([ap.resample(mm, 3) for mm in members]), chord_r * 0.6, 6, slot=slot))
    if catwalk_slot is not None:
        mid = ends > 0.98
        if mid.sum() > 2:
            cw = bottom[mid] + [0.0, 0.0, chord_r + 2.0]
            parts.append(ap.sweep(cw[None], ap.rect_profile(40.0, 4.0, 0.5), slot=catwalk_slot, flat=True))
    return merge(parts), {"bottom": bottom, "z_low": float(z_low)}
