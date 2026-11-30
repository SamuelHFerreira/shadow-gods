"""kind "mountain_panorama": a true-distance ring of eroded mountain ranges around a centre.

Everything is a spec parameter. Heights are metres above sea level (ASL); `base_asl_m` is the
altitude of Unreal z = 0 (the Vale floor). Distances are kilometres from `center_m`.
Bearings are degrees from +X (north) towards +Y (east), clockwise seen from above.

How it is built:
1. A macro height field: concentric bands (each with a relief range, a character and
   per-bearing scales), a global bearing profile, valley gaps (wedges pulled down to a floor,
   meandering) and named features (spur, saddle, peak, escarpment) - see FEATURES below.
2. An erosion cascade over nested square grids (coarse and wide to fine and narrow, `levels`):
   each level starts from the coarser result plus the macro detail the coarser grid could not
   hold, fills depressions, cuts valleys by implicit stream-power incision, rounds hillslopes
   by diffusion where the band asks for it, relaxes slopes past the talus angle (with harder
   rock holding steeper faces), and re-asserts protected features (cliffs survive).
3. Vertex masks per level: R AO (horizon + cavity), G snow (snow line, aspect, slope, couloirs),
   B bare rock (steepness, crests, scree above the treeline), A forest (below the treeline, in
   stands and clearings). The material reads forest type from altitude.
4. Meshes: per band, a log-polar grid (quads subtend the same angle from the centre at every
   distance) split into sectors, heights sampled from the finest level covering the band plus
   fine detail, features re-applied at vertex resolution, Earth curvature applied
   (drop = d^2 / 2R), normals from the height function itself (so sectors meet without seams),
   and skirts on every edge. One mesh per sector, placed at the world origin (pivot "world").

FEATURES (all optional, in "features": [...], applied in order):
  INNER EDGE: {"radius_km", "height_asl_m", "rise_km", "pin_km"}: the terrain is pinned to
   height_asl_m along the inner circle (blending out over pin_km), so the game's own ground can
   meet it exactly; the innermost band has no skirt on that edge.
  {"type": "spur", "name", "bearing_deg", "distance_km", "summit_asl_m", "summit_radius_m",
   "length_km", "width_m", "face_m" (horizontal run of the sheer face), "drop_m" (face height),
   "axis_bearing_deg" (default: away from the centre), "fall_m" (how much the ridge descends
   behind), "clear_sky" (optional: {"eyes_m": [[x, y, z above base], ...], "margin_deg",
   "half_width_deg", "blend_deg", "soft_m"} keeps the ground behind the summit under the sight
   line from each eye, so whatever stands on the summit is seen against the sky)}  - a crag
   spur with a level summit and a sheer face towards the centre; its summit is exported as an
   anchor (manifest extras) so a castle can be placed on it.
  {"type": "saddle", "bearing_deg", "distance_km", "radius_km", "height_asl_m"} - lowers
   anything above height_asl_m nearby (a col in a range).
  {"type": "peak", "name", "bearing_deg", "distance_km", "height_asl_m", "radius_km",
   "faces" (3 = pyramidal horn)} - a dominant summit.
  {"type": "escarpment", "name", "points": [[bearing_deg, distance_km], ...] (the cliff edge),
   "plateau_side": "away" (default: the cliff faces the centre) | "left" | "right" (left/right
   in Unreal's numbers: rotating from +X towards +Y counts as left),
   "top_asl_m": [start, end], "height_m": [start, end] (cliff height), "plateau_km",
   "dip_m_per_km", "bed_m" (bed thickness), "setback_m" (step back per bed),
   "joint_m" (joint spacing along the edge), "talus" (apron height as a fraction of the cliff),
   "fade_km" (fade at both ends)} - a bedded limestone edge with ledges, joints and talus.
  {"type": "stacks", "name", "items": [{"bearing_deg", "distance_km", "height_m", "radius_m"}, ...],
   "bed_m", "setback" (0..1, how far beds step in and out), "base_z_m" (ground height of the
   stacks above base_asl_m), "sink_m", "slot", "target_triangles"} - free-standing bedded
   pinnacles (overhangs a heightfield can't hold), one SDF mesh each, in world space.
VALLEY GAPS: {"name", "bearing_deg", "width_deg" or "width_km", "r0_km", "r1_km",
   "floor_asl_m": [near, far], "depth" (0..1), "meander_deg", "shape": "v"|"u"|"terraced",
   "terraces", "terrace_m" (terraced: benches stepping up from the river)}.
  {"type": "island", "name", "bearing_deg", "distance_km", "radius_km", "height_asl_m",
   "shape": "rounded" (default) | "peak" | "mesa" | "caldera" | "ridge", "elongation" (>= 1, along
   "axis_bearing_deg"), "shelf_km" (underwater slope to the seabed), "beach_m" (height of the
   low coastal fringe), "wobble" (0..1 coast irregularity), "lagoon_asl_m" (caldera: the flooded
   floor)} - an island rising from the sea floor; the erosion cascade carves it like any land.
   Needs a "sea" block (its shore and seabed come from it).

SEA (optional "sea": {...}; absent or empty keeps the land-only behaviour bit for bit):
  "sea_level_asl_m"  the water surface (default 0).
  "seabed_asl_m"     open-water floor (default -40): sectors drop below the water to it.
  "open": [{"from_deg", "to_deg", "shore_km", "shelf_km", "taper_km", "shore_height_m",
            "blend_deg", "wobble_km"}, ...]   bearings where the horizon is water: beyond
           shore_km (wobbled by up to wobble_km into bays and headlands) the ground falls over
           shelf_km to the seabed; over taper_km before it the land eases down to shore_height_m
           above the sea (a few metres for beaches and flats, tens for cliffs). from > to wraps
           through north; [0, 360] is all round.
  "shore_m"          height band above the sea where fine detail is calmed (beaches stay smooth).
  "surf_m", "wet_m"  the surf band half-height and the wet band height (masks below).
  "shore_slot"       slot of faces at or below the shore band (default "Landform_Shore"); their
                     vertex colours follow the coastline kind: R AO, G surf line (foam), B wet,
                     A bare rock. Faces above keep "Landform" and its masks.
  "preview": {"center": "water" | "land", "water": [r, g, b], "layers": {"Grass": family, ...},
              "shore_family"}   preview-only colours (the water is a curved disc at sea level).
  The erosion uses the sea level as base level in sea mode: every node below it is a fixed
  outlet, so rivers drain to the coast; relief is measured from the sea, not the inner edge.
"""
import math
import time
from pathlib import Path

import numpy as np
from scipy import ndimage

from .. import terrain as T
from ..mesh import Mesh, smoothstep
from ..noise import Noise
from . import Asset, generator

CHARACTERS = {
    # incision K*dt, hillslope diffusion, talus and hard-rock angles, ridged share, peak sharpness,
    # flow-aligned gully depth and bed thickness on steep rock (m), and the extra slope (degrees)
    # forest and grass hold before rock shows (gentle country stays wooded on eroded slopes).
    "plain":      dict(k_dt=0.05, kappa=0.22, diffuse=30, talus=26.0, hard=30.0, ridged=0.0, power=1.0,
                       gully_m=3.0, bed_m=0.0, mask_bonus=12.0),
    "rounded":    dict(k_dt=0.08, kappa=0.2, diffuse=8, talus=28.0, hard=34.0, ridged=0.35, power=1.1,
                       gully_m=10.0, bed_m=0.0, mask_bonus=12.0),
    "alpine":     dict(k_dt=0.05, kappa=0.04, diffuse=2, talus=34.0, hard=46.0, ridged=0.85, power=1.3,
                       gully_m=60.0, bed_m=30.0, mask_bonus=0.0),
    "glacial":    dict(k_dt=0.05, kappa=0.08, diffuse=4, talus=33.0, hard=44.0, ridged=0.75, power=1.2,
                       gully_m=70.0, bed_m=40.0, mask_bonus=0.0),
    "silhouette": dict(k_dt=0.05, kappa=0.04, diffuse=2, talus=34.0, hard=48.0, ridged=0.9, power=1.4,
                       gully_m=60.0, bed_m=0.0, mask_bonus=0.0),
}

DEFAULTS = {
    "center_m": [0.0, 0.0],
    "base_asl_m": 350.0,
    "earth_radius_km": 6371.0,
    "curvature": True,
    "inner": {"radius_km": 1.5, "height_asl_m": 430.0, "rise_km": 1.0, "pin_km": 0.25},
    "bands": [
        {"name": "Foothills", "r0_km": 1.5, "r1_km": 5.0, "relief_asl_m": [500, 1050], "character": "rounded",
         "wavelength_km": 3.0, "sectors": 12, "quad_deg": 0.2, "detail_m": 6.0},
        {"name": "FrontRange", "r0_km": 5.0, "r1_km": 15.0, "relief_asl_m": [1000, 2600], "character": "alpine",
         "wavelength_km": 7.0, "sectors": 12, "quad_deg": 0.2, "detail_m": 22.0},
        {"name": "HighRange", "r0_km": 15.0, "r1_km": 38.0, "relief_asl_m": [1500, 3900], "character": "glacial",
         "wavelength_km": 12.0, "sectors": 8, "quad_deg": 0.25, "detail_m": 35.0},
        {"name": "Skyline", "r0_km": 38.0, "r1_km": 80.0, "relief_asl_m": [1400, 4500], "character": "silhouette",
         "wavelength_km": 18.0, "sectors": 6, "quad_deg": 0.3, "detail_m": 50.0},
    ],
    "band_blend": 0.18,          # band transition width (fraction of the band's log-width)
    "bearings": [],              # [[bearing_deg, scale], ...] scales relief above base_asl_m
    "valley_gaps": [],
    "features": [],
    "snow_line_asl_m": 2000.0,
    "permanent_snow_asl_m": 2700.0,
    "treeline_asl_m": 1800.0,
    "levels": [
        {"radius_km": 84.0, "cell_m": 160.0, "iterations": 140},
        {"radius_km": 40.0, "cell_m": 75.0, "iterations": 50},
        {"radius_km": 16.0, "cell_m": 30.0, "iterations": 40},
        {"radius_km": 6.5, "cell_m": 12.0, "iterations": 30},
    ],
    "quality": 1.0,              # scales every grid's resolution (0.5 = quick look)
    "erosion": {"strength": 1.0, "uplift_m": 12.0, "transfer_km": 2.5, "thermal_iterations": 40, "m": 0.5},
    "skirt_m": 80.0,
    "slot": "Landform",
    "preview": {"width": 1280, "height": 720, "ss": 2, "sun_bearing_deg": 245.0, "sun_elevation_deg": 20.0,
                "eye_m": 2.0, "views": [[0, 90], [90, 90], [180, 90], [270, 90]], "telephoto": [],
                "fog_km": 22.0, "map": True},
}


# --------------------------------------------------------------------------------- helpers

def _bearing(x, y):
    return np.degrees(np.arctan2(y, x)) % 360.0


def _angdiff(a, b):
    return (a - b + 180.0) % 360.0 - 180.0


def _bearing_profile(bearing, table):
    """Periodic smooth interpolation of [[bearing, value], ...]; 1 when empty."""
    if not table:
        return np.ones_like(bearing)
    pts = sorted((float(b) % 360.0, float(v)) for b, v in table)
    bs = np.array([p[0] for p in pts])
    vs = np.array([p[1] for p in pts])
    if len(bs) == 1:
        return np.full_like(bearing, vs[0])
    bs_ext = np.concatenate([bs - 360.0, bs, bs + 360.0])
    vs_ext = np.concatenate([vs, vs, vs])
    idx = np.clip(np.searchsorted(bs_ext, bearing) - 1, 0, len(bs_ext) - 2)
    b0, b1 = bs_ext[idx], bs_ext[idx + 1]
    t = np.clip((bearing - b0) / np.maximum(b1 - b0, 1e-9), 0.0, 1.0)
    t = t * t * (3.0 - 2.0 * t)
    return vs_ext[idx] * (1.0 - t) + vs_ext[idx + 1] * t


def _polar_to_xy(bearing_deg, distance_km):
    b = math.radians(bearing_deg)
    return np.array([math.cos(b), math.sin(b)]) * distance_km * 1000.0


class Macro:
    """The designed (uneroded) landscape as a function of world position (metres from centre)."""

    def __init__(self, params, seed):
        self.p = params
        self.seed = seed
        self.base = float(params["base_asl_m"])
        self.bands = params["bands"]
        self.noises = []
        for i, band in enumerate(self.bands):
            ch = CHARACTERS[band.get("character", "alpine")]
            s = seed * 131 + i * 17 + int(band.get("seed_offset", 0))
            self.noises.append((Noise(s), Noise(s + 1), Noise(s + 2), Noise(s + 3), ch))
        self._calibrate()

    def _calibrate(self):
        """Fixed normalisation of each band's shape noise (so every grid level agrees)."""
        rng = np.random.default_rng(self.seed + 999)
        self.norm = []
        for i, band in enumerate(self.bands):
            r = rng.uniform(band["r0_km"], band["r1_km"], 60000) * 1000.0
            a = rng.uniform(0, 2 * math.pi, 60000)
            raw = self._raw_shape(i, r * np.cos(a), r * np.sin(a))
            self.norm.append((float(np.percentile(raw, 2.0)), float(np.percentile(raw, 99.3))))

    def _raw_shape(self, i, x, y):
        band = self.bands[i]
        n_ridge, n_fbm, n_warp, n_iso, ch = self.noises[i]
        lam = float(band.get("wavelength_km", 3.0)) * 1000.0
        # Two warps: a broad one bends ranges into arcs and spurs, a finer one breaks crests.
        xw, yw = n_warp.warp2(x, y, 0.6 * lam, 1.0 / (3.0 * lam), 3)
        xw, yw = n_iso.warp2(xw, yw, 0.15 * lam, 1.0 / (0.8 * lam), 2)
        mix = ch["ridged"]
        ridges = n_ridge.ridged2(xw, yw, 1.0 / lam, 7, 2.0, 0.5, 1.0, 2.0)
        rolling = 0.5 + 0.5 * n_fbm.fbm2(xw, yw, 1.0 / lam, 6)
        massif = 0.5 + 0.5 * n_fbm.fbm2(x, y, 1.0 / (lam * 2.6), 4)
        return (mix * ridges + (1.0 - mix) * rolling) * (0.45 + 0.85 * massif)

    def shape(self, i, x, y):
        lo, hi = self.norm[i]
        s = np.clip((self._raw_shape(i, x, y) - lo) / (hi - lo), 0.0, 1.12)
        ch = self.noises[i][4]
        return s ** ch["power"]

    def band_weights(self, r_km):
        """Partition of unity over bands in log-radius."""
        weights = []
        lr = np.log(np.maximum(r_km, 1e-3))
        blend = float(self.p["band_blend"])
        for i, band in enumerate(self.bands):
            l0, l1 = math.log(band["r0_km"]), math.log(band["r1_km"])
            w = (l1 - l0) * blend
            first = i == 0
            last = i == len(self.bands) - 1
            rise = np.ones_like(lr) if first else smoothstep(l0 - w, l0 + w, lr)
            fall = np.ones_like(lr) if last else 1.0 - smoothstep(l1 - w, l1 + w, lr)
            weights.append(rise * fall)
        total = np.maximum(np.sum(weights, axis=0), 1e-9)
        return [w / total for w in weights]

    def height(self, x, y, features=True):
        x = np.asarray(x, np.float64)
        y = np.asarray(y, np.float64)
        r_km = np.hypot(x, y) / 1000.0
        bearing = _bearing(x, y)
        h = np.zeros_like(x)
        glob = _bearing_profile(bearing, self.p.get("bearings"))
        for i, (band, w) in enumerate(zip(self.bands, self.band_weights(r_km))):
            active = w > 1e-4
            if not active.any():
                continue
            lo, hi = band["relief_asl_m"]
            hb = lo + (hi - lo) * self.shape(i, x[active], y[active])
            scale = _bearing_profile(bearing[active], band.get("bearings")) * glob[active]
            hb = self.base + (hb - self.base) * scale
            h[active] += w[active] * hb
        inner = self.p["inner"]
        ramp = smoothstep(inner["radius_km"] - 0.05, inner["radius_km"] + inner["rise_km"], r_km)
        h = inner["height_asl_m"] + (h - inner["height_asl_m"]) * ramp
        for gap in self.p.get("valley_gaps", []):
            h = self._gap(gap, x, y, r_km, bearing, h)
        if self.p.get("sea"):
            h = apply_sea(self.p["sea"], x, y, r_km, bearing, h, self.seed)
        if features:
            for feature in self.p.get("features", []):
                h = apply_feature(feature, x, y, h, self.seed, self.base)
        return h

    def _gap(self, gap, x, y, r_km, bearing, h):
        r0, r1 = float(gap["r0_km"]), float(gap["r1_km"])
        sel = (r_km > r0 - 2.0) & (r_km < r1 + 2.0)
        if not sel.any():
            return h
        noise = Noise(self.seed + 7000 + int(gap.get("bearing_deg", 0) * 10))
        rr = r_km[sel]
        meander = float(gap.get("meander_deg", 3.0)) * noise.fbm2(rr, 0.0 * rr, 1.0 / 3.0, 3)
        d_deg = np.abs(_angdiff(bearing[sel], float(gap["bearing_deg"]) + meander))
        if "width_km" in gap:
            half = np.degrees(float(gap["width_km"]) / np.maximum(rr, 0.1)) / 2.0
        else:
            half = float(gap.get("width_deg", 8.0)) / 2.0
        t = d_deg / half
        shape = gap.get("shape", "v")
        across = np.exp(-t * t) if shape in ("u", "terraced") else np.clip(1.0 - t, 0.0, 1.0) ** 1.5
        along = smoothstep(r0 - 0.6, r0 + 0.6, rr) * (1.0 - smoothstep(r1 - 1.0, r1 + 1.0, rr))
        f0, f1 = gap.get("floor_asl_m", [self.base, self.base])
        floor = f0 + (f1 - f0) * np.clip((rr - r0) / max(r1 - r0, 1e-6), 0, 1)
        floor = floor + 25.0 * noise.fbm2(x[sel] / 1000.0, y[sel] / 1000.0, 1.5, 3)
        w = float(gap.get("depth", 0.9)) * across * along
        out = h.copy()
        hs = h[sel]
        if shape == "terraced":
            # River terraces: benches stepping up from the floodplain, a riser between each.
            steps = int(gap.get("terraces", 3))
            rise = float(gap.get("terrace_m", 18.0))
            q = np.clip(t, 0.0, 1.2) * steps
            k = np.floor(q)
            bench = (k + smoothstep(0.75, 1.0, q - k)) * rise
            floor = floor + bench
            w = float(gap.get("depth", 0.9)) * (1.0 - smoothstep(0.9, 1.25, t)) * along
        out[sel] = np.where(hs > floor, floor + (hs - floor) * (1.0 - w), hs)
        return out


# --------------------------------------------------------------------------------- features

def _polyline_frame(points_xy, x, y):
    """Signed distance to a polyline (positive on its left) and the arc-length parameter (0..1)."""
    pts = np.asarray(points_xy, np.float64)
    seg = np.diff(pts, axis=0)
    seg_len = np.linalg.norm(seg, axis=1)
    cum = np.concatenate([[0.0], np.cumsum(seg_len)])
    total = cum[-1]
    best = np.full(x.shape, np.inf)
    signed = np.zeros(x.shape)
    along = np.zeros(x.shape)
    for k in range(len(seg)):
        a = pts[k]
        d = seg[k] / max(seg_len[k], 1e-9)
        px, py = x - a[0], y - a[1]
        t = np.clip(px * d[0] + py * d[1], 0.0, seg_len[k])
        qx, qy = px - t * d[0], py - t * d[1]
        dist = np.hypot(qx, qy)
        side = np.sign(d[0] * py - d[1] * px)  # > 0 left of the direction of travel
        better = dist < best
        best = np.where(better, dist, best)
        signed = np.where(better, side * dist, signed)
        along = np.where(better, (cum[k] + t) / total, along)
    return signed, along, total


def feature_anchor(feature, base_asl):
    """World anchor (cm, Unreal) of a feature, for the manifest."""
    if feature["type"] == "spur":
        xy = _polar_to_xy(feature["bearing_deg"], feature["distance_km"])
        return {"name": feature.get("name", "Spur"), "type": "spur",
                "summit_cm": [round(float(xy[0] * 100.0), 1), round(float(xy[1] * 100.0), 1),
                              round((float(feature["summit_asl_m"]) - base_asl) * 100.0, 1)],
                "summit_radius_cm": float(feature.get("summit_radius_m", 180.0)) * 100.0}
    if feature["type"] == "island":
        xy = _polar_to_xy(feature["bearing_deg"], feature["distance_km"])
        return {"name": feature.get("name", "Island"), "type": "island",
                "centre_cm": [round(float(xy[0] * 100.0), 1), round(float(xy[1] * 100.0), 1),
                              round((float(feature.get("sea_level_asl_m", 0.0)) - base_asl) * 100.0, 1)],
                "radius_cm": float(feature["radius_km"]) * 1e5}
    if feature["type"] == "peak":
        xy = _polar_to_xy(feature["bearing_deg"], feature["distance_km"])
        return {"name": feature.get("name", "Peak"), "type": "peak",
                "summit_cm": [round(float(xy[0] * 100.0), 1), round(float(xy[1] * 100.0), 1),
                              round((float(feature["height_asl_m"]) - base_asl) * 100.0, 1)]}
    return None


def apply_feature(f, x, y, h, seed, base_asl, protect=None):
    """Apply one feature to heights h at (x, y) metres. If protect (array) is given, it is
    raised to the feature's footprint weight (erosion is reduced there)."""
    kind = f["type"]
    if kind == "stacks":
        return h  # stacks are separate SDF meshes (see _stack_assets), not heightfield edits
    if kind == "saddle":
        c = _polar_to_xy(f["bearing_deg"], f["distance_km"])
        d = np.hypot(x - c[0], y - c[1]) / (float(f["radius_km"]) * 1000.0)
        w = np.exp(-d * d * 2.0)
        top = float(f["height_asl_m"])
        return h - w * np.maximum(h - top, 0.0)
    if kind == "peak":
        c = _polar_to_xy(f["bearing_deg"], f["distance_km"])
        dx, dy = x - c[0], y - c[1]
        radius = float(f["radius_km"]) * 1000.0
        d = np.hypot(dx, dy) / radius
        phi = np.arctan2(dy, dx)
        faces = int(f.get("faces", 3))
        cone = np.clip(1.0 - d * (1.0 + 0.18 * np.cos(faces * phi + seed)), 0.0, 1.0)
        top = float(f["height_asl_m"])
        horn = top - (top - base_asl) * (1.0 - cone ** 1.7)
        k = 120.0
        # Smooth maximum so the horn grows out of the range.
        diff = horn - h
        blend = np.clip(0.5 + 0.5 * diff / k, 0.0, 1.0)
        hh = h + diff * blend + k * blend * (1.0 - blend) * 0.5
        return np.where(cone > 0.0, hh, h)
    if kind == "spur":
        return _spur(f, x, y, h, seed, base_asl, protect)
    if kind == "escarpment":
        return _escarpment(f, x, y, h, seed, protect)
    if kind == "island":
        return _island(f, x, y, h, seed, protect)
    raise ValueError(f"unknown feature type '{kind}'")


# ------------------------------------------------------------------------------------ the sea

ISLAND_SHAPES = ("rounded", "peak", "mesa", "caldera", "ridge")


def _sea_levels(sea):
    return float(sea.get("sea_level_asl_m", 0.0)), float(sea.get("seabed_asl_m", -40.0))


def resolve_sea(params):
    """Params with every island feature told the sea level and seabed (a copy; params without a
    sea block are returned as they are, so land-only panoramas are untouched)."""
    sea = params.get("sea")
    if not sea:
        return params
    import copy
    out = copy.deepcopy(params)
    level, bed = _sea_levels(sea)
    for feature in out.get("features", []):
        if feature.get("type") == "island":
            feature.setdefault("sea_level_asl_m", level)
            feature.setdefault("seabed_asl_m", bed)
            if feature.get("shape", "rounded") not in ISLAND_SHAPES:
                raise ValueError(f"island {feature.get('name')}: shape must be one of {ISLAND_SHAPES}")
    return out


def apply_sea(sea, x, y, r_km, bearing, h, seed):
    """Open-sea bearings: beyond each entry's (wobbled) shore distance the ground falls to the
    seabed over shelf_km; before it the land eases down to shore_height_m over taper_km."""
    level, bed = _sea_levels(sea)
    out = h
    for k, entry in enumerate(sea.get("open", [])):
        a0 = float(entry.get("from_deg", 0.0))
        a1 = float(entry.get("to_deg", 360.0))
        width = (a1 - a0) % 360.0
        if width == 0.0 and a1 != a0:
            wa = np.ones_like(out)
        else:
            blend = float(entry.get("blend_deg", 10.0))
            off = np.abs(_angdiff(bearing, a0 + width / 2.0))
            wa = 1.0 - smoothstep(width / 2.0 - blend / 2.0, width / 2.0 + blend / 2.0, off)
        if not np.any(wa > 0.0):
            continue
        noise = Noise(seed + 8000 + 31 * k)
        b = np.radians(bearing)
        wavelength = float(entry.get("wobble_wavelength_km", 4.0))
        shore_km = float(entry["shore_km"])
        ring = shore_km / wavelength
        shore = shore_km + float(entry.get("wobble_km", 0.4)) * noise.fbm2(np.cos(b) * ring, np.sin(b) * ring, 1.0, 4)
        d = r_km - shore
        taper = max(float(entry.get("taper_km", 1.0)), 1e-3)
        shelf = max(float(entry.get("shelf_km", 1.5)), 1e-3)
        shore_h = level + float(entry.get("shore_height_m", 2.0))
        t_land = smoothstep(-taper, 0.0, d)
        t_sea = smoothstep(0.0, shelf, d)
        floor = bed + 4.0 * noise.fbm2(x / 1500.0, y / 1500.0, 1.0, 3)
        target = shore_h + (floor - shore_h) * t_sea
        out = out + (target - out) * (wa * t_land)
    return out


def _island(f, x, y, h, seed, protect=None):
    """An island: a shaped mass inside a wobbly coast at sea level, a shallow shelf down to the
    seabed outside it; joined to the ground below by a smooth maximum."""
    level = float(f.get("sea_level_asl_m", 0.0))
    bed = float(f.get("seabed_asl_m", -40.0))
    c = _polar_to_xy(f["bearing_deg"], f["distance_km"])
    radius = float(f["radius_km"]) * 1000.0
    shape = f.get("shape", "rounded")
    elong = max(1.0, float(f.get("elongation", 3.0 if shape == "ridge" else 1.0)))
    axis = math.radians(float(f.get("axis_bearing_deg", float(f["bearing_deg"]) + 90.0)))
    shelf = float(f.get("shelf_km", 0.5)) * 1000.0 / radius
    reach = radius * elong * (1.0 + shelf) * 1.5
    out = h.copy()
    near = (np.abs(x - c[0]) < reach) & (np.abs(y - c[1]) < reach)
    if not near.any():
        return out
    xs, ys = x[near] - c[0], y[near] - c[1]
    u = (xs * math.cos(axis) + ys * math.sin(axis)) / (radius * elong)
    v = (-xs * math.sin(axis) + ys * math.cos(axis)) / radius
    rho = np.hypot(u, v)
    theta = np.arctan2(v, u)
    noise = Noise(seed + 6100 + int(float(f["bearing_deg"]) * 10.0 + float(f["distance_km"]) * 100.0))
    wobble = float(f.get("wobble", 0.6))
    coast = 1.0 + wobble * (0.5 * noise.fbm2(np.cos(theta) * 1.6, np.sin(theta) * 1.6, 1.0, 4)
                            + 0.25 * noise.fbm2(np.cos(theta) * 4.5 + 7.0, np.sin(theta) * 4.5, 1.0, 3)
                            + 0.12 * noise.fbm2(xs / (radius * 0.18), ys / (radius * 0.18), 1.0, 3))
    d = rho / np.maximum(coast, 0.3)
    inland = np.clip(1.0 - d, 0.0, 1.0)
    top = float(f["height_asl_m"])
    beach = float(f.get("beach_m", 3.0))
    if shape == "peak":
        prof = inland ** 1.7
    elif shape == "mesa":
        prof = smoothstep(0.05, 0.3, inland) * (0.96 + 0.04 * inland)
    elif shape == "caldera":
        prof = np.exp(-((d - 0.62) / 0.2) ** 2)
    elif shape == "ridge":
        prof = (1.0 - (1.0 - inland) ** 2) ** 1.2 * (0.8 + 0.2 * noise.ridged2(xs / radius, ys / radius, 2.0, 3))
    else:
        prof = (1.0 - (1.0 - inland) ** 2) ** 1.5
    rim = np.clip(inland / 0.06, 0.0, 1.0)
    land = level + beach * rim * (2.0 - rim) + max(top - level - beach, 0.0) * prof
    cliff = float(f.get("cliff_m", 0.0))
    if cliff > 0:
        # Sea cliffs: the land rises to cliff_m within cliff_run_m of the coast (a headland, a
        # stack-girt islet); the erosion is told to hold the ring (protect).
        run = float(f.get("cliff_run_m", 30.0)) / radius
        wall = np.clip(inland / max(run, 1e-6), 0.0, 1.0) ** 0.6
        land = np.maximum(land, level + cliff * wall * (1.0 - 0.3 * inland))
    if shape == "caldera":
        lagoon = float(f.get("lagoon_asl_m", level - 8.0))
        land = np.where(d < 0.45, lagoon + (land - lagoon) * smoothstep(0.25, 0.45, d), land)
    t = np.clip((d - 1.0) / shelf, 0.0, 1.0)
    under = level - (level - bed) * t * (2.0 - t)
    target = np.where(d <= 1.0, land, under)
    k = 6.0
    hs = out[near]
    diff = target - hs
    blend = np.clip(0.5 + 0.5 * diff / k, 0.0, 1.0)
    out[near] = hs + diff * blend + k * blend * (1.0 - blend) * 0.5
    if protect is not None and float(f.get("cliff_m", 0.0)) > 0:
        ring = np.zeros(x.shape)
        ring[near] = np.where((d > 0.75) & (d < 1.08), 1.0, 0.0)
        np.maximum(protect, ring, out=protect)
    return out


def _spur(f, x, y, h, seed, base_asl, protect):
    c = _polar_to_xy(f["bearing_deg"], f["distance_km"])
    axis_b = math.radians(float(f.get("axis_bearing_deg", f["bearing_deg"])))
    ax = np.array([math.cos(axis_b), math.sin(axis_b)])
    perp = np.array([-ax[1], ax[0]])
    px, py = x - c[0], y - c[1]
    u = px * ax[0] + py * ax[1]          # along the spur, + away from the centre
    v = px * perp[0] + py * perp[1]
    summit = float(f["summit_asl_m"])
    rs = float(f.get("summit_radius_m", 180.0))
    length = float(f.get("length_km", 2.5)) * 1000.0
    width = float(f.get("width_m", 900.0))
    face = float(f.get("face_m", 110.0))
    drop = float(f.get("drop_m", summit - base_asl - 60.0))
    fall = float(f.get("fall_m", 80.0))
    noise = Noise(seed + 4100)
    wob = 1.0 + 0.12 * noise.fbm2(x / 300.0, y / 300.0, 1.0, 3)
    d_front = -u - rs * wob             # > 0 in front of the summit rim
    # Profile along the axis: sheer face, then a talus apron; level summit; ridge behind.
    prof = np.where(u >= 0, summit - fall * smoothstep(rs, length, u), summit)
    cliff = np.clip(d_front / face, 0.0, 1.0)
    apron = np.clip((d_front - face) / (face * 2.5), 0.0, 1.0)
    prof = np.where(d_front > 0, summit - drop * (0.82 * cliff ** 0.85 + 0.18 * apron ** 0.7), prof)
    # Across: a level crest that breaks into steep flanks.
    half_top = 0.5 * width * 0.45 * np.where(u > rs, 1.0, np.clip(1.0 + 0.4 * (u / rs), 0.6, 1.0))
    flank = np.clip((np.abs(v) - half_top) / (0.5 * width - half_top), 0.0, 1.0)
    shape = prof - drop * 0.95 * flank ** 0.8
    # Rugged faces and crest, but the summit platform stays level.
    level = 1.0 - smoothstep(0.75 * rs, rs * 1.05, np.hypot(u, v))
    shape += (1.0 - level) * 18.0 * noise.ridged2(x, y, 1.0 / 220.0, 4)
    footprint = (u > -rs - face * 3.5) & (u < length) & (np.abs(v) < width * 0.75)
    out = np.where(footprint, np.maximum(h, shape), h)
    if f.get("clear_sky"):
        out = _clear_sky(f["clear_sky"], c, summit, x, y, out, base_asl)
    out = np.where(level > 0, out * (1 - level) + summit * level, out)
    if protect is not None:
        weight = footprint * (1.0 - smoothstep(0.5 * width, 0.75 * width, np.abs(v)))
        np.maximum(protect, weight, out=protect)
    return out


def _clear_sky(sky, summit_xy, summit_asl, x, y, h, base_asl):
    """Keeps sky behind a summit from the given eyes: beyond the summit, in a wedge of bearings
    round it, the ground is held under the sight line that grazes the summit (less margin_deg),
    with the Earth's curvature. The cap is soft (the excess is compressed over soft_m), so what
    it lowers reads as a saddle, not a cut. The spur restores its level summit afterwards."""
    margin = math.radians(float(sky.get("margin_deg", 0.4)))
    half = float(sky.get("half_width_deg", 2.5))
    blend = float(sky.get("blend_deg", 2.5))
    soft = float(sky.get("soft_m", 40.0))
    radius_earth = float(sky.get("earth_radius_km", 6371.0)) * 1000.0
    summit_drop = (summit_xy[0] ** 2 + summit_xy[1] ** 2) / (2.0 * radius_earth)
    drop = (x * x + y * y) / (2.0 * radius_earth)
    out = h
    for ex, ey, ez in sky.get("eyes_m", [[0.0, 0.0, 10.0]]):
        eye = base_asl + float(ez)
        sx, sy = summit_xy[0] - ex, summit_xy[1] - ey
        ds = math.hypot(sx, sy)
        grazing = math.atan2(summit_asl - summit_drop - eye, ds) - margin
        px, py = x - ex, y - ey
        dp = np.hypot(px, py)
        off = np.abs(_angdiff(np.degrees(np.arctan2(py, px)), math.degrees(math.atan2(sy, sx))))
        w = (1.0 - smoothstep(half, half + blend, off)) * smoothstep(ds - 20.0, ds + 20.0, dp)
        if not np.any(w > 0.0):
            continue
        limit = eye + dp * math.tan(grazing) + drop - soft
        over = np.maximum(out - limit, 0.0)
        capped = out - over + soft * (1.0 - np.exp(-over / soft))
        out = out + w * (capped - out)
    return out


def _escarpment(f, x, y, h, seed, protect):
    pts = np.array([_polar_to_xy(b, d) for b, d in f["points"]])
    signed, along, total = _polyline_frame(pts, x, y)
    side = f.get("plateau_side", "away")
    if side == "away":
        # The cliff faces the centre: flip so the centre's side is negative (in front).
        centre_side, _, _ = _polyline_frame(pts, np.zeros(1), np.zeros(1))
        if centre_side[0] > 0:
            signed = -signed
    elif side == "right":
        signed = -signed
    t0, t1 = f.get("top_asl_m", [700.0, 600.0])
    c0, c1 = f.get("height_m", [200.0, 120.0])
    top = t0 + (t1 - t0) * along
    cliff_h = c0 + (c1 - c0) * along
    plateau = float(f.get("plateau_km", 1.5)) * 1000.0
    dip = float(f.get("dip_m_per_km", 25.0)) / 1000.0
    bed = float(f.get("bed_m", 14.0))
    setback = float(f.get("setback_m", 5.0))
    joint = float(f.get("joint_m", 140.0))
    talus = float(f.get("talus", 0.35))
    fade = float(f.get("fade_km", 0.8)) * 1000.0
    noise = Noise(seed + 5100)
    # Joints: the edge zig-zags back at intervals along its length.
    s_along = along * total
    notch = np.abs(np.sin(math.pi * s_along / joint + 1.3 * noise.fbm2(s_along / joint, 0.3, 1.0, 2)))
    edge_shift = 18.0 * (1.0 - notch ** 0.25) + 25.0 * noise.fbm2(x / 400.0, y / 400.0, 1.0, 3)
    s = signed - edge_shift                       # > 0 on the plateau
    n_beds = np.maximum(np.ceil(cliff_h / bed), 1.0)
    # Plateau: gently dipping back, slightly undulating.
    plat = top - dip * np.maximum(s, 0.0) + 6.0 * noise.fbm2(x / 900.0, y / 900.0, 1.0, 4)
    # Cliff: a staircase of beds, each stepping back `setback` with a near-vertical riser.
    run = np.maximum(-s, 0.0)
    steps = np.zeros_like(s)
    bed_noise = noise.fbm2(x / 150.0, y / 150.0, 1.0, 2)
    max_beds = int(np.ceil(float(np.max(cliff_h)) / bed)) + 1
    for k in range(max_beds):
        edge_k = k * setback * (1.0 + 0.4 * bed_noise)
        steps += np.where(k < n_beds, smoothstep(edge_k, edge_k + 1.5, run), 0.0)
    face = top - np.minimum(steps * bed, cliff_h)
    cliff_run = n_beds * setback * (1.0 + 0.4 * bed_noise) + 1.5
    # Talus apron burying the cliff foot at ~34 degrees.
    foot = top - cliff_h
    apron_top = foot + talus * cliff_h
    apron = apron_top - np.maximum(run - cliff_run * (1.0 - talus), 0.0) * math.tan(math.radians(34.0))
    front = np.maximum(face, np.maximum(apron, foot - 0.0))
    shape = np.where(s >= 0, plat, front)
    ends = smoothstep(0.0, fade / total, along) * (1.0 - smoothstep(1.0 - fade / total, 1.0, along))
    behind = 1.0 - smoothstep(plateau * 0.7, plateau, s)
    reach = (s > -cliff_run - cliff_h * 3.0) & (s < plateau)
    w = ends * behind * reach
    # In front of the cliff only rise above the existing ground; on the plateau, replace it.
    target = np.where(s >= 0, shape, np.maximum(h, shape))
    target = np.where((s < 0) & (shape < h), h, target)
    out = h + (target - h) * w
    if protect is not None:
        np.maximum(protect, w * (s > -cliff_run - 20.0), out=protect)
    return out


# ------------------------------------------------------------------------------- erosion

class Level:
    """One square grid of the erosion cascade."""

    def __init__(self, radius_km, cell_m):
        self.radius = radius_km * 1000.0
        self.cell = cell_m
        self.n = int(math.ceil(2.0 * self.radius / cell_m)) + 1
        self.x0 = -self.radius
        self.y0 = -self.radius
        self.h = None
        self.masks = None

    def coords(self):
        return T.grid_coords((self.n, self.n), self.cell, self.x0, self.y0)

    def sample(self, field, x, y, order=1):
        return T.sample(field, x, y, self.cell, self.x0, self.y0, order)


def _band_param_map(macro, r_km, key, character_key=None):
    """Per-cell value of a character parameter, blended by band weights."""
    out = np.zeros_like(r_km)
    for band, w in zip(macro.bands, macro.band_weights(r_km)):
        ch = CHARACTERS[band.get("character", "alpine")]
        out += w * float(band.get(key, ch[character_key or key]))
    return out


def _erode_level(level, macro, params, seed, previous, log):
    """Uplift-driven erosion to (near) steady state, then relief transfer.

    The designed relief (macro heights above the inner floor) is used as an uplift field, and
    implicit stream power with stochastic D8 routing runs until erosion balances uplift: valleys,
    ridges and drainage come entirely from erosion, with no filled flats. The eroded surface is
    then rescaled so its smoothed relief matches the smoothed design (the bands' altitudes and
    bearings), keeping the eroded structure. Diffusion rounds the bands that ask for it, thermal
    relaxation leaves talus at the angle of repose (steeper where rock is hard), and protected
    features (cliffs, the spur's summit) are re-asserted."""
    t0 = time.time()
    rng = np.random.default_rng(seed + int(level.cell))
    x, y = level.coords()
    r_km = np.hypot(x, y) / 1000.0
    inner = params["inner"]
    floor = float(inner["height_asl_m"])
    sea = params.get("sea")
    # Base level of the relief: the inner floor on land; the sea level when there is a sea.
    base_level = _sea_levels(sea)[0] if sea else floor
    protect = np.zeros_like(x)
    design = macro.height(x, y, features=False)
    for feature in params.get("features", []):
        design = apply_feature(feature, x, y, design, seed, macro.base, protect)
    level.macro = design
    relief = np.maximum(design - base_level, 0.0)
    erosion = params["erosion"]
    u_dt = float(erosion.get("uplift_m", 12.0))
    uplift = u_dt * relief / 2000.0
    fixed = r_km < inner["radius_km"] * 0.92
    wet = None
    if sea:
        # Every node under the water is a fixed outlet at its designed depth: rivers reach the sea.
        wet = (design < base_level - 0.25) & ~fixed
        fixed = fixed | wet
    if previous is None:
        h = base_level + 0.05 * relief + 2.0 * rng.random(x.shape)
    else:
        coarse = previous.sample(previous.h_ss, x, y, order=3)
        coarse_relief = np.maximum(previous.sample(previous.macro, x, y, order=3) - base_level, 0.0)
        h = coarse + 0.05 * (relief - coarse_relief)
        # A finer level keeps the coarser result on its border, so the two agree there.
        fixed[:2, :] = fixed[-2:, :] = fixed[:, :2] = fixed[:, -2:] = True
    if wet is not None:
        h = np.where(wet, design, h)
    h = np.where(r_km < inner["radius_km"] * 0.92, floor, h)
    h = T.fill_depressions(h, fixed, epsilon=1e-3 * level.cell, jitter=0.9, seed=seed)
    strength = float(erosion.get("strength", 1.0))
    k_dt = _band_param_map(macro, r_km, "k_dt") * strength
    h = T.stream_power(h, level.cell, k_dt, int(level.iterations), m=float(erosion.get("m", 0.5)), fixed=fixed,
                       uplift_dt=uplift, rng=rng)
    level.h_ss = h
    # Relief transfer: match the design's smoothed relief, keep the eroded structure.
    sigma_m = float(erosion.get("transfer_km", 2.5)) * 1000.0 * min(1.0, level.radius / 40000.0) ** 0.5
    sigma = max(2.0, sigma_m / level.cell)
    want = ndimage.gaussian_filter(relief, sigma, mode="nearest")
    have = ndimage.gaussian_filter(np.maximum(h - base_level, 0.0), sigma, mode="nearest")
    ratio = np.clip(want / np.maximum(have, 1.0), 0.0, 6.0)
    h = base_level + np.maximum(h - base_level, 0.0) * ratio
    if wet is not None:
        h = np.where(wet, design, h)
    h = np.where(fixed & (r_km < inner["radius_km"]), floor, h)
    kappa = _band_param_map(macro, r_km, "kappa") * (1.0 - protect)
    diffuse_its = int(np.max([b.get("diffuse", CHARACTERS[b.get("character", "alpine")]["diffuse"]) for b in macro.bands]))
    if diffuse_its:
        # Diffusion scaled to the cell: kappa is per 30 m cell.
        h = h + (T.diffuse(h, 0.2, diffuse_its, fixed) - h) * np.clip(kappa / 0.2, 0, 1) * min(1.0, 30.0 / level.cell)
    soft = _band_param_map(macro, r_km, "talus")
    hard = _band_param_map(macro, r_km, "hard")
    hardness = smoothstep(-0.2, 0.35, Noise(seed + 77).fbm2(x, y, 1.0 / 900.0, 4))
    # Coarse cells under-represent slopes; let them hold proportionally steeper angles.
    coarse_bonus = 4.0 * min(1.0, max(0.0, math.log(level.cell / 15.0) / math.log(12.0)))
    talus_map = soft + (hard - soft) * hardness + coarse_bonus
    talus_map = np.where(protect > 0.3, 80.0, talus_map)
    h = T.thermal(h, level.cell, talus_map=talus_map, iterations=int(erosion.get("thermal_iterations", 40)), rate=0.5,
                  mask=1.0 - fixed)
    if wet is not None:
        h = np.where(wet, design, h)
        # Coastal plains sit on their own deposits: the lowest plain_m of the designed relief is
        # kept above the sea, so flats and polders do not erode down to the waterline.
        plain = float(sea.get("plain_m", 8.0))
        h = np.where(wet, h, np.maximum(h, base_level + 0.9 * np.clip(design - base_level, 0.0, plain)))
    for feature in params.get("features", []):
        if feature["type"] in ("spur", "escarpment"):
            h = apply_feature(feature, x, y, h, seed, macro.base)
    level.h = h
    area = T.flow_accumulation(h, level.cell, fixed)
    bonus = _band_param_map(macro, r_km, "mask_bonus")
    ao, snow, rock, forest = T.landform_masks(
        h, level.cell, area, seed=seed + 300, snow_line=params["snow_line_asl_m"],
        permanent_snow=params["permanent_snow_asl_m"], treeline=params["treeline_asl_m"],
        ao=T.horizon_ao(h, level.cell, 12, max(level.cell * 48, 1500.0), 9), x=x, y=y,
        slope_scale=(level.cell / 12.0) ** 0.35,
        rock_slope=(38.0 + bonus, 50.0 + bonus), forest_slope=(38.0 + bonus, 50.0 + bonus),
        forest_cover=0.3 * bonus / 12.0)
    level.masks = np.stack([ao, snow, rock, forest], axis=-1)
    level.flow = area
    log(f"  level {level.radius / 1000:.0f} km @ {level.cell:.0f} m: {level.n}x{level.n}, "
        f"{level.iterations} steps, h {h.min():.0f}..{h.max():.0f} m ASL, {time.time() - t0:.1f}s")
    return level


def build_levels(params, seed, log=print):
    params = resolve_sea(params)
    macro = Macro(params, seed)
    quality = float(params.get("quality", 1.0))
    levels = []
    previous = None
    for cfg in sorted(params["levels"], key=lambda c: -c["radius_km"]):
        level = Level(cfg["radius_km"], cfg["cell_m"] / quality)
        level.iterations = cfg.get("iterations", 25)
        previous = _erode_level(level, macro, params, seed, previous, log)
        levels.append(level)
    return macro, levels


# ------------------------------------------------------------------------------- meshing

class Surface:
    """Final height (ASL m) and masks anywhere: each point uses the finest level that covers it,
    blending to the next coarser level near that level's edge, so every band and sector samples
    one continuous surface (no steps or seams at band boundaries). Fine detail (ridged noise
    scaled with distance, stronger on rock) and the protected features are added on top."""

    def __init__(self, levels, macro, params, seed):
        self.levels = sorted(levels, key=lambda l: l.cell)  # fine to coarse
        self.macro = macro
        self.params = params
        self.seed = seed
        self.noise = Noise(seed + 900)
        self.coeffs = [ndimage.spline_filter(level.h, order=3, mode="nearest") for level in self.levels]
        for level in self.levels:
            # The large-scale slope (smoothed over ~2 cells): orients gullies and finds steep faces.
            gx, gy = np.gradient(ndimage.gaussian_filter(level.h, 2.0, mode="nearest"), level.cell)
            level.grad = (np.ascontiguousarray(gx), np.ascontiguousarray(gy))
            # Contiguous channels: map_coordinates would copy a strided view on every call.
            level.mask_channels = [np.ascontiguousarray(level.masks[..., k]) for k in range(4)]
        self.radius_earth = float(params["earth_radius_km"]) * 1000.0
        self.details = [(b["r0_km"] * 1000.0, b["r1_km"] * 1000.0, float(b.get("detail_m", 8.0))) for b in params["bands"]]
        self.gully_noise = Noise(seed + 910)
        self.bed_noise = Noise(seed + 920)
        inner = params["inner"]
        self.inner_r = float(inner["radius_km"]) * 1000.0
        self.inner_h = float(inner["height_asl_m"])
        self.inner_pin = float(inner.get("pin_km", 0.25)) * 1000.0

    def _weights(self, x, y):
        """Per level blend weights: a fine level wins inside 55% of its half-size and hands over
        to the coarser one gradually out to 93%, so the change of grid never shows as a seam."""
        reach = np.maximum(np.abs(x), np.abs(y))
        remaining = np.ones_like(x)
        weights = []
        for level in self.levels:
            inside = 1.0 - smoothstep(level.radius * 0.55, level.radius * 0.93, reach)
            if level is self.levels[-1]:
                inside = np.ones_like(x)
            w = remaining * inside
            weights.append(w)
            remaining = remaining - w
        return weights

    def _sample(self, field_of, x, y, order):
        out = None
        for level, coeffs, w in zip(self.levels, self.coeffs, self._weights(x, y)):
            sel = w > 1e-6
            if not sel.any():
                continue
            field = coeffs if order == 3 else field_of(level)
            coords = np.stack([(x[sel] - level.x0) / level.cell, (y[sel] - level.y0) / level.cell])
            values = ndimage.map_coordinates(field, coords, order=order, mode="nearest", prefilter=False)
            if out is None:
                out = np.zeros(x.shape + values.shape[1:]) if values.ndim > 1 else np.zeros(x.shape)
            out[sel] += w[sel] * values
        return out

    def masks(self, x, y):
        return np.stack([self._sample(lambda l, k=k: l.mask_channels[k], x, y, 1) for k in range(4)], axis=-1)

    def band_value(self, r, key):
        """A band (or band character) parameter, blended across band boundaries."""
        out = np.zeros_like(r)
        for band, w in zip(self.macro.bands, self.macro.band_weights(r / 1000.0)):
            out += w * float(band.get(key, CHARACTERS[band.get("character", "alpine")][key]))
        return out

    def rock_detail(self, x, y, h, rock):
        """Post-erosion detail on steep rock, at mesh resolution:
        - gullies and ribs: ridged noise stretched down the fall line (couloirs and spurs), its
          frame taken per 700 m tile from the smoothed slope and cross-faded between tiles (so
          the stripes follow the faces without swirling);
        - ledges: where the rock is bedded, height is re-stepped into benches and risers."""
        r = np.hypot(x, y)
        grad = np.stack([self._sample(lambda l, k=k: l.grad[k], x, y, 1) for k in range(2)], axis=-1)
        g = np.linalg.norm(grad, axis=-1)
        steep = smoothstep(math.tan(math.radians(22.0)), math.tan(math.radians(40.0)), g)
        weight = steep * (0.4 + 0.6 * (rock if rock is not None else 0.5))
        out = h.copy()
        active = weight > 0.02
        if not active.any():
            return out
        xa, ya, wa, ra = x[active], y[active], weight[active], r[active]
        gully_m = self.band_value(ra, "gully_m")
        width = np.maximum(120.0, ra * 0.02)   # gully spacing grows with distance (constant angle)
        tile = 700.0
        ti, tj = np.floor(xa / tile), np.floor(ya / tile)
        fu, fv = xa / tile - ti, ya / tile - tj
        total = np.zeros_like(xa)
        for di in (0, 1):
            for dj in (0, 1):
                cx, cy = (ti + di) * tile, (tj + dj) * tile
                cg = np.stack([self._sample(lambda l, k=k: l.grad[k], cx, cy, 1) for k in range(2)], axis=-1)
                cn = np.maximum(np.linalg.norm(cg, axis=-1, keepdims=True), 1e-6)
                down = -cg / cn
                across = np.stack([-down[:, 1], down[:, 0]], axis=-1)
                px, py = xa - cx, ya - cy
                a = (px * across[:, 0] + py * across[:, 1]) / width
                b = (px * down[:, 0] + py * down[:, 1]) / (width * 6.0)
                seed_shift = (ti + di) * 13.1 + (tj + dj) * 7.7
                n = self.gully_noise.ridged2(a + seed_shift, b - seed_shift, 1.0, 2, 2.3, 0.45)
                wi = (fu if di else 1.0 - fu)
                wj = (fv if dj else 1.0 - fv)
                wgt = (wi * wi * (3 - 2 * wi)) * (wj * wj * (3 - 2 * wj))
                total += wgt * n
        out[active] += gully_m * wa * (total - 0.5)
        bed = self.band_value(ra, "bed_m")
        if (bed > 0).any():
            bedded = smoothstep(-0.05, 0.25, self.bed_noise.fbm2(xa, ya, 1.0 / 6000.0, 3)) * wa
            hb = out[active]
            f = hb / np.maximum(bed, 1.0)
            stair = -0.85 * np.maximum(bed, 1.0) * np.sin(2.0 * math.pi * f) / (2.0 * math.pi)
            out[active] = hb + np.where(bed > 0, bedded * stair, 0.0)
        return out

    def height(self, x, y, rock=None):
        h = self._sample(None, x, y, 3)
        h0 = h  # the eroded surface without mesh-resolution detail (the sea calms detail near it)
        h = self.rock_detail(x, y, h, rock)
        r = np.hypot(x, y)
        amp = np.zeros_like(r)
        for r0, r1, a in self.details:
            amp += a * ((r >= r0) & (r < r1))
        if amp.any():
            # Log-polar coordinates: features keep the same angular size at every distance
            # (like the mesh's quads). The angle seam sits at bearing 180 and is cross-faded.
            k = 0.006
            u = np.log(np.maximum(r, 1.0)) / k
            theta = np.arctan2(y, x)
            det = self.noise.ridged2(u, theta / k, 1.0, 4, 2.1, 0.5)
            seam = smoothstep(math.pi - 0.08, math.pi, np.abs(theta))
            if seam.any():
                det_alt = self.noise.ridged2(u, np.where(theta < 0, theta + 2 * math.pi, theta) / k, 1.0, 4, 2.1, 0.5)
                det = det * (1.0 - 0.5 * seam) + det_alt * 0.5 * seam
            h = h + amp * (det - 0.45) * (0.35 + 0.65 * (rock if rock is not None else 0.5))
        sea = self.params.get("sea")
        if sea:
            # Beaches and the sea floor stay smooth: no rock detail in the shore band or below it.
            level = _sea_levels(sea)[0]
            calm = smoothstep(level + 0.5, level + float(sea.get("shore_m", 12.0)), h0)
            h = h0 + (h - h0) * calm
        for feature in self.params.get("features", []):
            if feature["type"] in ("spur", "escarpment"):
                h = apply_feature(feature, x, y, h, self.seed, self.macro.base)
        # The inner edge is pinned to inner.height_asl_m, so the game's own terrain can meet it exactly.
        pin = smoothstep(self.inner_r, self.inner_r + self.inner_pin, r)
        return self.inner_h + (h - self.inner_h) * pin

    def drop(self, x, y):
        if not self.params.get("curvature", True):
            return np.zeros_like(x)
        return (x * x + y * y) / (2.0 * self.radius_earth)


def _sector_mesh(surface, band, r0_m, r1_m, a0_deg, a1_deg, quad_deg, skirt_m, slot, base_asl, innermost=False):
    step = math.radians(quad_deg)
    n_r = max(2, int(math.ceil(math.log(r1_m / r0_m) / step)))
    n_a = max(2, int(round((a1_deg - a0_deg) / quad_deg)))
    radii = r0_m * (r1_m / r0_m) ** (np.arange(n_r + 1) / n_r)
    angles = np.radians(a0_deg + (a1_deg - a0_deg) * np.arange(n_a + 1) / n_a)
    rr, aa = np.meshgrid(radii, angles, indexing="ij")
    x = rr * np.cos(aa)
    y = rr * np.sin(aa)
    masks = surface.masks(x, y)
    rock = masks[..., 2]
    h = surface.height(x, y, rock)
    # Normals from the height function itself: identical at shared sector edges.
    e = np.maximum(rr * step * 0.5, 1.0)
    hx = (surface.height(x + e, y, rock) - surface.height(x - e, y, rock)) / (2 * e)
    hy = (surface.height(x, y + e, rock) - surface.height(x, y - e, rock)) / (2 * e)
    drop = surface.drop(x, y)
    if params_curvature(surface):
        hx = hx - x / surface.radius_earth
        hy = hy - y / surface.radius_earth
    z = h - base_asl - drop
    normals = np.stack([-hx, -hy, np.ones_like(hx)], -1)
    normals /= np.linalg.norm(normals, axis=-1, keepdims=True)
    pos = np.stack([x, y, z], -1).reshape(-1, 3) * 100.0
    cols = n_a + 1
    i, k = np.meshgrid(np.arange(n_r), np.arange(n_a), indexing="ij")
    a = (i * cols + k).reshape(-1)
    b = a + 1
    c = a + cols
    d = c + 1
    # Rows go outward, columns clockwise (bearing): (d col) x (d row) points down; wind the other way.
    faces = np.concatenate([np.stack([a, c, b], 1), np.stack([b, c, d], 1)])
    colors = masks.reshape(-1, 4)
    uvs = np.stack([pos[:, 0], pos[:, 1]], 1)  # world XY in cm, as the game's own terrain grids
    mesh = Mesh(pos, faces, normals.reshape(-1, 3), uvs, colors, slot=slot)
    # Skirts hide cracks between sectors and bands. The innermost band gets none on its inner
    # edge: nothing lies inside it, so a skirt there would be a wall facing the player.
    depth = max(skirt_m, 0.004 * r1_m) * 100.0
    outer = [n_r * cols + k for k in range(cols)]
    side1 = [i * cols + n_a for i in range(n_r, -1, -1)]
    inner = [k for k in range(n_a, -1, -1)]
    side0 = [i * cols for i in range(0, n_r + 1)]
    # Neighbouring sectors share their radial edges vertex for vertex (one height function), so
    # only the band edges, where quad sizes change, need skirts; radial skirts would show edge-on.
    del side0, side1
    for strip in ([outer] if innermost else [outer, inner]):
        mesh = _skirt_strip(mesh, np.array(strip), depth)
    if surface.params.get("sea"):
        mesh = _shore_split(mesh, surface, base_asl)
    return mesh


def _shore_split(mesh, surface, base_asl):
    """Faces at or below the shore band go to the shore slot with the coastline kind's vertex
    colours (R AO, G surf line, B wet, A bare rock); their vertices are duplicated, so the land
    faces keep the landform masks. Positions and normals are shared, so nothing opens."""
    sea = surface.params["sea"]
    level = _sea_levels(sea)[0]
    shore_m = float(sea.get("shore_m", 12.0))
    xy = mesh.positions[:, :2] / 100.0
    h = mesh.positions[:, 2] / 100.0 + base_asl + surface.drop(xy[:, 0], xy[:, 1])
    shore_faces = h[mesh.faces].max(axis=1) < level + shore_m
    if not shore_faces.any():
        return mesh
    land = mesh.subset(~shore_faces)
    shore = mesh.subset(shore_faces)
    hs = shore.positions[:, 2] / 100.0 + base_asl + surface.drop(shore.positions[:, 0] / 100.0, shore.positions[:, 1] / 100.0)
    surf_m = float(sea.get("surf_m", 1.5))
    wet_m = float(sea.get("wet_m", 2.5))
    noise = Noise(surface.seed + 930)
    patch = noise.fbm2(shore.positions[:, 0] / 4000.0, shore.positions[:, 1] / 4000.0, 1.0, 3)
    surf = np.exp(-((hs - level) / surf_m) ** 2) * np.clip(0.8 + 0.4 * patch, 0.0, 1.0)
    wet = 1.0 - smoothstep(level, level + wet_m, hs)
    colors = np.stack([shore.colors[:, 0], surf, wet, shore.colors[:, 2]], axis=1)
    shore.colors = np.clip(colors, 0.0, 1.0)
    shore.set_slot(sea.get("shore_slot", "Landform_Shore"))
    from ..mesh import merge
    return merge([land, shore])


def params_curvature(surface):
    return bool(surface.params.get("curvature", True))


def _skirt_strip(mesh, strip, depth_cm):
    """A skirt along an open run of border vertices, facing away from the patch (to the right
    of the run when it goes counter-clockwise round the patch). Built as a closed loop of the
    run and its reverse, keeping only the outward half."""
    p2 = mesh.positions[strip, :2]
    centre = mesh.positions[:, :2].mean(axis=0)
    # Orient the run so the patch lies on its left (counter-clockwise around the patch).
    d = p2[-1] - p2[0]
    mid = p2[len(p2) // 2] - centre
    if d[0] * mid[1] - d[1] * mid[0] > 0:  # the patch centre lies to the right: reverse
        strip = strip[::-1]
    n_before = mesh.n_faces
    skirted = T.add_skirt(mesh, np.concatenate([strip, strip[::-1][1:-1]]), depth_cm)
    # add_skirt made 2 faces per loop edge; keep the ones along the forward run only.
    count = 2 * len(strip) - 2
    forward = len(strip) - 1
    new = np.arange(skirted.n_faces - n_before)
    keep_new = (new % count) < forward
    keep = np.concatenate([np.ones(n_before, bool), keep_new])
    return skirted.subset(keep)


def _sectors(band):
    count = int(band.get("sectors", 8))
    start = float(band.get("start_bearing_deg", 0.0))
    width = 360.0 / count
    return [(start + i * width, start + (i + 1) * width) for i in range(count)]


_LAST = {}


def _stack_assets(spec, feature, base_asl):
    """Bedded limestone pinnacles: each bed is a superellipse slab whose radius and centre wander
    from bed to bed (ledges and overhangs), smoothly unioned, then jointed and weathered."""
    from .. import mesher, sdf
    assets = []
    bed = float(feature.get("bed_m", 9.0)) * 100.0
    setback = float(feature.get("setback", 0.12))
    base_z = float(feature.get("base_z_m", 0.0)) * 100.0
    sink = float(feature.get("sink_m", 6.0)) * 100.0
    for index, item in enumerate(feature.get("items", [])):
        rng = np.random.default_rng([spec.seed, index, 4242])
        height = float(item["height_m"]) * 100.0
        radius = float(item.get("radius_m", 30.0)) * 100.0
        lobes = Noise(spec.seed + 200 + index)
        steps = Noise(spec.seed + 250 + index)
        joints = Noise(spec.seed + 300 + index)
        weather = Noise(spec.seed + 400 + index)
        top = height * (0.97 + 0.03 * rng.random())

        lean = rng.normal(0.0, 0.06, 2)
        crown = Noise(spec.seed + 270 + index)

        def pillar(p, radius=radius, height=height, top=top, lobes=lobes, steps=steps, lean=lean, crown=crown):
            """One irregular, leaning tower: a lobed section that wanders with height, beds that
            step in and out and are undercut (each overhangs the one below), recessed partings,
            and a broken crown."""
            z = p[:, 2]
            zt = np.clip(z / height, 0.0, 1.0)
            px = p[:, 0] - lean[0] * z
            py = p[:, 1] - lean[1] * z
            rho = np.hypot(px, py)
            theta = np.arctan2(py, px)
            # Beds of varying thickness: a slow warp of height before cutting it into beds.
            zw = z + bed * 0.45 * np.sin(z / (bed * 2.3) + 1.1) + bed * 0.25 * np.sin(z / (bed * 0.9) + 0.4)
            k = np.floor(zw / bed)
            f = zw / bed - k
            here = steps.noise2(k * 0.731, 3.1)
            above = steps.noise2((k + 1) * 0.731, 3.1)
            below = steps.noise2((k - 1) * 0.731, 3.1)
            per_bed = here + (above - here) * 0.5 * smoothstep(0.88, 1.0, f) + \
                (below - here) * 0.5 * (1.0 - smoothstep(0.0, 0.12, f))
            ring = np.stack([np.cos(theta) * 0.9, np.sin(theta) * 0.9, z / (bed * 2.5)], 1)
            section = 1.0 + 0.42 * lobes.fbm3(ring, 1.0, 3)
            undercut = 1.0 + 0.1 * (f - 0.5)
            taper = 1.0 - 0.32 * zt
            r = radius * taper * section * undercut * (1.0 + setback * 2.2 * per_bed)
            d = (rho - r) * 0.7
            parting = 1.0 - smoothstep(0.0, 0.1, np.minimum(f, 1.0 - f))
            d = d + 0.035 * radius * parting
            ragged = top - bed * (0.6 + 0.9 * crown.fbm2(p[:, 0], p[:, 1], 1.0 / (radius * 0.6), 3))
            return np.maximum(d, z - ragged)
        shape = sdf.SDF(pillar, (np.array([-radius * 1.6, -radius * 1.6, -sink]), np.array([radius * 1.6, radius * 1.6, height])))
        shape = sdf.intersect(shape, sdf.plane((0, 0, -1), sink))

        def detail(p, joints=joints, weather=weather, radius=radius):
            # Vertical joints opening into clefts, and weathering.
            d = 0.075 * radius * joints.ridged3(p * np.array([1.0, 1.0, 0.12]), 1.0 / (radius * 0.55), 3, 2.0, 0.5, 1.0, 6.0)
            return d + 0.016 * radius * weather.fbm3(p, 1.0 / (radius * 0.12), 4)
        shape = shape.displace(detail, 0.1 * radius)
        lo, hi = shape.bounds
        target = int(feature.get("target_triangles", 300000))
        voxel = 0.78 * mesher.voxel_for_triangles(shape, target, (lo, hi))
        voxel = max(voxel, float(np.max(hi - lo)) / 380.0)
        mesh = mesher.mesh_sdf(shape, voxel, (lo, hi), slot=feature.get("slot", "Stone_LimestoneWeathered"), max_cells=400)
        # The field jumps where one bed's undercut lip meets the next, so its gradient normals are
        # wrong there: use the surface's own normals wherever the two disagree.
        geometric = mesh.copy().compute_normals(180.0)
        if np.array_equal(geometric.faces, mesh.faces):
            agree = np.einsum("ij,ij->i", mesh.normals, geometric.normals)
            mesh.normals = np.where((agree < 0.5)[:, None], geometric.normals, mesh.normals)
        p, n = mesh.positions, mesh.normals
        ao = sdf.ambient_occlusion(shape, p, n, radius * 0.25, steps=4, strength=1.1)
        convex = smoothstep(0.1, 1.0, sdf.convexity(shape, p, voxel * 3.0) * radius * 0.03)
        ledge = smoothstep(0.6, 0.9, n[:, 2]) * smoothstep(-0.2, 0.3, weather.fbm3(p, 1.0 / (radius * 0.3), 3))
        streak = smoothstep(0.1, 0.5, joints.fbm3(p * np.array([1.0, 1.0, 0.05]), 1.0 / (radius * 0.25), 3))
        mesh.colors = np.clip(np.stack([ao, convex, ledge, streak], 1), 0.0, 1.0)
        xy = _polar_to_xy(item["bearing_deg"], item["distance_km"]) * 100.0
        mesh.translate((xy[0], xy[1], base_z))
        name = f"{spec.name}_{feature.get('name', 'Stacks')}_{index:02d}"
        assets.append(Asset(name, mesh, nanite=True, collision="none", pivot="world", preview=True,
                            extras={"feature": feature.get("name", "Stacks"), "height_m": item["height_m"],
                                    "B": "ledge vegetation", "A": "run-off streaks", "base_asl_m": base_asl}))
    return assets


def _vale_disc(params, radius_m):
    """A meadow for the preview only (the playable Vale is not part of the panorama): level
    ground that ramps up to the panorama's inner edge."""
    n_r, n_a = 40, 360
    radii = radius_m * np.geomspace(0.002, 1.0, n_r)
    angles = np.linspace(0.0, 2 * math.pi, n_a, endpoint=False)
    rr, aa = np.meshgrid(radii, angles, indexing="ij")
    rim = (float(params["inner"]["height_asl_m"]) - float(params["base_asl_m"])) * smoothstep(0.55 * radius_m, radius_m, rr)
    pts = np.concatenate([[[0.0, 0.0, 0.0]], np.stack([rr * np.cos(aa), rr * np.sin(aa), rim], -1).reshape(-1, 3)]) * 100.0
    faces = [[0, 1 + (k + 1) % n_a, 1 + k] for k in range(n_a)]
    for i in range(n_r - 1):
        for k in range(n_a):
            a, b = 1 + i * n_a + k, 1 + i * n_a + (k + 1) % n_a
            c, d = a + n_a, b + n_a
            faces += [[a, c, b], [b, c, d]]
    faces = np.array(faces)
    mesh = Mesh(pts, faces, slot=params["slot"])
    mesh.compute_normals(180.0)
    mesh.colors[:] = (1.0, 0.0, 0.0, 0.2)
    return mesh


def _map_image(levels, params, extent_km, size):
    """Top-down shaded relief (sun from the north-west) coloured by the masks, from the finest
    level covering each pixel. Rows run north (top) to south, columns west to east."""
    from .. import palette
    from ..preview import _landform_albedo, _srgb
    xs = np.linspace(extent_km, -extent_km, size) * 1000.0     # north at the top
    ys = np.linspace(-extent_km, extent_km, size) * 1000.0     # east to the right
    X, Y = np.meshgrid(xs, ys, indexing="ij")
    h = np.full(X.shape, np.nan)
    m = np.zeros(X.shape + (4,))
    for level in sorted(levels, key=lambda l: -l.cell):
        inside = (np.abs(X) < level.radius - 2 * level.cell) & (np.abs(Y) < level.radius - 2 * level.cell)
        if inside.any():
            h[inside] = level.sample(level.h, X[inside], Y[inside], 1)
            for k in range(4):
                m[inside, k] = level.sample(level.masks[..., k], X[inside], Y[inside], 1)
    h = np.nan_to_num(h, nan=float(np.nanmin(h)))
    px = 2.0 * extent_km * 1000.0 / size
    gx, gy = np.gradient(h, -px, px)
    n = np.stack([-gx, -gy, np.ones_like(h)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    sun = np.array([0.55, -0.55, 0.63])
    sun /= np.linalg.norm(sun)
    shade = np.clip(n @ sun, 0.0, 1.0) * 1.6 + 0.35 * (0.5 + 0.5 * n[..., 2])
    albedo = _landform_albedo(m.reshape(-1, 4), (h.reshape(-1) - params["base_asl_m"]) * 100.0, params["base_asl_m"])
    color = albedo.reshape(size, size, 3) * shade[..., None] * (0.5 + 0.5 * m[..., 0:1])
    del palette
    return (np.clip(_srgb(np.clip(color * 1.6, 0, 1)), 0, 1) * 255 + 0.5).astype(np.uint8)


def preview_panorama(spec, params, assets, out_dir):
    """Views from the centre at eye height (a 360-degree strip plus telephoto views) with sun
    shadows and aerial perspective, and top-down relief maps of the near and far grids."""
    if params.get("sea"):
        return preview_sea(spec, params, assets, out_dir)
    from PIL import Image, ImageDraw
    from .. import preview as pv
    from ..mesh import merge
    cfg = params["preview"]
    out = []
    folder = out_dir / spec.kit
    folder.mkdir(parents=True, exist_ok=True)
    mesh = merge([a.mesh for a in assets] + [_vale_disc(params, params["inner"]["radius_km"] * 1000.0 + 50.0)])
    light = pv.Lighting.outdoor(cfg["sun_bearing_deg"], cfg["sun_elevation_deg"])
    t0 = time.time()
    shadow = pv.ShadowMap(mesh, light.key[0], 8192)
    sky_top, sky_horizon = (0.16, 0.25, 0.42), (0.58, 0.66, 0.76)
    fog = {"color": sky_horizon, "distance": float(cfg["fog_km"]) * 1e5, "max": 0.92}
    eye = np.array([0.0, 0.0, float(cfg["eye_m"]) * 100.0])
    w, hgt, ss = int(cfg["width"]), int(cfg["height"]), int(cfg["ss"])
    tiles = []
    for bearing, fov in cfg["views"]:
        cam = pv.Camera.look(eye, bearing, 4.0, fov, near=50.0)
        img = pv.render(mesh, cam, w, hgt, ss, lighting=light, background=(sky_top, sky_horizon), fog=fog,
                        shadows=shadow, altitude_offset_m=params["base_asl_m"])
        tile = Image.fromarray(img)
        ImageDraw.Draw(tile).text((10, 8), f"bearing {bearing:.0f} deg, FOV {fov:.0f}", fill=(20, 20, 30), font=pv._font(18))
        tiles.append(tile)
    strip = Image.new("RGB", (w * 2, hgt * ((len(tiles) + 1) // 2)), (0, 0, 0))
    for i, tile in enumerate(tiles):
        strip.paste(tile, ((i % 2) * w, (i // 2) * hgt))
    path = folder / f"{spec.name}_views.png"
    pv.save_png(strip, path)
    out.append(path)
    for k, (bearing, fov, pitch) in enumerate(cfg.get("telephoto", [])):
        cam = pv.Camera.look(eye, bearing, pitch, fov, near=50.0)
        img = pv.render(mesh, cam, w, hgt, ss, lighting=light, background=(sky_top, sky_horizon), fog=fog,
                        shadows=shadow, altitude_offset_m=params["base_asl_m"])
        path = folder / f"{spec.name}_tele_{k:02d}_{bearing:.0f}.png"
        pv.save_png(img, path)
        out.append(path)
    if cfg.get("map", True) and spec.name in _LAST:
        _, levels = _LAST[spec.name]
        for extent in (16.0, 84.0):
            path = folder / f"{spec.name}_map_{extent:.0f}km.png"
            pv.save_png(_map_image(levels, params, extent, 1400), path)
            out.append(path)
    print(f"  panorama previews {time.time() - t0:.1f}s")
    return out


def _water_disc(params, radius_m, curvature):
    """A preview-only water surface at sea level, curved with the Earth like the sectors."""
    sea = params["sea"]
    level = _sea_levels(sea)[0]
    base = float(params["base_asl_m"])
    n_r, n_a = 90, 720
    radii = np.concatenate([[0.0], radius_m * np.geomspace(1e-4, 1.0, n_r)])
    angles = np.linspace(0.0, 2 * math.pi, n_a, endpoint=False)
    rr, aa = np.meshgrid(radii[1:], angles, indexing="ij")
    drop = rr * rr / (2.0 * float(params["earth_radius_km"]) * 1000.0) if curvature else 0.0 * rr
    z = (level - base) - drop
    pts = np.concatenate([[[0.0, 0.0, level - base]], np.stack([rr * np.cos(aa), rr * np.sin(aa), z], -1).reshape(-1, 3)]) * 100.0
    faces = [[0, 1 + (k + 1) % n_a, 1 + k] for k in range(n_a)]
    for i in range(n_r - 1):
        for k in range(n_a):
            a0, b0 = 1 + i * n_a + k, 1 + i * n_a + (k + 1) % n_a
            faces += [[a0, a0 + n_a, b0], [b0, a0 + n_a, b0 + n_a]]
    mesh = Mesh(pts, np.array(faces), slot="Preview_Water")
    mesh.compute_normals(180.0)
    mesh.colors[:] = (1.0, 0.0, 0.0, 0.0)
    return mesh


def _sea_layers(params):
    """Landform layer colours for a sea panorama's preview: (family, linear RGB) per layer."""
    from . import kingdom_palette as kp
    from .. import palette
    layers = dict(palette.LANDFORM_LAYERS)
    for name, value in ((params["sea"].get("preview") or {}).get("layers") or {}).items():
        if isinstance(value, str):
            layers[name] = (value, kp.slot_color(value))
        else:
            layers[name] = (layers.get(name, ("", (0.2, 0.2, 0.2)))[0], tuple(float(v) for v in value))
    return layers


def _sea_map(levels, params, extent_km, size, water_rgb):
    """Top-down shaded relief with the sea tinted by depth."""
    from ..preview import _srgb
    img = _map_image(levels, params, extent_km, size).astype(np.float64) / 255.0
    xs = np.linspace(extent_km, -extent_km, size) * 1000.0
    ys = np.linspace(-extent_km, extent_km, size) * 1000.0
    X, Y = np.meshgrid(xs, ys, indexing="ij")
    h = np.full(X.shape, np.nan)
    for level in sorted(levels, key=lambda l: -l.cell):
        inside = (np.abs(X) < level.radius - 2 * level.cell) & (np.abs(Y) < level.radius - 2 * level.cell)
        if inside.any():
            h[inside] = level.sample(level.h, X[inside], Y[inside], 1)
    sea_level, bed = _sea_levels(params["sea"])
    depth = np.clip((sea_level - np.nan_to_num(h, nan=sea_level)) / max(sea_level - bed, 1.0), 0.0, 1.0)
    shallow = np.asarray(_srgb(np.clip(np.asarray(water_rgb) * 2.2, 0, 1)))
    deep = np.asarray(_srgb(np.asarray(water_rgb)))
    water = shallow[None, None, :] * (1 - depth[..., None]) + deep[None, None, :] * depth[..., None]
    wet = (np.nan_to_num(h, nan=sea_level) < sea_level)[..., None]
    out = np.where(wet, 0.25 * img + 0.75 * water, img)
    return (np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8)


def preview_sea(spec, params, assets, out_dir):
    """Sea panoramas: eye-level views over a curved water disc at sea level (with the inner area
    as water or land), telephoto views and top-down maps with the sea tinted; copies go to the
    kingdom review folder."""
    from PIL import Image, ImageDraw
    from .. import palette
    from .. import preview as pv
    from ..mesh import merge
    from . import kingdom_palette as kp
    params = resolve_sea(params)
    cfg = params["preview"]
    sea = params["sea"]
    scfg = sea.get("preview") or {}
    out = []
    folder = out_dir / spec.kit
    folder.mkdir(parents=True, exist_ok=True)
    far = max(b["r1_km"] for b in params["bands"]) * 1000.0
    parts = [a.mesh for a in assets]
    if scfg.get("center", "water") == "land":
        disc = _vale_disc(params, params["inner"]["radius_km"] * 1000.0 + 50.0)
        disc.positions[:, 2] = (float(params["inner"]["height_asl_m"]) - float(params["base_asl_m"])) * 100.0
        parts.append(disc)
    parts.append(_water_disc(params, far * 1.05, params.get("curvature", True)))
    mesh = merge(parts)
    water_rgb = tuple(scfg.get("water", (0.03, 0.07, 0.08)))
    slot_colors = {"Preview_Water": water_rgb}
    shore_slot = sea.get("shore_slot", "Landform_Shore")
    slot_colors[shore_slot] = tuple(0.8 * c for c in kp.slot_color(scfg.get("shore_family", "Ground_WetSand")))
    for name in mesh.slot_names:
        if name not in slot_colors and name != "Landform":
            slot_colors[name] = kp.slot_color(name)
    light = pv.Lighting.outdoor(cfg["sun_bearing_deg"], cfg["sun_elevation_deg"])
    t0 = time.time()
    saved = dict(palette.LANDFORM_LAYERS)
    # The preview's landform layers (palette.LANDFORM_LAYERS, read at render time) take the
    # spec's colours for the duration of this preview only.
    palette.LANDFORM_LAYERS.update(_sea_layers(params))
    try:
        shadow = pv.ShadowMap(mesh, light.key[0], 8192)
        sky_top, sky_horizon = tuple(scfg.get("sky_top", (0.16, 0.25, 0.42))), tuple(scfg.get("sky_horizon", (0.58, 0.66, 0.76)))
        fog = {"color": sky_horizon, "distance": float(cfg["fog_km"]) * 1e5, "max": 0.92}
        eye = np.array([0.0, 0.0, (float(scfg.get("eye_asl_m", params["inner"]["height_asl_m"])) + float(cfg["eye_m"])
                                   - float(params["base_asl_m"])) * 100.0])
        w, hgt, ss = int(cfg["width"]), int(cfg["height"]), int(cfg["ss"])
        tiles = []
        for bearing, fov in cfg["views"]:
            cam = pv.Camera.look(eye, bearing, 2.0, fov, near=50.0)
            img = pv.render(mesh, cam, w, hgt, ss, lighting=light, background=(sky_top, sky_horizon), fog=fog,
                            shadows=shadow, altitude_offset_m=params["base_asl_m"], slot_colors=slot_colors)
            tile = Image.fromarray(img)
            ImageDraw.Draw(tile).text((10, 8), f"bearing {bearing:.0f} deg, FOV {fov:.0f}", fill=(20, 20, 30), font=pv._font(18))
            tiles.append(tile)
        strip = Image.new("RGB", (w * 2, hgt * ((len(tiles) + 1) // 2)), (0, 0, 0))
        for i, tile in enumerate(tiles):
            strip.paste(tile, ((i % 2) * w, (i // 2) * hgt))
        path = folder / f"{spec.name}_views.png"
        pv.save_png(strip, path)
        out.append(path)
        for k, (bearing, fov, pitch) in enumerate(cfg.get("telephoto", [])):
            cam = pv.Camera.look(eye, bearing, pitch, fov, near=50.0)
            img = pv.render(mesh, cam, w, hgt, ss, lighting=light, background=(sky_top, sky_horizon), fog=fog,
                            shadows=shadow, altitude_offset_m=params["base_asl_m"], slot_colors=slot_colors)
            path = folder / f"{spec.name}_tele_{k:02d}_{bearing:.0f}.png"
            pv.save_png(img, path)
            out.append(path)
        if cfg.get("map", True) and spec.name in _LAST:
            _, levels = _LAST[spec.name]
            for extent in sorted({float(params["levels"][-1]["radius_km"]) if params.get("levels") else 16.0,
                                  far / 1000.0}):
                path = folder / f"{spec.name}_map_{extent:.0f}km.png"
                pv.save_png(_sea_map(levels, params, extent, 1200, water_rgb), path)
                out.append(path)
    finally:
        palette.LANDFORM_LAYERS.clear()
        palette.LANDFORM_LAYERS.update(saved)
    continent = scfg.get("continent")
    if not continent:
        parts_ = Path(spec.path or "").parts
        if "kingdoms" in parts_ and parts_.index("kingdoms") + 1 < len(parts_) - 1:
            continent = parts_[parts_.index("kingdoms") + 1]
    if continent:
        dest = kp.kingdom_preview_dir(continent)
        dest.mkdir(parents=True, exist_ok=True)
        for p_ in list(out):
            target = dest / p_.name
            target.write_bytes(p_.read_bytes())
            out.append(target)
    print(f"  sea panorama previews {time.time() - t0:.1f}s")
    return out


@generator("mountain_panorama", DEFAULTS, "true-distance ring of eroded ranges in depth bands, one Nanite mesh per sector",
           preview=preview_panorama)
def build_panorama(spec, params, log=print):
    for band in params["bands"]:
        if band.get("character", "alpine") not in CHARACTERS:
            raise ValueError(f"band {band['name']}: character must be one of {sorted(CHARACTERS)}")
    t0 = time.time()
    params = resolve_sea(params)
    macro, levels = build_levels(params, spec.seed, log)
    base = float(params["base_asl_m"])
    assets = []
    anchors = [a for a in (feature_anchor(f, base) for f in params.get("features", [])) if a]
    surface = Surface(levels, macro, params, spec.seed)
    for band_index, band in enumerate(params["bands"]):
        r0, r1 = band["r0_km"] * 1000.0, band["r1_km"] * 1000.0
        for index, (a0, a1) in enumerate(_sectors(band)):
            mesh = _sector_mesh(surface, band, r0, r1, a0, a1, float(band.get("quad_deg", 0.2)),
                                float(params["skirt_m"]), params["slot"], base, innermost=band_index == 0)
            name = f"{spec.name}_{band['name']}_{index:02d}"
            extras = {"band": band["name"], "r_km": [band["r0_km"], band["r1_km"]], "bearing_deg": [a0, a1],
                      "base_asl_m": base}
            if index == 0 and band is params["bands"][0]:
                extras["anchors"] = anchors
            if params.get("sea"):
                extras["sea_level_asl_m"] = _sea_levels(params["sea"])[0]
                extras["shore_slot"] = params["sea"].get("shore_slot", "Landform_Shore")
            assets.append(Asset(name, mesh, nanite=True, collision="none", pivot="world",
                                two_sided_distance_field=True, full_precision_uvs=True, preview=False, extras=extras))
    for feature in params.get("features", []):
        if feature["type"] == "stacks":
            assets += _stack_assets(spec, feature, base)
    log(f"  panorama: {len(assets)} assets, {sum(a.mesh.n_faces for a in assets):,} triangles, {time.time() - t0:.1f}s")
    _LAST[spec.name] = (macro, levels)
    return assets
