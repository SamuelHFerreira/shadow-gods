"""Cross-section profiles for the coastline kind (no generator kind lives here).

A profile is a 2D curve across the shore, from the playable edge (t = 0, z = the edge height) out
to the seabed (t = width): t is the horizontal distance seaward and z the height, both in metres
in the site's frame. Each builder returns a Profile: dense points along the curve plus per-point
attributes the coastline blends between segments:

    rock      bare rock (1) or sediment (0)
    talus     scree and boulder aprons (boulder lumps)
    platform  wave-cut rock platform (ledges and pools)
    dune      backshore dunes (hummocks)
    swash     the beach face between low water and the berm (cusps)
    mud       tidal mud flats (creeks carved by stream power)
    revet     a revetment's armoured slope (stone blocks are laid on it)
    importance  how much mesh resolution the stretch deserves (faces > beach > seabed)

plus `runup_m` and `splash_m` (how far the surf and the wetness climb) and `meta`, the places the
generator dresses (the revetment's slope and toe, the pile line, the mangrove and reed zones).
"""
import math
from dataclasses import dataclass, field

import numpy as np
from scipy import ndimage

ATTRS = ("rock", "talus", "platform", "dune", "swash", "mud", "revet", "top")

PROFILE_DEFAULTS = {
    "cliff": {
        "top_m": 6.0,            # plateau from the edge to the brink
        "top_drop_m": 0.6,       # the plateau falls this much towards the brink
        "brink_m": 2.5,          # rounding of the brink
        "face_deg": 80.0,        # the face's mean angle
        "foot_m": 1.2,           # height of the face's foot above high water
        "talus": 0.22,           # apron height as a fraction of the face
        "talus_deg": 36.0,
        "platform_m": 22.0,      # wave-cut platform width
        "platform_cm": -40.0,    # platform height relative to sea level
        "step_m": 2.5,           # the platform's seaward step down
        "bed_m": 2.2,            # strata thickness on the face
        "bed_relief_m": 0.45,    # hard beds stand proud, soft beds recess by about this much
        "dip_deg": 3.0,          # strata dip along the shore
        "gully_m": 1.6,          # deepest gully cut into the face
        "joint_m": 11.0,         # mean joint spacing along the shore
        "joint_depth_m": 1.1,
        "boulder_m": 0.7,        # boulder lumps on the talus and the foot
        "bays_m": 7.0,           # the face wanders seaward and back by about this much (bays, buttresses)
        "bay_m": 70.0,           # ... over about this distance along the shore
        "rock": "Stone_Rock",
        "sediment": "Ground_Mud",
        "top": None,             # the plateau's family (default: sediment)
    },
    "beach": {
        "backshore_m": 14.0,     # edge to the dune front
        "dune_m": 1.4,           # dune crest above the backshore line
        "dune_front": 2.2,       # run/rise of the dune front
        "berm_cm": 60.0,         # berm crest above high water
        "berm_m": 9.0,           # berm top width
        "face_slope": 0.085,     # beach face gradient (rise/run)
        "terrace_m": 18.0,       # low-tide terrace
        "bar_cm": -160.0,        # longshore bar crest (relative to sea level)
        "trough_cm": -260.0,
        "cusp_m": 26.0,          # beach cusp spacing
        "cusp_cm": 45.0,         # cusp relief
        "rock": "Stone_Rock",
        "sediment": "Ground_WetSand",
    },
    "revetment": {
        "crest_m": 1.2,          # edge (the dyke crest) to the top of the seaward slope
        "slope": 2.0,            # run per rise of the armoured face (1:2)
        "toe_cm": -80.0,         # toe below low water (relative to low water)
        "toe_m": 4.0,            # rip-rap toe berm width
        "pile_offset_m": 3.0,    # the breakwater pile row, seaward of the toe berm
        "pile_spacing_m": 4.0,
        "pile_diameter_cm": 34.0,
        "pile_top_cm": 60.0,     # pile tops above high water
        "foreshore_slope": 0.03,
        "block_cm": [120.0, 75.0, 45.0],   # block length (along the shore), height (down the slope), thickness
        "block_gap_cm": 3.0,
        "rock": "Stone_GraniteAshlar",
        "sediment": "Ground_WetSand",
        "pile": "Wood_Weathered",
        "waling": "Wood_Tarred",
    },
    "mangrove": {
        "bank_m": 9.0,           # edge down to the flat
        "flat_cm": 20.0,         # the flat's landward height relative to sea level
        "flat_m": 70.0,
        "flat_drop_cm": 90.0,    # the flat falls this much seaward
        "creek_cm": 110.0,       # deepest creek
        "rock": "Stone_Rock",
        "sediment": "Ground_Mud",
        "roots": "Bark_Oak",
        "tree_spacing_m": 4.5,
    },
    "reed": {
        "bank_m": 6.0,
        "flat_cm": 140.0,        # reed marsh near high water
        "flat_m": 40.0,
        "flat_drop_cm": 160.0,
        "creek_cm": 70.0,
        "rock": "Stone_Rock",
        "sediment": "Ground_Mud",
        "reeds": "Grass_Straw",
        "clump_spacing_m": 1.6,
    },
    "sea_stacks": {
        # A rocky shore (a lower, more broken cliff) with free-standing stacks offshore.
        "top_m": 5.0, "top_drop_m": 0.8, "brink_m": 2.0, "face_deg": 74.0, "foot_m": 0.6,
        "talus": 0.3, "talus_deg": 34.0, "platform_m": 30.0, "platform_cm": -60.0, "step_m": 3.0,
        "bed_m": 1.4, "bed_relief_m": 0.35, "dip_deg": 6.0, "gully_m": 1.2, "joint_m": 7.0,
        "joint_depth_m": 1.4, "boulder_m": 0.9, "bays_m": 9.0, "bay_m": 45.0,
        "count": 3,                       # stacks placed along the segment
        "height_m": [10.0, 26.0],         # above sea level
        "radius_m": [3.0, 7.0],
        "offset_m": [34.0, 70.0],         # seaward of the edge
        "stack_kind": "columns",          # columns (columnar basalt) or bedded (layered pinnacles)
        "stack_triangles": 160000,        # target triangles per stack
        "rock": "Stone_Rock",
        "sediment": "Ground_Mud",
        "top": None,
    },
}
PROFILE_KINDS = tuple(PROFILE_DEFAULTS)
CLIFF_LIKE = ("cliff", "sea_stacks")


@dataclass
class Profile:
    kind: str
    t: np.ndarray
    z: np.ndarray
    attrs: dict
    importance: np.ndarray
    runup_m: float
    splash_m: float
    meta: dict = field(default_factory=dict)


@dataclass
class Shore:
    """The levels every profile needs (metres, site frame)."""
    edge: float
    sea: float
    tide: float
    bed: float
    width: float
    slope: float = 0.16         # steepest mean nearshore slope (rise/run) before the strip widens

    @property
    def high(self):
        return self.sea + self.tide / 2.0

    @property
    def low(self):
        return self.sea - self.tide / 2.0


def _densify(keys, step=0.1):
    """Dense points along a polyline of (t, z, attr dict) keys; attributes interpolate linearly."""
    pts = np.asarray([[k[0], k[1]] for k in keys], np.float64)
    seg = np.linalg.norm(np.diff(pts, axis=0), axis=1)
    s = np.concatenate([[0.0], np.cumsum(seg)])
    n = max(int(math.ceil(s[-1] / step)) + 1, 2)
    target = np.linspace(0.0, s[-1], n)
    t = np.interp(target, s, pts[:, 0])
    z = np.interp(target, s, pts[:, 1])
    attrs = {}
    for name in ATTRS + ("importance",):
        values = np.asarray([k[2].get(name, 1.0 if name == "importance" else 0.0) for k in keys], np.float64)
        attrs[name] = np.interp(target, s, values)
    return t, z, attrs


def _smooth(t, z, attrs, sigma_m, step=0.1):
    """Round the corners (brinks, toes) by a Gaussian along the curve; the end points stay put."""
    if sigma_m <= 0:
        return t, z, attrs
    sigma = sigma_m / step
    ts = ndimage.gaussian_filter1d(t, sigma, mode="nearest")
    zs = ndimage.gaussian_filter1d(z, sigma, mode="nearest")
    # Fade the smoothing in from both ends, so the edge point and the far point stay exact.
    ramp = np.clip(np.arange(len(t)) / max(3.0 * sigma, 1.0), 0.0, 1.0)
    ramp = np.minimum(ramp, ramp[::-1])
    t = t + (ts - t) * ramp
    z = z + (zs - z) * ramp
    attrs = {k: ndimage.gaussian_filter1d(v, sigma, mode="nearest") for k, v in attrs.items()}
    return t, z, attrs


def _finish(kind, keys, shore, sigma_m, runup, splash, meta):
    t, z, attrs = _densify(keys)
    t, z, attrs = _smooth(t, z, attrs, sigma_m)
    # Keep t monotonic (smoothing can nudge a vertical face backwards by a hair).
    t = np.maximum.accumulate(t)
    importance = attrs.pop("importance")
    return Profile(kind, t, z, {k: np.clip(v, 0.0, 1.0) for k, v in attrs.items()}, np.maximum(importance, 0.05),
                   runup, splash, meta)


def _nearshore(keys, t_from, z_from, shore, rock=0.0):
    """From (t_from, z_from) down a nearshore slope (steeper first, flattening out) to the seabed.
    The strip ends at the seabed: at shore.width, or farther when the mean slope (rise/run)
    would exceed shore.slope."""
    drop = max(z_from - shore.bed, 0.0)
    width = max(shore.width, t_from + drop / max(shore.slope, 1e-3))
    for f in (0.15, 0.35, 0.6, 1.0):
        tt = t_from + (width - t_from) * f
        zz = z_from + (shore.bed - z_from) * (1.0 - (1.0 - f) ** 1.6)
        keys.append((tt, zz, {"importance": 0.35 if f > 0.3 else 0.6, "rock": rock * (1.0 - f)}))
    return keys


def cliff(p, shore):
    e, high = shore.edge, shore.high
    keys = [(0.0, e, {"importance": 1.0, "top": 1.0})]
    top_z = e - float(p["top_drop_m"])
    keys.append((float(p["top_m"]), top_z, {"importance": 1.0, "top": 1.0}))
    foot = high + float(p["foot_m"])
    height = max(top_z - foot, 1.0)
    talus_h = height * float(p["talus"])
    face_top = top_z - min(float(p["brink_m"]) * 0.6, height * 0.2)
    face_bottom = foot + talus_h
    run = (face_top - face_bottom) / math.tan(math.radians(float(p["face_deg"])))
    t = float(p["top_m"]) + float(p["brink_m"]) * 0.5
    keys.append((t, face_top, {"rock": 1.0, "importance": 2.4}))
    t += run
    keys.append((t, face_bottom, {"rock": 1.0, "importance": 2.4}))
    t += talus_h / math.tan(math.radians(float(p["talus_deg"])))
    keys.append((t, foot, {"rock": 0.8, "talus": 1.0, "importance": 1.5}))
    plat_z = shore.sea + float(p["platform_cm"]) / 100.0
    t += max(2.0, (foot - plat_z) * 3.0)
    keys.append((t, plat_z + 0.2, {"rock": 1.0, "talus": 0.5, "platform": 0.6, "importance": 1.3}))
    platform = float(p["platform_m"])
    t += platform
    keys.append((t, plat_z, {"rock": 1.0, "platform": 1.0, "importance": 1.2}))
    step = float(p["step_m"])
    t += step * 0.8
    keys.append((t, plat_z - step, {"rock": 0.9, "importance": 0.9}))
    _nearshore(keys, t, plat_z - step, shore, rock=0.6)
    meta = {"face_top": face_top, "face_bottom": face_bottom, "foot": foot}
    return _finish("cliff", keys, shore, 0.35, runup=0.8, splash=3.0, meta=meta)


def beach(p, shore):
    e, high, low = shore.edge, shore.high, shore.low
    berm = high + float(p["berm_cm"]) / 100.0
    keys = [(0.0, e, {"importance": 1.0})]
    back = float(p["backshore_m"])
    if e > berm + 0.3:
        dune = float(p["dune_m"])
        keys.append((back * 0.45, e + dune * 0.6, {"dune": 1.0, "importance": 1.0}))
        keys.append((back * 0.7, e + dune, {"dune": 1.0, "importance": 1.0}))
        drop = e + dune - berm
        t = back * 0.7 + drop * float(p["dune_front"])
        keys.append((t, berm + 0.15, {"dune": 0.3, "importance": 1.0}))
    else:
        t = back
        keys.append((t, berm + 0.1, {"importance": 1.0}))
    t += float(p["berm_m"])
    keys.append((t, berm, {"swash": 0.2, "importance": 1.1}))
    slope = max(float(p["face_slope"]), 0.01)
    t_low = t + (berm - low) / slope
    keys.append((t + (berm - high) / slope, high, {"swash": 1.0, "importance": 1.4}))
    keys.append((t_low, low, {"swash": 1.0, "importance": 1.3}))
    t = t_low + float(p["terrace_m"])
    keys.append((t, low - 0.35, {"swash": 0.3, "importance": 0.9}))
    trough = shore.sea + float(p["trough_cm"]) / 100.0
    bar = shore.sea + float(p["bar_cm"]) / 100.0
    keys.append((t + 12.0, trough, {"importance": 0.7}))
    keys.append((t + 24.0, bar, {"importance": 0.7}))
    keys.append((t + 34.0, bar - 0.6, {"importance": 0.6}))
    _nearshore(keys, t + 34.0, bar - 0.6, shore)
    meta = {"berm": berm}
    return _finish("beach", keys, shore, 0.8, runup=1.4, splash=0.8, meta=meta)


def revetment(p, shore):
    e, low = shore.edge, shore.low
    keys = [(0.0, e, {"importance": 1.0})]
    crest = float(p["crest_m"])
    keys.append((crest, e - 0.03, {"importance": 1.0}))
    toe = low + float(p["toe_cm"]) / 100.0
    slope = float(p["slope"])
    t_toe = crest + (e - toe) * slope
    keys.append((crest + 0.05, e - 0.05, {"revet": 1.0, "rock": 1.0, "importance": 1.6}))
    keys.append((t_toe, toe, {"revet": 1.0, "rock": 1.0, "importance": 1.6}))
    toe_m = float(p["toe_m"])
    keys.append((t_toe + 0.3, toe - 0.05, {"rock": 1.0, "talus": 1.0, "importance": 1.3}))
    keys.append((t_toe + toe_m, toe - 0.25, {"rock": 1.0, "talus": 1.0, "importance": 1.2}))
    t = t_toe + toe_m + 1.2
    keys.append((t, toe - 0.6, {"importance": 1.0}))
    fs = float(p["foreshore_slope"])
    t2 = t + 45.0
    keys.append((t2, toe - 0.6 - fs * (t2 - t), {"importance": 0.8}))
    _nearshore(keys, t2, toe - 0.6 - fs * (t2 - t), shore)
    meta = {"slope_t": [crest + 0.05, t_toe], "slope_z": [e - 0.05, toe], "toe_t": t_toe, "toe_z": toe,
            "pile_t": t_toe + toe_m + float(p["pile_offset_m"])}
    # The revetment keeps its crisp crest and toe: little smoothing.
    return _finish("revetment", keys, shore, 0.12, runup=1.0, splash=2.0, meta=meta)


def _marsh(kind, p, shore):
    e = shore.edge
    flat_z = shore.sea + float(p["flat_cm"]) / 100.0
    keys = [(0.0, e, {"importance": 1.0})]
    bank = float(p["bank_m"])
    if e > flat_z:
        keys.append((bank * 0.4, e - (e - flat_z) * 0.25, {"importance": 1.0}))
    keys.append((bank, flat_z + 0.1, {"mud": 0.3, "importance": 1.1}))
    flat = float(p["flat_m"])
    drop = float(p["flat_drop_cm"]) / 100.0
    keys.append((bank + flat * 0.5, flat_z - drop * 0.35, {"mud": 1.0, "importance": 1.1}))
    keys.append((bank + flat, flat_z - drop, {"mud": 1.0, "importance": 1.0}))
    t = bank + flat + 6.0
    keys.append((t, flat_z - drop - 1.2, {"mud": 0.3, "importance": 0.8}))
    _nearshore(keys, t, flat_z - drop - 1.2, shore)
    meta = {"flat_t": [bank, bank + flat], "flat_z": [flat_z, flat_z - drop]}
    return _finish(kind, keys, shore, 0.9, runup=0.4, splash=0.3, meta=meta)


def mangrove(p, shore):
    return _marsh("mangrove", p, shore)


def reed(p, shore):
    return _marsh("reed", p, shore)


def sea_stacks(p, shore):
    prof = cliff(p, shore)
    prof.kind = "sea_stacks"
    return prof


BUILDERS = {"cliff": cliff, "beach": beach, "revetment": revetment, "mangrove": mangrove, "reed": reed,
            "sea_stacks": sea_stacks}


def build(kind, params, shore):
    if kind not in BUILDERS:
        raise ValueError(f"coastline profile must be one of {PROFILE_KINDS}, not '{kind}'")
    return BUILDERS[kind](params, shore)


def resample(prof, count):
    """count points spaced by importance-weighted arc length: (t, z, attrs) with t[0] = 0 and
    z[0] the edge exactly."""
    d = np.hypot(np.diff(prof.t), np.diff(prof.z))
    w = 0.5 * (prof.importance[1:] + prof.importance[:-1])
    s = np.concatenate([[0.0], np.cumsum(d * w)])
    target = np.linspace(0.0, s[-1], count)
    t = np.interp(target, s, prof.t)
    z = np.interp(target, s, prof.z)
    t[0], z[0] = prof.t[0], prof.z[0]
    attrs = {k: np.interp(target, s, v) for k, v in prof.attrs.items()}
    return t, z, attrs


def weighted_length(prof):
    d = np.hypot(np.diff(prof.t), np.diff(prof.z))
    return float(np.sum(d * 0.5 * (prof.importance[1:] + prof.importance[:-1])))
