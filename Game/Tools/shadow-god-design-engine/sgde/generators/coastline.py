"""kind "coastline": a site's shore, from the playable edge down to the seabed.

The input is the playable edge as a polyline in the site's local frame (centimetres, Unreal axes)
and a profile per polyline segment. The generator sweeps a cross-section along the edge (the edge
itself stays exactly where it is: the strip's first row is the polyline at `edge_height_cm`, so the
site's own ground meets it without a gap), blends the profiles over `blend_m` at every polyline
vertex, adds erosion-style detail, and splits the strip into Nanite sectors along the shore
(pivot "world": placed at the site's origin, like the panorama).

PROFILES (coastline_profiles.py; every number in "segments": [{"profile": kind, ...}] or in
"profiles": {kind: {...}} overrides the kind's defaults):
  cliff       plateau, rounded brink, a near-vertical face in strata (hard beds proud, soft beds
              recessed, partings), gullies carved by stream power down the face, joints, a talus
              apron of boulders, a wave-cut platform with ledges and pools, a step and the seabed.
  beach       backshore with dunes, berm, beach face (rise/run `face_slope`) with cusps through the
              swash zone, low-tide terrace, trough and longshore bar. The sand is `sediment`
              (e.g. Ground_BlackSand for Ashveil's Cinder Coast, Ground_CoralSand for Hush).
  revetment   a dyke's armoured seaward face (1:`slope`) of dressed blocks laid in staggered
              courses, a rip-rap toe berm, a row of timber breakwater piles every `pile_spacing_m`
              with a tarred waling, then the foreshore (Moonhythe's Ring-Dyke).
  mangrove    a bank down to a tidal mud flat with creeks carved by stream power, and mangrove
              root tangles (prop roots arching from a trunk stub; a "Canopy_NN" socket on each
              trunk lets the art builder place a crown).
  reed        the same mud flat higher up, near high water, with reed clumps along the seaward
              band.
  sea_stacks  a lower, more broken rocky shore, plus free-standing stacks offshore (`count`,
              `height_m`, `radius_m`, `offset_m` ranges): columnar basalt ("columns") or layered
              pinnacles ("bedded"); one SDF mesh each.
  Stacks can also be placed explicitly: "stacks": [{"at_m" (along the edge), "offset_m"
  (seaward), "height_m" (above sea level), "radius_m", "kind"}].

OTHER PARAMS: "polyline" [[x, y], ...] cm (the playable edge), "closed" (an island's whole
coast), "sea_side" ("left" | "right" of the polyline walking from its first point, in Unreal's
numbers: rotating from +X towards +Y counts as left), "edge_height_cm" (a number or one per
polyline point), "sea_level_cm", "tide_range_cm" (low to high water), "seabed_cm", "width_m"
(the least strip width; a profile reaching the seabed farther out widens it), "nearshore_slope"
(the steepest mean slope, rise/run, from the last shore feature to the seabed), "quad_m" (mesh
spacing; faces get finer by their importance), "sector_m", "skirt_m" (seaward and end skirts),
"blend_m", "pin_m" (detail fades in over this distance from the edge), "normal_smooth_m"
(smoothing of the sweep direction; the seaward radius of curvature should exceed the strip
width), "ao_m", "continent" (for the review sheets), "nanite", "collision".

VERTEX COLOURS (ground, piles, blocks, roots, reeds and stacks alike):
  R  ambient occlusion (1 = open)
  G  surf line: where foam can run, peaking at mean sea level and spreading over the tide range
     plus the run-up (wide on flat beaches, narrow on cliffs)
  B  wet: 1 below high water, fading out over the splash height above it (salt and spray)
  A  bare rock: cliff faces, platforms, talus, revetment stone, stacks (0 on sand and mud)
Faces take the rock family where A > 0.5 and the sediment family elsewhere (per segment); the
revetment's blocks and piles, the roots and the reeds have their own slots.

UVs are (along the shore, across the profile) in centimetres, so cliff faces are not stretched.
"""
import math
import time
from pathlib import Path

import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree

from .. import parametric as pm
from .. import terrain as T
from ..mesh import Mesh, merge, smoothstep
from ..noise import Noise
from . import Asset, deep_merge, generator
from . import airship_parts as ap
from . import coastline_profiles as CP

DEFAULTS = {
    "polyline": [[0.0, -15000.0], [0.0, 15000.0]],
    "closed": False,
    "sea_side": "left",
    "edge_height_cm": 300.0,
    "sea_level_cm": 0.0,
    "tide_range_cm": 300.0,
    "seabed_cm": -3000.0,
    "width_m": 110.0,
    "nearshore_slope": 0.16,
    "quad_m": 0.8,
    "sector_m": 100.0,
    "skirt_m": 6.0,
    "end_skirts": True,
    "blend_m": 30.0,
    "pin_m": 1.5,
    "normal_smooth_m": 20.0,
    "segments": [{"profile": "beach"}],
    "profiles": {},
    "stacks": [],
    "ao_m": 5.0,
    "continent": None,
    "nanite": True,
    "collision": "complex",
    "preview": {"size": 640, "ss": 2, "sun_bearing_deg": 225.0, "sun_elevation_deg": 30.0,
                "water": [0.022, 0.05, 0.058], "views": None},
}

WATER_SLOT = "Preview_Water"


# --------------------------------------------------------------------------------- the edge

class Edge:
    """The playable edge resampled at about quad_m (every input vertex kept exactly), with the
    arc length s (m), the sweep's seaward direction N (smoothed) and the tangent."""

    def __init__(self, params):
        pts = np.asarray(params["polyline"], np.float64).reshape(-1, 2) / 100.0
        if len(pts) < 2:
            raise ValueError("coastline: the polyline needs at least two points")
        self.closed = bool(params.get("closed", False))
        quad = float(params["quad_m"])
        loop = np.vstack([pts, pts[:1]]) if self.closed else pts
        samples, vertex_rows = [], []
        for j in range(len(loop) - 1):
            a, b = loop[j], loop[j + 1]
            m = max(1, int(round(np.linalg.norm(b - a) / quad)))
            vertex_rows.append(len(samples))
            for k in range(m):
                samples.append(a + (b - a) * (k / m))
        if not self.closed:
            vertex_rows.append(len(samples))
            samples.append(loop[-1])
        self.xy = np.asarray(samples)
        self.vertex_rows = vertex_rows             # row of each input vertex
        seg = np.linalg.norm(np.diff(np.vstack([self.xy, self.xy[:1]]) if self.closed else self.xy, axis=0), axis=1)
        self.s = np.concatenate([[0.0], np.cumsum(seg)])[:len(self.xy)]
        self.length = float(np.sum(seg))
        self.vertex_s = [float(self.s[r]) if r < len(self.s) else self.length for r in vertex_rows]
        if self.closed:
            tangent = np.roll(self.xy, -1, axis=0) - np.roll(self.xy, 1, axis=0)
        else:
            tangent = np.gradient(self.xy, axis=0)
        sigma = float(params["normal_smooth_m"]) / quad
        if sigma > 0:
            mode = "wrap" if self.closed else "nearest"
            tangent = np.stack([ndimage.gaussian_filter1d(tangent[:, k], sigma, mode=mode) for k in range(2)], 1)
        tangent /= np.maximum(np.linalg.norm(tangent, axis=1, keepdims=True), 1e-12)
        self.tangent = tangent
        left = np.stack([-tangent[:, 1], tangent[:, 0]], 1)
        side = params.get("sea_side", "left")
        if side not in ("left", "right"):
            raise ValueError("coastline: sea_side must be 'left' or 'right'")
        self.normal = left if side == "left" else -left
        heights = params["edge_height_cm"]
        if np.ndim(heights) == 0:
            self.edge_z = np.full(len(self.xy), float(heights) / 100.0)
        else:
            h = np.asarray(heights, np.float64) / 100.0
            if len(h) != len(pts):
                raise ValueError("coastline: edge_height_cm needs one value per polyline point")
            hs = np.concatenate([h, h[:1]]) if self.closed else h
            self.edge_z = np.interp(self.s, self.vertex_s[:len(hs)] if not self.closed else self.vertex_s + [self.length], hs)


def _segment_weights(edge, count, blend):
    """(rows, segments) partition of unity: segment j covers the edge between input vertices j
    and j + 1, faded over `blend` metres at each vertex."""
    s = edge.s
    bounds = edge.vertex_s if not edge.closed else edge.vertex_s + [edge.length]
    weights = np.zeros((len(s), count))
    n_spans = len(bounds) - 1
    for j in range(n_spans):
        k = min(j, count - 1)
        a, b = bounds[j], bounds[j + 1]
        rise = np.ones_like(s) if (j == 0 and not edge.closed) else smoothstep(a - blend / 2.0, a + blend / 2.0, s)
        fall = np.ones_like(s) if (j == n_spans - 1 and not edge.closed) else 1.0 - smoothstep(b - blend / 2.0, b + blend / 2.0, s)
        w = rise * fall
        if edge.closed and j == 0:
            # The first span also catches the wrap-around blend at the seam.
            w = np.maximum(w, smoothstep(edge.length - blend / 2.0, edge.length + blend / 2.0, s + edge.length) *
                           (1.0 - smoothstep(bounds[1] - blend / 2.0, bounds[1] + blend / 2.0, s)))
        if edge.closed and j == n_spans - 1:
            w = np.maximum(w, (1.0 - smoothstep(-blend / 2.0, blend / 2.0, s)) * smoothstep(a - blend / 2.0, a + blend / 2.0, s + edge.length))
        weights[:, k] += w
    total = np.maximum(weights.sum(axis=1, keepdims=True), 1e-9)
    return weights / total


def _segments(params):
    """The segment list with every profile's parameters resolved (defaults < profiles < segment)."""
    out = []
    for entry in params["segments"]:
        kind = entry.get("profile", "beach")
        if kind not in CP.PROFILE_DEFAULTS:
            raise ValueError(f"coastline: profile must be one of {CP.PROFILE_KINDS}, not '{kind}'")
        merged = deep_merge(CP.PROFILE_DEFAULTS[kind], (params.get("profiles") or {}).get(kind, {}))
        merged = deep_merge(merged, {k: v for k, v in entry.items() if k != "profile"})
        out.append((kind, merged))
    if not out:
        raise ValueError("coastline: segments is empty")
    return out


# ------------------------------------------------------------------------------- the strip

class Strip:
    """The swept grid (rows along the shore, columns across it) before and after detail."""

    def __init__(self, params, seed, log=print):
        self.params = params
        self.seed = seed
        self.edge = Edge(params)
        self.segs = _segments(params)
        self.sea = float(params["sea_level_cm"]) / 100.0
        self.tide = float(params["tide_range_cm"]) / 100.0
        self.bed = float(params["seabed_cm"]) / 100.0
        self.width = float(params["width_m"])
        self.slope = float(params["nearshore_slope"])
        self.weights = _segment_weights(self.edge, len(self.segs), float(params["blend_m"]))
        self.dominant = np.argmax(self.weights, axis=1)
        self._cache = {}
        self._profiles()

    def shore(self, edge_z):
        return CP.Shore(edge=float(edge_z), sea=self.sea, tide=self.tide, bed=self.bed, width=self.width, slope=self.slope)

    def profile(self, j, edge_z):
        key = (j, round(float(edge_z), 2))
        if key not in self._cache:
            kind, p = self.segs[j]
            self._cache[key] = CP.build(kind, p, self.shore(edge_z))
        return self._cache[key]

    def _profiles(self):
        quad = float(self.params["quad_m"])
        longest = 0.0
        for j in range(len(self.segs)):
            for z in (self.edge.edge_z.min(), self.edge.edge_z.max()):
                longest = max(longest, CP.weighted_length(self.profile(j, z)))
        self.cols = max(8, int(math.ceil(longest / quad)) + 1)
        rows = len(self.edge.xy)
        t = np.zeros((rows, self.cols))
        z = np.zeros((rows, self.cols))
        attrs = {k: np.zeros((rows, self.cols)) for k in CP.ATTRS}
        runup = np.zeros(rows)
        splash = np.zeros(rows)
        resampled = {}
        for i in range(rows):
            for j in np.nonzero(self.weights[i] > 1e-4)[0]:
                w = self.weights[i, j]
                prof = self.profile(j, self.edge.edge_z[i])
                key = (j, round(float(self.edge.edge_z[i]), 2))
                if key not in resampled:
                    resampled[key] = CP.resample(prof, self.cols)
                tj, zj, aj = resampled[key]
                t[i] += w * tj
                z[i] += w * zj
                for k in CP.ATTRS:
                    attrs[k][i] += w * aj[k]
                runup[i] += w * prof.runup_m
                splash[i] += w * prof.splash_m
        self.t, self.z, self.attrs = t, z, attrs
        self.runup, self.splash = runup, splash
        # Steepness of the cross-section (before detail): faces get the cliff detail.
        dt = np.gradient(t, axis=1)
        dz = np.gradient(z, axis=1)
        angle = np.degrees(np.arctan2(np.abs(dz), np.maximum(dt, 1e-6)))
        self.face = smoothstep(52.0, 70.0, angle) * smoothstep(0.3, 0.6, attrs["rock"])

    def _row_of(self, pos_m):
        """Nearest strip row for points (N, 3) in metres: the edge sample nearest in plan (valid
        while offsets stay short of the seaward radius of curvature)."""
        if not hasattr(self, "_rowtree"):
            self._rowtree = cKDTree(self.edge.xy)
        _, idx = self._rowtree.query(np.asarray(pos_m)[:, :2], k=1)
        return idx

    def ground_z(self, s, t):
        """Blended profile height (no detail) at an along-shore distance s and offset t (m)."""
        i = int(np.clip(np.searchsorted(self.edge.s, s), 0, len(self.edge.s) - 1))
        return float(np.interp(t, self.t[i], self.z[i]))

    def param(self, name, kinds=None, default=0.0):
        """Per-row blend of a numeric profile parameter over the segments that define it."""
        out = np.zeros(len(self.edge.xy))
        total = np.zeros(len(self.edge.xy))
        for j, (kind, p) in enumerate(self.segs):
            if (kinds is None or kind in kinds) and name in p:
                out += self.weights[:, j] * float(p[name])
                total += self.weights[:, j]
        return np.where(total > 1e-6, out / np.maximum(total, 1e-6), default), total


# ---------------------------------------------------------------------------- detail fields

def _hash(k, seed):
    v = np.sin(k * 12.9898 + seed * 78.233) * 43758.5453
    return (v - np.floor(v)) * 2.0 - 1.0


def _face_field(strip, seed):
    """Horizontal relief of cliff faces o(s, z) in metres (positive = proud, towards the sea):
    strata (hard and soft beds, partings), gullies carved by stream power down the face,
    joints and weathering. Returns a sampler (s, z) -> metres."""
    cliff_kinds = CP.CLIFF_LIKE
    first = next((p for kind, p in strip.segs if kind in cliff_kinds), None)
    if first is None:
        return None
    cell = max(0.3, float(strip.params["quad_m"]) * 0.45)
    s_max = strip.edge.length + 2.0 * cell
    z_lo = strip.sea - strip.tide - 2.0
    z_hi = float(strip.edge.edge_z.max()) + 3.0
    ns = int(math.ceil(s_max / cell)) + 1
    nz = int(math.ceil((z_hi - z_lo) / cell)) + 1
    s = np.arange(ns) * cell
    z = z_lo + np.arange(nz) * cell
    S, Z = np.meshgrid(s, z, indexing="xy")          # (nz, ns): rows up the face, columns along it
    bed = float(first["bed_m"])
    dip = math.tan(math.radians(float(first["dip_deg"])))
    warp = bed * 0.55 * T.fbm(S, Z * 2.0, seed + 41, 45.0, 3)
    zz = Z + dip * S + warp
    k = np.floor(zz / bed)
    f = zz / bed - k
    hard = _hash(k, seed)
    # Hard beds stand proud with a sharp lower lip and a face sloping back towards the top; soft
    # beds weather back into a concave hollow. The step between beds is a ledge.
    proud = np.where(hard > 0.0, hard * (1.0 - 0.35 * f), -0.35 + hard * 0.65 * (0.6 + 0.4 * np.sin(math.pi * f)))
    parting = 1.0 - smoothstep(0.0, 0.06, np.minimum(f, 1.0 - f))
    strata = proud - 0.5 * parting
    # Gullies: stream power on the face read as a surface draining downwards.
    rng = np.random.default_rng(seed + 43)
    rough = 0.35 * T.fbm(S * 0.6, Z, seed + 44, 7.0, 4)
    h0 = Z + rough
    fixed = np.zeros_like(h0, bool)
    fixed[0, :] = True
    h1 = T.stream_power(h0, cell, 0.04, 24, m=0.5, fixed=fixed, rng=rng)
    cut = np.maximum(h0 - h1, 0.0)
    cut = ndimage.gaussian_filter(cut, 0.8)
    scale = float(np.percentile(cut, 99.6)) or 1.0
    gully = np.clip(cut / scale, 0.0, 1.0) ** 0.6
    # Joints: clefts at irregular spacing along the shore, opening and closing with height.
    jrng = np.random.default_rng(seed + 45)
    spacing = float(first["joint_m"])
    joints = np.zeros_like(S)
    pos = jrng.uniform(0.0, spacing)
    jn = Noise(seed + 46)
    while pos < s_max:
        width = jrng.uniform(0.25, 0.6)
        depth = jrng.uniform(0.5, 1.0)
        run = smoothstep(-0.3, 0.3, jn.fbm2(np.full(nz, pos * 0.1), z / 6.0, 1.0, 3))
        joints = np.maximum(joints, depth * run[:, None] * np.exp(-((S - pos) / width) ** 2))
        pos += spacing * jrng.uniform(0.45, 1.55)
    weather = T.fbm(S, Z, seed + 47, 2.2, 4)
    fields = {"strata": strata, "gully": gully, "joint": joints, "weather": weather}

    def sample(name, s_q, z_q):
        return T.sample(fields[name], z_q, s_q, cell, z_lo, 0.0)
    return sample


def _creek_field(strip, seed):
    """Creeks on the tidal flats: stream power on a regular (s, t) grid of the blended profile,
    draining seaward. Returns a sampler (s, t) -> incision 0..1, or None without mud."""
    mud = strip.attrs["mud"]
    if mud.max() < 0.05:
        return None
    cell = 0.6
    t_max = float(strip.t[mud > 0.05].max()) + 15.0 if (mud > 0.05).any() else 40.0
    ns = int(math.ceil(strip.edge.length / cell)) + 2
    nt = int(math.ceil(t_max / cell)) + 1
    s = np.arange(ns) * cell
    tq = np.arange(nt) * cell
    rows = np.clip(np.searchsorted(strip.edge.s, s), 0, len(strip.edge.s) - 1)
    base = np.stack([np.interp(tq, strip.t[r], strip.z[r]) for r in rows])
    S, Tq = np.meshgrid(s, tq, indexing="ij")
    h = base + 0.12 * T.fbm(S, Tq, seed + 61, 9.0, 4)
    fixed = np.zeros_like(h, bool)
    fixed[:, -1] = True
    fixed |= base < strip.sea - strip.tide / 2.0 - 0.8
    h = T.fill_depressions(h, fixed, epsilon=2e-4, jitter=0.7, seed=seed + 62)
    rng = np.random.default_rng(seed + 63)
    h1 = T.stream_power(h, cell, 0.06, 30, m=0.5, fixed=fixed, rng=rng)
    cut = ndimage.gaussian_filter(np.maximum(h - h1, 0.0), 1.2)
    scale = float(np.percentile(cut, 99.5)) or 1.0
    creek = np.clip(cut / scale, 0.0, 1.0) ** 0.7

    def sample(s_q, t_q):
        return T.sample(creek, s_q, t_q, cell, 0.0, 0.0)
    return sample


def _detail(strip, seed):
    """Final positions (rows, cols, 3) in metres with the detail applied, plus the per-vertex
    along-shore s and cross-shore t used by masks and UVs."""
    edge = strip.edge
    rows, cols = strip.t.shape
    s = np.broadcast_to(edge.s[:, None], (rows, cols))
    t = strip.t.copy()
    z = strip.z.copy()
    pin = smoothstep(0.0, float(strip.params["pin_m"]), strip.t)
    A = strip.attrs
    face = strip.face * pin
    # Bays and buttresses: cliff-like shores wander in plan over tens of metres behind the brink
    # (the plateau, the edge and everything landward stay put).
    bays, w_bays = strip.param("bays_m", CP.CLIFF_LIKE, 0.0)
    if np.any(bays * w_bays > 0):
        top, _ = strip.param("top_m", CP.CLIFF_LIKE, 5.0)
        lam, _ = strip.param("bay_m", CP.CLIFF_LIKE, 60.0)
        wander = 2.0 * T.fbm(edge.s / lam, np.zeros_like(edge.s), seed + 31, 1.0, 3) * bays * w_bays
        reach = smoothstep(0.35, 1.0, strip.t / np.maximum(top[:, None], 0.5))
        t = t + wander[:, None] * reach
    # Cliff faces: horizontal relief along the sweep direction.
    sampler = _face_field(strip, seed)
    if sampler is not None and face.max() > 0:
        rel, _ = strip.param("bed_relief_m", CP.CLIFF_LIKE)
        gully, _ = strip.param("gully_m", CP.CLIFF_LIKE)
        jdep, _ = strip.param("joint_depth_m", CP.CLIFF_LIKE)
        sel = face > 1e-3
        sq, zq = s[sel], z[sel]
        ri = np.nonzero(sel)[0]
        o = (rel[ri] * sampler("strata", sq, zq) - gully[ri] * sampler("gully", sq, zq)
             - jdep[ri] * sampler("joint", sq, zq) + 0.12 * sampler("weather", sq, zq))
        # Rock near the brink and the foot also takes a share (the brink notched by gullies).
        t[sel] += o * face[sel]
        # The brink: gullies bite into the plateau's lip a little.
        z[sel] -= 0.25 * gully[ri] * sampler("gully", sq, zq) * face[sel] * smoothstep(0.6, 1.0, A["rock"][sel])
    # Ground relief (vertical), in world-ish coordinates so it reads as one surface.
    xy = edge.xy[:, None, :] + t[..., None] * edge.normal[:, None, :]
    X, Y = xy[..., 0], xy[..., 1]
    ground = (1.0 - strip.face) * pin
    dz = np.zeros_like(z)
    boulder, _ = strip.param("boulder_m", CP.CLIFF_LIKE + ("revetment",), 0.5)
    if A["talus"].max() > 0:
        # Boulders grow with the height of the face they fell from.
        scale = 1.0 + np.clip((edge.edge_z - strip.sea) / 35.0, 0.0, 2.5)
        lumps = np.abs(T.fbm(X / scale[:, None], Y / scale[:, None], seed + 71, 2.2, 3)) * 1.7 \
            + 0.5 * np.abs(T.fbm(X, Y, seed + 72, 0.7, 2))
        dz += A["talus"] * (boulder * scale)[:, None] * (lumps - 0.35)
    if A["platform"].max() > 0:
        ledges = T.ridged(X, Y, seed + 73, 9.0, 3)
        pools = smoothstep(0.15, 0.45, T.fbm(X, Y, seed + 74, 6.0, 3))
        dz += A["platform"] * (0.55 * ledges - 0.25 - 0.45 * pools)
    if A["dune"].max() > 0:
        dune, _ = strip.param("dune_m", ("beach",), 1.0)
        dz += A["dune"] * dune[:, None] * 0.6 * T.fbm(X, Y, seed + 75, 14.0, 4)
    if A["swash"].max() > 0:
        lam, _ = strip.param("cusp_m", ("beach",), 26.0)
        amp, _ = strip.param("cusp_cm", ("beach",), 20.0)
        phase = 1.2 * T.fbm(s, np.zeros_like(s), seed + 76, 60.0, 3)
        cusp = np.cos(2.0 * math.pi * s / lam[:, None] + phase)
        dz += A["swash"] * (amp[:, None] / 100.0) * (0.5 * cusp - 0.2)
        dz += A["swash"] * 0.04 * T.fbm(X * 3.0, Y, seed + 77, 1.2, 2)      # swash marks
    creeks = _creek_field(strip, seed)
    if creeks is not None:
        depth, _ = strip.param("creek_cm", ("mangrove", "reed"), 80.0)
        dz -= A["mud"] * (depth[:, None] / 100.0) * creeks(s, strip.t)
        dz += A["mud"] * 0.05 * T.fbm(X, Y, seed + 78, 2.5, 3)
    seabed = 1.0 - smoothstep(strip.sea - strip.tide / 2.0 - 4.0, strip.sea - strip.tide / 2.0 - 1.0, z)
    dz += seabed * (1.0 - A["revet"]) * 0.7 * T.fbm(X, Y, seed + 79, 22.0, 3)
    z = z + dz * ground * (1.0 - A["revet"])
    xy = edge.xy[:, None, :] + t[..., None] * edge.normal[:, None, :]
    pos = np.concatenate([xy, z[..., None]], axis=-1)
    return pos, s, t


# --------------------------------------------------------------------------------- masks

def _masks(strip, pos, seed, rock_extra=None):
    """G surf, B wet, A rock for points (N, 3) in metres; the row runup/splash for each point
    come from the nearest row."""
    z = pos[:, 2]
    rows = strip._row_of(pos)
    runup = strip.runup[rows]
    splash = strip.splash[rows]
    n = Noise(seed + 90).fbm2(pos[:, 0] / 6.0, pos[:, 1] / 6.0, 1.0, 3)
    band = strip.tide / 2.0 + runup
    surf = np.exp(-((z - strip.sea) / np.maximum(band, 0.2)) ** 2) * np.clip(0.8 + 0.35 * n, 0.0, 1.0)
    high = strip.sea + strip.tide / 2.0
    wet = 1.0 - smoothstep(high, high + np.maximum(splash, 0.2), z + 0.3 * n)
    rock = np.zeros_like(z) if rock_extra is None else rock_extra
    return surf, wet, rock


def _ground_masks(strip, pos, normals, seed):
    rows, cols = strip.t.shape
    flat = pos.reshape(-1, 3)
    surf, wet, _ = _masks(strip, flat, seed)
    slope = np.degrees(np.arccos(np.clip(normals.reshape(-1, 3)[:, 2], -1.0, 1.0)))
    rock = np.maximum(strip.attrs["rock"].reshape(-1), smoothstep(40.0, 55.0, slope) * smoothstep(0.05, 0.3, strip.attrs["rock"].reshape(-1) + 0.15))
    return surf, wet, np.clip(rock, 0.0, 1.0)


# --------------------------------------------------------------------------------- extras

def _frame_at(strip, i):
    e = strip.edge
    n3 = np.array([e.normal[i, 0], e.normal[i, 1], 0.0])
    t3 = np.array([e.tangent[i, 0], e.tangent[i, 1], 0.0])
    return e.xy[i], t3, n3


def _rows_of_kind(strip, kinds, threshold=0.5):
    w = np.zeros(len(strip.edge.xy))
    for j, (kind, _) in enumerate(strip.segs):
        if kind in kinds:
            w += strip.weights[:, j]
    return w > threshold, w


def _revetment_extras(strip, seed):
    """Dressed blocks in staggered courses on the armoured slope, timber piles and a waling."""
    out = []
    j_rev = [j for j, (kind, _) in enumerate(strip.segs) if kind == "revetment"]
    if not j_rev:
        return out
    rng = np.random.default_rng(seed + 101)
    edge = strip.edge
    for j in j_rev:
        p = strip.segs[j][1]
        # Rows whose blended cross-section still has an armoured slope (the blocks follow it
        # through the blends at the segment's ends).
        rows = np.nonzero((strip.attrs["revet"].max(axis=1) > 0.5) & (strip.weights[:, j] > 0.2))[0]
        if len(rows) < 2:
            continue
        runs = np.split(rows, np.nonzero(np.diff(rows) > 1)[0] + 1)
        bl, bh, bt = (float(v) / 100.0 for v in p["block_cm"])
        gap = float(p["block_gap_cm"]) / 100.0
        templates = {}
        for scale in (0.8, 1.0, 1.25):
            rect = pm.rounded_rect((bl * scale - gap), (bh - gap), 0.0).points
            blk = pm.extrude(rect, bt, bevel=min(0.05, bt * 0.2), bevel_segments=1, slot=p["rock"], crease_deg=40.0)
            blk.translate((0.0, 0.0, -bt))
            templates[scale] = blk
        slopes = {}

        def slope_of(i):
            """The armoured part of row i as (arc length, t, z) along it, top to toe."""
            if i not in slopes:
                idx = np.nonzero(strip.attrs["revet"][i] > 0.5)[0]
                tt, zz = strip.t[i, idx], strip.z[i, idx]
                arc = np.concatenate([[0.0], np.cumsum(np.hypot(np.diff(tt), np.diff(zz)))])
                slopes[i] = (arc, tt, zz)
            return slopes[i]
        waling_paths = []
        for run in runs:
            s0, s1 = edge.s[run[0]], edge.s[run[-1]]
            prof = strip.profile(j, float(np.mean(edge.edge_z[run])))
            courses = int(max(slope_of(int(r))[0][-1] for r in run) / bh) + 1
            mats = {k: [] for k in templates}
            values = {k: [] for k in templates}
            for c in range(courses):
                d = (c + 0.5) * bh
                pos_s = s0 + (0.5 * bl if c % 2 else 0.0) * rng.uniform(0.6, 1.0)
                while pos_s < s1:
                    scale = float(rng.choice([0.8, 1.0, 1.0, 1.25]))
                    length = bl * scale
                    centre_s = pos_s + length / 2.0
                    pos_s += length
                    if centre_s > s1 - 0.2:
                        break
                    i = int(np.clip(np.searchsorted(edge.s, centre_s), 0, len(edge.s) - 1))
                    arc, tt, zz = slope_of(i)
                    if len(arc) < 2 or d + bh * 0.5 > arc[-1] + 0.05:
                        continue
                    tc, zc = float(np.interp(d, arc, tt)), float(np.interp(d, arc, zz))
                    k0 = int(np.clip(np.searchsorted(arc, d), 1, len(arc) - 1))
                    down = np.array([tt[k0] - tt[k0 - 1], zz[k0] - zz[k0 - 1]])
                    down /= max(np.linalg.norm(down), 1e-9)
                    _, tan, nrm = _frame_at(strip, i)
                    xy = edge.xy[i] + edge.tangent[i] * (centre_s - edge.s[i])
                    ydir = nrm * down[0] + np.array([0.0, 0.0, down[1]])
                    zdir = np.cross(tan, ydir)
                    if zdir[2] < 0:
                        zdir = -zdir
                        tan = -tan
                    jitter = rng.normal(0.0, 0.012)
                    rot = np.stack([tan, ydir, zdir], axis=1) @ ap.rot("x", np.degrees(rng.normal(0.0, 0.01))) \
                        @ ap.rot("y", np.degrees(rng.normal(0.0, 0.012)))
                    centre = np.array([xy[0], xy[1], 0.0]) + nrm * tc + np.array([0.0, 0.0, zc])
                    centre = centre + zdir * (bt * 0.45 + jitter)
                    mats[scale].append(ap.matrix(centre, rot))
                    values[scale].append(rng.random())
            for scale, ms in mats.items():
                if ms:
                    inst = ap.instance(templates[scale], np.stack(ms))
                    inst.colors[:, 2] = np.repeat(values[scale], templates[scale].n_vertices)
                    out.append(("blocks", inst))
            # Breakwater piles and the waling between them.
            spacing = float(p["pile_spacing_m"])
            radius = float(p["pile_diameter_cm"]) / 200.0
            high = strip.sea + strip.tide / 2.0
            top = high + float(p["pile_top_cm"]) / 100.0
            tp = prof.meta["pile_t"]
            zg = float(np.interp(tp, prof.t, prof.z))
            prev = None
            for ps in np.arange(s0 + spacing / 2.0, s1, spacing):
                i = int(np.clip(np.searchsorted(edge.s, ps), 0, len(edge.s) - 1))
                xy = edge.xy[i] + edge.tangent[i] * (ps - edge.s[i])
                nrm = np.array([edge.normal[i, 0], edge.normal[i, 1], 0.0])
                base = np.array([xy[0], xy[1], zg - 1.5]) + nrm * tp
                h = top + rng.normal(0.0, 0.12) - base[2]
                r = radius * rng.uniform(0.85, 1.12)
                prof_r = [[0.0, 0.0], [r, 0.0], [r * 1.02, h * 0.3], [r * 0.97, h * 0.75], [r * 0.95, h - r * 0.6],
                          [r * 0.6, h - r * 0.15], [r * 0.15, h], [0.0, h]]
                pile = pm.lathe(prof_r, 10, slot=p["pile"], crease_deg=60.0)
                lean = ap.rot("x", rng.normal(0.0, 1.4)) @ ap.rot("y", rng.normal(0.0, 1.4))
                pile.transform(ap.matrix(base, lean))
                pile.colors[:, 2] = rng.random()
                out.append(("piles", pile))
                anchor = base + np.array([0.0, 0.0, h - 0.45]) - nrm * (r + 0.1)
                if prev is not None and np.linalg.norm(anchor - prev) < spacing * 1.6:
                    waling_paths.append(np.stack([prev, anchor]))
                prev = anchor
        if waling_paths:
            paths = np.stack([ap.resample(w, 2) for w in waling_paths])
            beam = ap.sweep(paths, ap.rect_profile(0.18, 0.24, 0.02), slot=p["waling"], flat=True)
            out.append(("piles", beam))
    return out


def _mangrove_extras(strip, seed):
    """Prop-root tangles: a trunk stub with roots arching out to the mud; one socket per trunk."""
    out, sockets = [], []
    j_m = [j for j, (kind, _) in enumerate(strip.segs) if kind == "mangrove"]
    rng = np.random.default_rng(seed + 111)
    edge = strip.edge
    for j in j_m:
        p = strip.segs[j][1]
        rows = np.nonzero(strip.weights[:, j] > 0.6)[0]
        if len(rows) < 2:
            continue
        spacing = float(p["tree_spacing_m"])
        paths, scales, trunks = [], [], []
        for ps in np.arange(edge.s[rows[0]] + rng.uniform(0, spacing), edge.s[rows[-1]], spacing):
            ps = ps + rng.uniform(-0.35, 0.35) * spacing
            i = int(np.clip(np.searchsorted(edge.s, ps), 0, len(edge.s) - 1))
            if strip.weights[i, j] < 0.6:
                continue
            prof = strip.profile(j, float(edge.edge_z[i]))
            f0, f1 = prof.meta["flat_t"]
            for _tree in range(int(rng.integers(1, 4))):
                tp = rng.uniform(f0 + 1.0, f0 + 0.7 * (f1 - f0))
                zg = float(np.interp(tp, prof.t, prof.z))
                xy = edge.xy[i] + edge.normal[i] * tp + edge.tangent[i] * rng.uniform(-1.5, 1.5)
                base = np.array([xy[0], xy[1], zg])
                _mangrove_tree(base, p, rng, trunks, sockets, paths, scales)
        if paths:
            pp = np.stack(paths)
            sc = np.asarray(scales)[:, None] * np.linspace(1.0, 0.65, pp.shape[1])[None, :]
            roots = ap.tubes(pp, 0.06, 6, slot=p["roots"], scale=sc)
            out.append(("roots", roots))
            out += [("roots", t) for t in trunks]
    return out, sockets


def _mangrove_tree(base, p, rng, trunks, sockets, paths, scales):
    """One trunk stub with 16-26 prop roots arching out to the mud, and a canopy socket."""
    height = rng.uniform(2.2, 3.2)
    r0 = rng.uniform(0.13, 0.2)
    trunk = pm.lathe([[0.0, -0.3], [r0 * 1.1, -0.3], [r0, 0.8], [r0 * 0.85, height * 0.8], [r0 * 0.6, height],
                      [0.0, height + 0.05]], 9, slot=p["roots"], crease_deg=70.0)
    trunk.transform(ap.matrix(base, ap.rot("x", rng.normal(0, 3.0)) @ ap.rot("y", rng.normal(0, 3.0))))
    trunks.append(trunk)
    sockets.append({"name": f"Canopy_{len(sockets):03d}", "position_cm": (base * 100.0 + [0, 0, height * 100.0]).round(2).tolist(),
                    "rotation_deg": [0.0, float(rng.uniform(0, 360)), 0.0], "tag": "mangrove_canopy"})
    for k in range(int(rng.integers(16, 26))):
        a = 2 * math.pi * k / 20.0 + rng.uniform(-0.25, 0.25)
        d = np.array([math.cos(a), math.sin(a), 0.0])
        h0 = rng.uniform(0.35, 2.1)
        reach = rng.uniform(0.9, 2.8) * (0.55 + 0.45 * h0 / 2.1)
        start = base + np.array([0, 0, h0]) + d * r0 * 0.8
        end = base + d * reach + np.array([0, 0, -0.25])
        apex = start + d * reach * 0.35 + np.array([0, 0, 0.18 + 0.1 * h0])
        mid = start + d * reach * 0.75 + np.array([0, 0, -0.2 * h0])
        ctrl = np.stack([start, apex, mid, end])
        ctrl[:, :2] += rng.normal(0, 0.06, (4, 2))
        paths.append(pm.catmull_rom(ctrl, 4))
        scales.append(rng.uniform(0.8, 1.2))


def _reed_extras(strip, seed):
    """Reed clumps on the marsh's seaward band, thinned by patchy noise."""
    out = []
    j_r = [j for j, (kind, _) in enumerate(strip.segs) if kind == "reed"]
    rng = np.random.default_rng(seed + 121)
    edge = strip.edge
    patch = Noise(seed + 122)
    for j in j_r:
        p = strip.segs[j][1]
        rows = np.nonzero(strip.weights[:, j] > 0.6)[0]
        if len(rows) < 2:
            continue
        spacing = float(p["clump_spacing_m"])
        paths, scales = [], []
        for ps in np.arange(edge.s[rows[0]], edge.s[rows[-1]], spacing):
            i = int(np.clip(np.searchsorted(edge.s, ps), 0, len(edge.s) - 1))
            if strip.weights[i, j] < 0.6:
                continue
            prof = strip.profile(j, float(edge.edge_z[i]))
            f0, f1 = prof.meta["flat_t"]
            band = float(p.get("band_m", 60.0))
            for tp in np.arange(max(f0 + 1.0, f1 - band), f1 + 1.0, spacing):
                tq = tp + rng.uniform(-0.4, 0.4) * spacing
                sq = ps + rng.uniform(-0.4, 0.4) * spacing
                xy = edge.xy[i] + edge.tangent[i] * (sq - edge.s[i]) + edge.normal[i] * tq
                if patch.fbm2(np.array([xy[0] / 11.0]), np.array([xy[1] / 11.0]), 1.0, 3)[0] < -0.05:
                    continue
                zg = float(np.interp(tq, prof.t, prof.z))
                for _ in range(int(rng.integers(9, 17))):
                    off = rng.normal(0, 0.16, 2)
                    base = np.array([xy[0] + off[0], xy[1] + off[1], zg - 0.1])
                    height = rng.uniform(1.3, 2.4)
                    lean = np.array([off[0], off[1], 0.0]) * 0.9 + rng.normal(0, 0.06, 3) * [1, 1, 0]
                    pts = [base + lean * (f ** 1.6) * height + np.array([0, 0, f * height]) for f in (0.0, 0.35, 0.7, 0.92, 1.0)]
                    paths.append(np.stack(pts))
                    scales.append(rng.uniform(0.8, 1.25))
        if paths:
            pp = np.stack(paths)
            sc = np.asarray(scales)[:, None] * np.array([1.0, 0.85, 0.6, 1.9, 0.3])[None, :]
            out.append(("reeds", ap.tubes(pp, 0.009, 3, slot=p["reeds"], scale=sc)))
    return out


# ---------------------------------------------------------------------------------- stacks

def _hex_columns(height, radius, sink, column, seed, slot, target):
    """Columnar basalt stack: hexagonal columns on a lattice inside a lobed outline, each with its
    own height (stepped, broken tops), cross-joints and weathering."""
    from .. import mesher, sdf
    rng = np.random.default_rng(seed)
    a = column / 2.0                                    # inradius of a column
    lobes = Noise(seed + 1)
    tops = Noise(seed + 2)
    weather = Noise(seed + 3)
    lean = rng.normal(0.0, 0.03, 2)
    tilt_dir = rng.uniform(0.0, 2.0 * math.pi)
    sq3 = math.sqrt(3.0)

    def cell_centre(x, y):
        # Pointy-top hex lattice of inradius a: axial coordinates, cube rounding.
        size = a * 2.0 / sq3
        q = (sq3 / 3.0 * x - 1.0 / 3.0 * y) / size
        r = (2.0 / 3.0 * y) / size
        cx, cz = q, r
        cy = -cx - cz
        rx, ry, rz = np.round(cx), np.round(cy), np.round(cz)
        dx, dy, dz = np.abs(rx - cx), np.abs(ry - cy), np.abs(rz - cz)
        fix_x = (dx > dy) & (dx > dz)
        fix_y = ~fix_x & (dy > dz)
        rx = np.where(fix_x, -ry - rz, rx)
        ry = np.where(fix_y, -rx - rz, ry)
        rz = np.where(~fix_x & ~fix_y, -rx - ry, rz)
        ccx = size * (sq3 * rx + sq3 / 2.0 * rz)
        ccy = size * (1.5 * rz)
        return ccx, ccy, rx, rz

    def field(p):
        z = p[:, 2]
        x = p[:, 0] - lean[0] * z
        y = p[:, 1] - lean[1] * z
        ccx, ccy, qi, ri = cell_centre(x, y)
        lx, ly = x - ccx, y - ccy
        hexd = np.maximum(np.abs(ly), np.abs(lx * sq3 / 2.0) + np.abs(ly) / 2.0)   # pointy-top hex metric
        rho = np.hypot(ccx, ccy)
        theta = np.arctan2(ccy, ccx)
        outline = radius * 1.35 * (1.0 + 0.25 * lobes.fbm2(np.cos(theta) * 1.3, np.sin(theta) * 1.3, 1.0, 3))
        inside = rho < outline
        key = qi * 131.0 + ri * 7.0
        # Columns break off in groups: a dome leaning to one side, stepped by group noise.
        rel = rho / np.maximum(outline, 1e-6)
        side_drop = 0.2 * (1.0 + np.cos(theta - tilt_dir)) * rel
        dome = 1.0 - 0.62 * rel ** 1.6 - side_drop
        group = np.round(2.5 * tops.fbm2(ccx / (column * 3.5), ccy / (column * 3.5), 1.0, 2)) * column * 0.9
        top = height * dome + group + 0.35 * column * _hash(key, seed)
        # Broken tops: each column's top tilts a little.
        tilt = 0.12 * (_hash(key + 3.0, seed) * lx + _hash(key + 5.0, seed) * ly)
        side = hexd - a * 0.985
        cap = z - (top + tilt)
        d = np.maximum(side, cap)
        d = np.where(inside, d, np.maximum(rho - outline, 0.0) + a * 0.5)
        # Cross-joints: shallow grooves every 0.7-1.3 m up each column.
        drum = 0.7 + 0.6 * (0.5 + 0.5 * _hash(key + 9.0, seed))
        f = (z / drum + 0.5 * _hash(key + 11.0, seed)) % 1.0
        groove = 0.04 * (1.0 - smoothstep(0.0, 0.08, np.minimum(f, 1.0 - f))) * smoothstep(-0.05, 0.0, side)
        return np.maximum(d + groove, -z - sink)
    r_out = radius * 1.85 + column
    shape = sdf.SDF(field, (np.array([-r_out, -r_out, -sink]), np.array([r_out, r_out, height * 1.05])))
    shape = shape.displace(lambda p: 0.015 * weather.fbm3(p, 1.0 / 0.4, 3), 0.03)
    lo, hi = shape.bounds
    voxel = max(0.75 * mesher.voxel_for_triangles(shape, target, (lo, hi)), float(np.max(hi - lo)) / 390.0, column / 6.5)
    mesh = mesher.mesh_sdf(shape, voxel, (lo, hi), slot=slot, max_cells=400)
    geometric = mesh.copy().compute_normals(180.0)
    if np.array_equal(geometric.faces, mesh.faces):
        agree = np.einsum("ij,ij->i", mesh.normals, geometric.normals)
        mesh.normals = np.where((agree < 0.5)[:, None], geometric.normals, mesh.normals)
    ao = sdf.ambient_occlusion(shape, mesh.positions, mesh.normals, column * 1.2, steps=4, strength=1.1)
    mesh.colors[:, 0] = ao
    return mesh


def _stack_list(strip, params, seed):
    """Explicit stacks plus those the sea_stacks segments place along themselves."""
    items = []
    for entry in params.get("stacks") or []:
        items.append(dict(entry))
    rng = np.random.default_rng(seed + 131)
    edge = strip.edge
    for j, (kind, p) in enumerate(strip.segs):
        if kind != "sea_stacks":
            continue
        rows = np.nonzero(strip.weights[:, j] > 0.5)[0]
        if not len(rows):
            continue
        s0, s1 = edge.s[rows[0]], edge.s[rows[-1]]
        count = int(p["count"])
        for k in range(count):
            at = s0 + (s1 - s0) * (k + 0.5 + rng.uniform(-0.3, 0.3)) / count
            items.append({"at_m": at, "offset_m": rng.uniform(*p["offset_m"]), "height_m": rng.uniform(*p["height_m"]),
                          "radius_m": rng.uniform(*p["radius_m"]), "kind": p.get("stack_kind", "columns"),
                          "slot": p["rock"], "bed_m": p.get("bed_m", 3.0),
                          "target_triangles": int(p.get("stack_triangles", 160000))})
    return items


def _stack_assets(spec, strip, params, seed, log):
    from . import panorama
    assets = []
    edge = strip.edge
    for k, item in enumerate(_stack_list(strip, params, seed)):
        at = float(item["at_m"])
        i = int(np.clip(np.searchsorted(edge.s, at), 0, len(edge.s) - 1))
        off = float(item["offset_m"])
        xy = edge.xy[i] + edge.tangent[i] * (at - edge.s[i]) + edge.normal[i] * off
        ground = strip.ground_z(at, off)
        height = float(item["height_m"]) + strip.sea - ground
        radius = float(item.get("radius_m", 4.0))
        slot = item.get("slot") or strip.segs[int(strip.dominant[i])][1]["rock"]
        kind = item.get("kind", "columns")
        sink = 2.5
        if kind == "columns":
            mesh = _hex_columns(height, radius, sink, float(item.get("column_m", 1.1)), seed + 140 + k, slot,
                                int(item.get("target_triangles", 160000)))
            mesh.translate((0.0, 0.0, 0.0))
            mesh.positions *= 100.0
        elif kind == "bedded":
            fake = {"name": f"Stack{k:02d}", "bed_m": float(item.get("bed_m", 3.0)), "setback": float(item.get("setback", 0.2)), "base_z_m": 0.0,
                    "sink_m": sink, "slot": slot, "target_triangles": int(item.get("target_triangles", 160000)),
                    "items": [{"bearing_deg": 0.0, "distance_km": 0.0, "height_m": height, "radius_m": radius}]}
            mesh = panorama._stack_assets(spec, fake, 0.0)[0].mesh
        else:
            raise ValueError(f"coastline: stack kind must be 'columns' or 'bedded', not '{kind}'")
        mesh.translate((xy[0] * 100.0, xy[1] * 100.0, ground * 100.0))
        surf, wet, _ = _masks(strip, mesh.positions / 100.0, seed)
        mesh.colors = np.clip(np.stack([mesh.colors[:, 0], surf, wet, np.ones(mesh.n_vertices)], 1), 0.0, 1.0)
        name = f"{spec.name}_Stack_{k:02d}"
        assets.append(Asset(name, mesh, nanite=bool(params["nanite"]), collision="simple", pivot="world", preview=False,
                            extras={"kind": "sea_stack", "stack_kind": kind, "height_above_sea_m": round(float(item["height_m"]), 2),
                                    "at_m": round(at, 2), "offset_m": round(off, 2),
                                    "channels": {"R": "ao", "G": "surf", "B": "wet", "A": "rock"}}))
        log(f"  stack {k}: {kind}, {item['height_m']:.1f} m above the sea, {mesh.n_faces:,} tris")
    return assets


# ------------------------------------------------------------------------------- assembly

def _grid_normals(pos, closed):
    if closed:
        d_row = np.roll(pos, -1, axis=0) - np.roll(pos, 1, axis=0)
    else:
        d_row = np.gradient(pos, axis=0)
    d_col = np.gradient(pos, axis=1)
    n = np.cross(d_col, d_row)
    return n / np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-12)


def _ao(meshes, others, radius, steps=4):
    """Vertex AO for several meshes against all of them (and other occluders), from distances to
    a point cloud of vertices and face centres sampled along each normal."""
    clouds = []
    for m in list(meshes) + list(others):
        if m.n_faces:
            clouds.append(m.positions)
            clouds.append(m.positions[m.faces].mean(axis=1))
    pts = np.concatenate(clouds)
    if len(pts) > 3_000_000:
        pts = pts[np.random.default_rng(5).choice(len(pts), 3_000_000, replace=False)]
    tree = cKDTree(pts)
    for m in meshes:
        n = m.normals / np.maximum(np.linalg.norm(m.normals, axis=1, keepdims=True), 1e-12)
        occ = np.zeros(m.n_vertices)
        total = 0.0
        for i in range(1, steps + 1):
            h = radius * i / steps
            dist, _ = tree.query(m.positions + n * h, k=1, workers=-1)
            w = 1.0 / i
            occ += w * np.clip((h - dist) / h, 0.0, 1.0)
            total += w
        m.colors[:, 0] = np.clip(1.0 - 1.1 * occ / total, 0.0, 1.0)


def _strip_skirt(mesh, border, depth, interior, slot):
    """A vertical skirt of `depth` cm under a run of border vertices, facing away from interior."""
    border = [b for b in border if b is not None]
    if len(border) < 2 or depth <= 0:
        return None
    border = np.asarray(border)
    top = mesh.positions[border]
    n = len(border)
    pos = np.concatenate([top, top - np.array([0.0, 0.0, depth])])
    i = np.arange(n - 1)
    faces = np.concatenate([np.stack([i, n + i, i + 1], 1), np.stack([i + 1, n + i, n + i + 1], 1)])
    fn = np.cross(pos[faces[:, 1]] - pos[faces[:, 0]], pos[faces[:, 2]] - pos[faces[:, 0]])
    away = pos[faces].mean(axis=1)[:, :2] - np.asarray(interior)[:2]
    if np.sum(fn[:, :2] * away) < 0:
        faces = faces[:, ::-1]
        fn = -fn
    vn = np.zeros_like(pos)
    for k in range(3):
        np.add.at(vn, faces[:, k], fn)
    vn[:, 2] = 0.0
    vn /= np.maximum(np.linalg.norm(vn, axis=1, keepdims=True), 1e-12)
    uvs = np.concatenate([mesh.uvs[border], mesh.uvs[border] + np.array([0.0, depth])])
    cols = np.concatenate([mesh.colors[border], mesh.colors[border]])
    return Mesh(pos, faces, vn, uvs, cols, slot=slot).remove_degenerate(1e-9)


def _face_s(strip, mesh):
    """Along-shore distance (m) of every face of a mesh (cm), from its centroid."""
    centroids = mesh.positions[mesh.faces].mean(axis=1) / 100.0
    return strip.edge.s[strip._row_of(centroids)]


def build_coastline(spec, params, log=print):
    t0 = time.time()
    seed = spec.seed
    strip = Strip(params, seed, log)
    pos_m, s_grid, _ = _detail(strip, seed)
    rows, cols = strip.t.shape
    closed = strip.edge.closed
    normals = _grid_normals(pos_m, closed)
    if normals[..., 2].mean() < 0:
        normals = -normals
    if closed:
        # Close the ring: one more row equal to the first.
        pos_m = np.concatenate([pos_m, pos_m[:1]], axis=0)
        normals = np.concatenate([normals, normals[:1]], axis=0)
        s_grid = np.concatenate([s_grid, np.full((1, cols), strip.edge.length)], axis=0)
    grid_rows = len(pos_m)
    arc = np.concatenate([np.zeros((grid_rows, 1)), np.cumsum(np.linalg.norm(np.diff(pos_m, axis=1), axis=-1), axis=1)], axis=1)
    uvs = np.stack([s_grid * 100.0, -arc * 100.0], axis=-1).reshape(-1, 2)
    surf, wet, rock = _ground_masks(strip, pos_m[:rows], normals[:rows], seed)
    colors = np.ones((grid_rows, cols, 4))
    colors[:rows, :, 1] = surf.reshape(rows, cols)
    colors[:rows, :, 2] = wet.reshape(rows, cols)
    colors[:rows, :, 3] = rock.reshape(rows, cols)
    if closed:
        colors[rows] = colors[0]
    pos_cm = pos_m.reshape(-1, 3) * 100.0
    nrm = normals.reshape(-1, 3)
    faces = pm._grid_faces(grid_rows, cols)
    fn = np.cross(pos_cm[faces[:, 1]] - pos_cm[faces[:, 0]], pos_cm[faces[:, 2]] - pos_cm[faces[:, 0]])
    if np.sum(fn[:, 2]) < 0:
        faces = faces[:, ::-1]
    face_row = np.minimum(faces.min(axis=1) // cols, rows - 1)
    seg_of_face = strip.dominant[face_row]
    names = []
    for _, p in strip.segs:
        for fam in (p["rock"], p["sediment"], p.get("top") or p["sediment"]):
            if fam not in names:
                names.append(fam)
    rock_idx = np.array([names.index(p["rock"]) for _, p in strip.segs])
    sed_idx = np.array([names.index(p["sediment"]) for _, p in strip.segs])
    top_idx = np.array([names.index(p.get("top") or p["sediment"]) for _, p in strip.segs])
    rock_face = colors.reshape(-1, 4)[faces, 3].mean(axis=1) > 0.5
    top_attr = np.concatenate([strip.attrs["top"], strip.attrs["top"][:1]]) if closed else strip.attrs["top"]
    top_face = top_attr.reshape(-1)[faces].mean(axis=1) > 0.5
    face_slots = np.where(rock_face, rock_idx[seg_of_face], np.where(top_face, top_idx[seg_of_face], sed_idx[seg_of_face]))
    ground = Mesh(pos_cm, faces, nrm, uvs, colors.reshape(-1, 4), face_slots, names)
    # Dressing: revetment blocks and piles, mangrove roots, reeds (built in metres).
    rock_families = {p["rock"] for _, p in strip.segs}
    dressing = _revetment_extras(strip, seed)
    mangroves, sockets = _mangrove_extras(strip, seed)
    dressing += mangroves
    dressing += _reed_extras(strip, seed)
    extra_meshes = []
    for _, m in dressing:
        m.positions = m.positions * 100.0
        m.uvs = m.uvs * 100.0
        su, we, _ = _masks(strip, m.positions / 100.0, seed)
        m.colors[:, 1] = su
        m.colors[:, 2] = we
        m.colors[:, 3] = 1.0 if m.slot_names[0] in rock_families else 0.0
        extra_meshes.append(m)
    stacks = _stack_assets(spec, strip, params, seed, log)
    _ao([ground] + extra_meshes, [a.mesh for a in stacks], float(params["ao_m"]) * 100.0)
    # Sectors along the shore: they share their boundary rows, so nothing opens between them.
    count = max(1, int(round(strip.edge.length / float(params["sector_m"]))))
    bounds = np.linspace(0.0, strip.edge.length, count + 1)
    row_s = np.concatenate([strip.edge.s, [strip.edge.length]]) if closed else strip.edge.s
    extra_sector = [np.clip(np.searchsorted(bounds, _face_s(strip, m), side="right") - 1, 0, count - 1) for m in extra_meshes]
    skirt = float(params["skirt_m"]) * 100.0
    assets = []
    for k in range(count):
        r0 = int(np.searchsorted(row_s, bounds[k] - 1e-9))
        r1 = grid_rows - 1 if k == count - 1 else int(np.searchsorted(row_s, bounds[k + 1] - 1e-9))
        r1 = max(r1, r0 + 1)
        mask = (face_row >= r0) & (face_row < r1)
        part = Mesh(pos_cm, faces[mask], nrm, uvs, ground.colors, face_slots[mask], names)
        part.remove_degenerate(1e-8).remove_unused()
        pieces = [part]
        if skirt > 0:
            centre = part.positions.mean(axis=0)
            seaward = [_index_in(part, pos_cm[r * cols + cols - 1]) for r in range(r0, r1 + 1)]
            pieces.append(_strip_skirt(part, seaward, skirt, centre, names[int(sed_idx[strip.dominant[min(r0, rows - 1)]])]))
            if params.get("end_skirts", True) and not closed:
                ends = ([r0] if k == 0 else []) + ([r1] if k == count - 1 else [])
                for r in ends:
                    border = [_index_in(part, pos_cm[r * cols + c]) for c in range(1, cols)]
                    pieces.append(_strip_skirt(part, border, skirt, centre, names[int(rock_idx[strip.dominant[min(r, rows - 1)]])]))
        for m, sec in zip(extra_meshes, extra_sector):
            sel = sec == k
            if sel.any():
                pieces.append(m.subset(sel))
        mesh = _compact_slots(merge([pc for pc in pieces if pc is not None]))
        s_lo, s_hi = bounds[k], bounds[k + 1]
        sec_sockets = []
        for sock in sockets:
            sv = float(strip.edge.s[strip._row_of(np.asarray(sock["position_cm"]).reshape(1, 3) / 100.0)[0]])
            if s_lo <= sv < s_hi or (k == count - 1 and sv >= s_hi):
                sec_sockets.append(sock)
        info = {"kind": "coastline_sector", "s_m": [round(float(s_lo), 2), round(float(s_hi), 2)],
                "sea_level_cm": float(params["sea_level_cm"]), "tide_range_cm": float(params["tide_range_cm"]),
                "seabed_cm": float(params["seabed_cm"]),
                "profiles": sorted({strip.segs[int(j)][0] for j in strip.dominant[min(r0, rows - 1):min(r1, rows - 1) + 1]}),
                "channels": {"R": "ao", "G": "surf", "B": "wet", "A": "rock"}}
        if k == 0:
            info["edge"] = {"polyline_cm": [[round(float(v), 3) for v in q] for q in np.asarray(params["polyline"], float)],
                            "edge_height_cm": params["edge_height_cm"], "closed": closed,
                            "sea_side": params.get("sea_side", "left")}
        assets.append(Asset(f"{spec.name}_{k:02d}", mesh, nanite=bool(params["nanite"]), collision=params["collision"],
                            pivot="world", full_precision_uvs=True, preview=False, extras=info, sockets=sec_sockets))
    assets += stacks
    log(f"  coastline: {strip.edge.length:.0f} m of edge, {rows}x{cols} grid, {len(assets)} assets, "
        f"{sum(a.mesh.n_faces for a in assets):,} triangles, {time.time() - t0:.1f}s")
    return assets


def _compact_slots(mesh):
    """Drop slot names no face uses (sectors share the coast's slot list)."""
    used = np.unique(mesh.face_slots)
    if len(used) == len(mesh.slot_names):
        return mesh
    remap = np.full(len(mesh.slot_names), -1, np.int32)
    remap[used] = np.arange(len(used))
    mesh.face_slots = remap[mesh.face_slots]
    mesh.slot_names = [mesh.slot_names[i] for i in used]
    return mesh


def _index_in(mesh, point):
    if not hasattr(mesh, "_lookup"):
        mesh._lookup = cKDTree(mesh.positions)
    d, i = mesh._lookup.query(point)
    return int(i) if d < 1e-6 else None


# --------------------------------------------------------------------------------- preview

def _continent(spec, params):
    if params.get("continent"):
        return str(params["continent"])
    parts = Path(spec.path or "").parts
    if "kingdoms" in parts:
        i = parts.index("kingdoms")
        if i + 1 < len(parts) - 1:
            return parts[i + 1]
    return None


def _water_plane(lo, hi, z_cm, margin_cm):
    x0, y0 = lo[0] - margin_cm, lo[1] - margin_cm
    x1, y1 = hi[0] + margin_cm, hi[1] + margin_cm
    pos = np.array([[x0, y0, z_cm], [x1, y0, z_cm], [x1, y1, z_cm], [x0, y1, z_cm]])
    faces = np.array([[0, 1, 2], [0, 2, 3]])
    m = Mesh(pos, faces, np.tile([0.0, 0.0, 1.0], (4, 1)), slot=WATER_SLOT)
    m.colors[:, 0] = 1.0
    return m


def preview_coastline(spec, params, assets, out_dir):
    """Oblique views with a flat water plane at sea level (sun shadows), close-ups of each
    segment, and a vertex-colour channel sheet; copies go to the kingdom review folder."""
    from PIL import Image, ImageDraw
    from .. import preview as pv
    from . import kingdom_palette as kp
    cfg = params["preview"]
    size, ss = int(cfg["size"]), int(cfg["ss"])
    folder = Path(out_dir) / (assets[0].kit or spec.kit)
    folder.mkdir(parents=True, exist_ok=True)
    coast = merge([a.mesh for a in assets])
    lo, hi = coast.bounds()
    sea_cm = float(params["sea_level_cm"])
    water = _water_plane(lo, hi, sea_cm, 20000.0)
    scene = merge([coast, water])
    colors = kp.slot_colors(scene.slot_names)
    colors[WATER_SLOT] = tuple(cfg.get("water", (0.022, 0.05, 0.058)))
    light = pv.Lighting.outdoor(float(cfg["sun_bearing_deg"]), float(cfg["sun_elevation_deg"]))
    light.key = (light.key[0], tuple(np.asarray(light.key[1]) * 0.72))
    light.sky = np.asarray(light.sky) * 1.15
    # Preview only: wet ground reads darker (B), so the tide line shows without a material.
    shaded = []
    for a in assets:
        m = a.mesh.copy()
        m.colors[:, 0] = m.colors[:, 0] * (1.0 - 0.45 * m.colors[:, 2] * (1.0 - m.colors[:, 3]))
        shaded.append(m)
    scene = merge(shaded + [water])
    shadow = pv.ShadowMap(scene, light.key[0], 4096)
    strip = Strip(params, spec.seed, log=lambda *_: None)
    edge = strip.edge
    sea_m = sea_cm / 100.0
    mid = len(edge.xy) // 2
    centre = np.array([edge.xy[mid, 0], edge.xy[mid, 1], sea_m])
    nrm = np.array([edge.normal[mid, 0], edge.normal[mid, 1], 0.0])
    tan = np.array([edge.tangent[mid, 0], edge.tangent[mid, 1], 0.0])
    span = max(edge.length, 60.0)
    fog = {"color": (0.62, 0.68, 0.74), "distance": span * 300.0, "max": 0.5}
    far = span * 0.6
    top = float(edge.edge_z.max()) - sea_m
    views = [("From the sea", centre + nrm * far + [0, 0, far * 0.1 + top * 0.5], centre + [0, 0, top * 0.35], 70.0)]
    start_xy = np.array([edge.xy[0, 0], edge.xy[0, 1], sea_m])
    views.append(("Along the shore", start_xy + nrm * 45.0 - tan * 25.0 + [0, 0, 14.0 + max(0.0, edge.edge_z[0] - sea_m)],
                  centre + nrm * 15.0, 60.0))
    bounds = edge.vertex_s if not edge.closed else edge.vertex_s + [edge.length]
    for j, (kind, _) in enumerate(strip.segs):
        if j + 1 >= len(bounds):
            break
        sm = 0.5 * (bounds[j] + bounds[j + 1])
        i = int(np.clip(np.searchsorted(edge.s, sm), 0, len(edge.s) - 1))
        rise = max(edge.edge_z[i] - sea_m, 2.0)
        c = np.array([edge.xy[i, 0], edge.xy[i, 1], sea_m])
        n_i = np.array([edge.normal[i, 0], edge.normal[i, 1], 0.0])
        t_i = np.array([edge.tangent[i, 0], edge.tangent[i, 1], 0.0])
        under = np.nonzero(strip.z[i] < sea_m - 0.3)[0]
        t_water = float(strip.t[i, under[0]]) if len(under) else float(strip.t[i, -1])
        if kind == "sea_stacks":
            cam_pos = c + n_i * (t_water + 95.0 + rise) + t_i * 30.0 + [0, 0, 6.0 + 0.5 * rise]
            target = c + n_i * (t_water * 0.6) + [0, 0, 0.35 * rise]
        else:
            cam_pos = c + n_i * (t_water + 18.0 + 0.9 * rise) + t_i * 16.0 + [0, 0, 2.5 + 0.45 * rise]
            target = c + n_i * (t_water * 0.45) + [0, 0, 0.4 * rise]
        views.append((f"{kind} close-up", cam_pos, target, 62.0))
    views = views[:8]
    w, h = size, size * 9 // 16
    tiles = []
    for label, cam_pos, target, fov in views:
        cam = pv.Camera(np.asarray(cam_pos) * 100.0, np.asarray(target) * 100.0, fov, near=10.0)
        img = Image.fromarray(pv.render(scene, cam, w, h, ss, lighting=light, shadows=shadow,
                                        background=((0.30, 0.40, 0.55), (0.62, 0.68, 0.74)), fog=fog, slot_colors=colors))
        ImageDraw.Draw(img).text((10, 8), label, fill=(20, 20, 30), font=pv._font(16))
        tiles.append(img)
    sheet = Image.new("RGB", (w * 2, h * ((len(tiles) + 1) // 2) + 30), (20, 21, 24))
    for i, tile in enumerate(tiles):
        sheet.paste(tile, ((i % 2) * w, 30 + (i // 2) * h))
    stats = coast.stats()
    ImageDraw.Draw(sheet).text((10, 7), f"{spec.name}   {len(assets)} assets   {stats['triangles']:,} tris   "
                               f"slots: {', '.join(coast.slot_names)}", fill=(235, 235, 235), font=pv._font(15))
    out = []
    path = folder / f"{spec.name}_views.png"
    pv.save_png(sheet, path)
    out.append(path)
    # Mask channels from the first close-up's camera.
    label, cam_pos, target, fov = views[2] if len(views) > 2 else views[0]
    cam = pv.Camera(np.asarray(cam_pos) * 100.0, np.asarray(target) * 100.0, fov, near=10.0)
    chan = Image.new("RGB", (w * 2, h * 2 + 30), (20, 21, 24))
    for k, name in enumerate(("R ambient occlusion", "G surf line", "B wet", "A bare rock")):
        tile = Image.fromarray(pv.render(coast, cam, w, h, 1, channel=k))
        ImageDraw.Draw(tile).text((10, 8), name, fill=(240, 200, 120), font=pv._font(16))
        chan.paste(tile, ((k % 2) * w, 30 + (k // 2) * h))
    ImageDraw.Draw(chan).text((10, 7), f"{spec.name} vertex colours ({label})", fill=(235, 235, 235), font=pv._font(15))
    path = folder / f"{spec.name}_channels.png"
    pv.save_png(chan, path)
    out.append(path)
    stacks = [a for a in assets if a.extras.get("kind") == "sea_stack"]
    if stacks:
        path = folder / f"{spec.name}_stacks.png"
        pv.save_png(kp.contact_sheet(merge([a.mesh for a in stacks[:3]]), f"{spec.name} stacks", 420, 2), path)
        out.append(path)
    continent = _continent(spec, params)
    if continent:
        dest = kp.kingdom_preview_dir(continent)
        dest.mkdir(parents=True, exist_ok=True)
        for p in list(out):
            target = dest / p.name
            target.write_bytes(p.read_bytes())
            out.append(target)
    return out


@generator("coastline", DEFAULTS, "site-space shore sectors from a playable-edge polyline: cliffs, beaches, revetments, "
           "mangrove and reed flats, sea stacks", preview=preview_coastline)
def build(spec, params):
    return build_coastline(spec, params)
