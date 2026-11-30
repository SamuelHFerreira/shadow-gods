"""kind "arch_kit": parametric architecture for the kingdoms (and, later, the old cities).

`params.piece` picks the piece, `params.style` a culture preset (arch_styles.STYLES:
ashveil_basalt, thistlewind_coral, tidemarch_brick, sunwound_gilt, galeport_limestone,
millhaven_gothic); every other param overrides the preset or the piece's defaults. Sizes are
centimetres, Unreal axes.

Frame: a wall-like piece (wall_bay, facade_bay, parapet, balustrade, gold_wall_panel, ...) runs
along Y from -width/2 to +width/2 with its face at X = 0 looking +X (the contact sheet's front
view) and its foot at Z = 0; its body runs back to X = -thickness. Free-standing pieces (column,
chimney, dome, roof, tower pieces) stand on Z = 0 centred on their axis. Pivot "base" is the
origin. Sockets: Bay_L / Bay_R at the ends of a bay (snap one bay's Bay_R onto the next one's
Bay_L), Floor_N at each floor level, Top, and piece-specific ones (Door_N, Light_N, Deck, ...).

Pieces (see each builder's docstring for its fields):
- generic: wall_bay, facade_bay, corbel, parapet (solid, crenellated, rail), balustrade,
  stair_flight, column, dome (and half-dome), roof (gable, hip, cone, onion, flat), chimney,
  door_leaf;
- Ashveil: gallery_ledge, lift_cage;  Thistlewind: coral_pod_house, coral_bridge,
  lantern_spire;  Tidemarch: bow_house, smock_mill, humpback_bridge, revetment_segment;
  Sunwound: gold_wall_panel, tooth_column, tribute_stair.

Grid snapping: bay widths are whole multiples of the style's masonry period (period_cm), and
the masonry pattern and every random choice in it are keyed by the style, not the spec, so two
bays of a style placed Bay_R to Bay_L continue each other's courses and units without a seam.

Vertex colours (arch_bake): R ambient occlusion, G edge wear, B per-unit variation (each stone,
brick, tile, board), A grime (rising damp, run-off streaks under sills and cornices; salt below
the tide-line in Tidemarch, settled ash on ledges in Ashveil). Slots are blueprint families
(the culture's in blueprint/families.d/).
"""
import math

import numpy as np

from ..mesh import merge
from . import Asset, deep_merge, generator
from . import arch_bake as B
from . import arch_styles as S
from . import arch_wall as W

DEFAULTS = {
    "piece": "facade_bay",
    "style": "ashveil_basalt",
    "style_overrides": {},
    "slots": {},
    "nanite": True,
    "collision": None,         # default per piece
    "bake": True,
    "continent": None,         # review copies of the preview go to previews/kingdoms/<continent>/
}

PIECES = {}


def piece(name):
    def wrap(fn):
        PIECES[name] = fn
        return fn
    return wrap


# ============================================================================ wall and facade

def _opening(st, kind, overrides):
    base = dict(st.get(kind) or {})
    base = deep_merge(base, overrides or {})
    base["kind"] = base.get("kind", kind)
    return base


def _shear(mesh, batter_deg, axis=0):
    """Batter: lean the piece back by batter_deg (X shrinks with height towards -X)."""
    if batter_deg:
        t = math.tan(math.radians(batter_deg))
        m = np.eye(3)
        m[axis, 2] = -t
        mesh.transform(m)
    return mesh


@piece("wall_bay")
def wall_bay(spec, p, st, slots):
    """One wall bay with openings.
    width_cm, height_cm, thickness_cm (default: the style's bay, storey and wall); openings:
    [{"kind": "window"|"door"|"arcade"|"oculus", "u": centre from the bay centre, "bottom",
    "width", "height", "arch", "rise", "ratio", "reveal_cm", "surround", "glazing", "leaf",
    "lit"}] (each merged over the style's window or door); bands: [{"v", "height", "kind":
    band|plinth|strap|cornice|corbel_table, "proud"}]; plinth, cornice: true/false or dicts;
    faces: front | both; domain: a z-convex outline [[u, v], ...] instead of the rectangle."""
    width = float(p.get("width_cm") or st["bay_cm"])
    height = float(p.get("height_cm") or st["storey_cm"])
    thick = float(p.get("thickness_cm") or st["wall_cm"])
    openings = [_opening(st, o.get("kind", "window") if o.get("kind") in ("door", "window") else "window", o)
                for o in p.get("openings", [])]
    bands = list(p.get("bands", []))
    bands += _std_bands(st, p, height, [])
    cfg = {"width": width, "height": height, "thickness": thick, "openings": openings, "bands": bands,
           "masonry": deep_merge(st["masonry"], p.get("masonry") or {}), "faces": p.get("faces", "front"),
           "domain": p.get("domain")}
    res = W.build_wall(cfg, slots)
    mesh = res.mesh()
    sockets = _bay_sockets(width, height, [height])
    sockets += [B.socket(f"Door_{i}", (0.0, o["u"] if "u" in o else 0.0, o.get("bottom", 0.0)), (0, 0, 0), "door")
                for i, o in enumerate(o for o in openings if o["kind"] == "door")]
    return mesh, sockets, {"period": width, "streaks": _streaks(res), "collision": "complex"}


def _std_bands(st, p, height, floors):
    """Plinth, floor bands (or Ashveil's straps every 1.1 m) and the cornice as band entries."""
    bands = []
    plinth = p.get("plinth", True)
    if plinth and st.get("plinth"):
        pl = st["plinth"] if plinth is True else deep_merge(st["plinth"], plinth)
        bands.append({"v": 0.0, "height": pl["height_cm"], "kind": "plinth", "proud": pl["proud_cm"]})
    cornice = p.get("cornice", True)
    top = height
    if cornice and st.get("cornice"):
        co = st["cornice"] if cornice is True else deep_merge(st["cornice"], cornice)
        top = height - co["height_cm"]
        bands.append({"v": top, "height": co["height_cm"], "kind": co["kind"], "proud": co["proud_cm"]})
    bs = st.get("bands")
    if bs and p.get("bands_auto", True):
        lo = bands[0]["height"] if bands and bands[0]["kind"] == "plinth" else 0.0
        if bs.get("every_cm"):
            v = lo + bs["every_cm"]
            while v + bs["height_cm"] < top - 30.0:
                bands.append({"v": v, "height": bs["height_cm"], "kind": bs["kind"], "proud": bs["proud_cm"]})
                v += bs["every_cm"]
        elif bs.get("floors"):
            for f in floors:
                if lo + 20.0 < f < top - 20.0:
                    bands.append({"v": f, "height": bs["height_cm"], "kind": bs["kind"], "proud": bs["proud_cm"]})
    bands.sort(key=lambda b: b["v"])
    return bands


def _bay_sockets(width, height, floors):
    out = [B.socket("Bay_L", (0.0, -width / 2.0, 0.0), (0, 0, 0), "snap"),
           B.socket("Bay_R", (0.0, width / 2.0, 0.0), (0, 0, 0), "snap"),
           B.socket("Top", (0.0, 0.0, height), (0, 0, 0), "level")]
    for i, f in enumerate(floors):
        out.append(B.socket(f"Floor_{i + 1}", (0.0, 0.0, f), (0, 0, 0), "level"))
    return out


def _streaks(res):
    out = []
    for op in res.openings:
        if op.kind == "window":
            out.append((op.u0 - 10.0, op.u1 + 10.0, op.bottom - 14.0, 160.0))
        out.append((op.u0, op.u1, op.top + 40.0, 0.0))
    return [s for s in out if s[3] > 0]


@piece("facade_bay")
def facade_bay(spec, p, st, slots):
    """A storeyed facade bay: storeys [{"height", "openings": [...]}] (default: a door in the
    ground storey and two windows above, per the style), plinth, floor bands, cornice, and an
    optional parapet ({"kind": solid|crenellated|rail|balustrade, ...}) or lamp brackets
    (lamps: [{"u", "v"}]). width_cm, thickness_cm, storeys_count."""
    from . import arch_parts as P
    width = float(p.get("width_cm") or st["bay_cm"])
    thick = float(p.get("thickness_cm") or st["wall_cm"])
    storeys = p.get("storeys")
    if not storeys:
        n = int(p.get("storeys_count", 2))
        storeys = []
        for i in range(n):
            h = float(st["storey_cm"] if i == 0 else st.get("upper_storey_cm", st["storey_cm"]))
            if i == 0:
                ops = [{"kind": "door", "u": 0.0}]
                if width >= 500:
                    ops += [{"kind": "window", "u": -width * 0.3}, {"kind": "window", "u": width * 0.3}]
            else:
                ops = [{"kind": "window", "u": -width * 0.22}, {"kind": "window", "u": width * 0.22}]
            storeys.append({"height": h, "openings": ops})
    openings, floors = [], []
    v = 0.0
    for i, s in enumerate(storeys):
        h = float(s["height"])
        for o in s.get("openings", []):
            kind = o.get("kind", "window")
            base = _opening(st, "door" if kind == "door" else "window", o)
            if kind == "door":
                base["bottom"] = v + float(o.get("bottom", 15.0 if i == 0 else 0.0))
            else:
                base["bottom"] = v + float(o.get("bottom", base.get("bottom", 90.0)))
            openings.append(base)
        v += h
        floors.append(v)
    height = v + float(p.get("attic_cm", 0.0))
    bands = list(p.get("bands", [])) + _std_bands(st, p, height, floors[:-1])
    cfg = {"width": width, "height": height, "thickness": thick, "openings": openings, "bands": bands,
           "masonry": deep_merge(st["masonry"], p.get("masonry") or {}), "faces": "front"}
    res = W.build_wall(cfg, slots)
    parts = [res.mesh()]
    sockets = _bay_sockets(width, height, floors)
    di = 0
    for o in openings:
        if o["kind"] == "door":
            sockets.append(B.socket(f"Door_{di}", (0.0, o.get("u", 0.0), o["bottom"]), (0, 0, 0), "door"))
            di += 1
    for k, lamp in enumerate(p.get("lamps", [])):
        lm, light = P.wall_lamp(slots, lamp, st)
        parts.append(lm)
        sockets.append(B.socket(f"Light_{k}", light, (0, 0, 0), "light"))
    par = p.get("parapet")
    if par:
        pm_, _, _ = P.parapet_mesh(dict(par, width_cm=width, thickness_cm=thick), st, slots)
        parts.append(pm_.translate((0.0, 0.0, height)))
        sockets.append(B.socket("Parapet", (0.0, 0.0, height), (0, 0, 0), "level"))
    mesh = merge(parts)
    return mesh, sockets, {"period": width, "streaks": _streaks(res) + [(-width / 2, width / 2, height - 30.0, 90.0)],
                           "collision": "complex"}


# =============================================================================== generator

def _style_and_slots(params):
    st = S.style(params["style"], params.get("style_overrides"))
    slots = S.slots_for(st, params.get("slots"))
    return st, slots


def _load_parts():
    """Pieces defined in sibling modules register into PIECES when imported."""
    from . import arch_coral, arch_parts, arch_signature  # noqa: F401  (they register pieces)


def arch_preview(spec, params, assets, out_dir):
    from .. import preview as pv
    from . import kingdom_palette as kp
    out = []
    for asset in assets:
        folder = out_dir / (asset.kit or spec.kit)
        path = folder / f"{asset.name}.png"
        views = params.get("preview_views")
        views = [tuple(v) for v in views] if views else None
        sheet = kp.contact_sheet(asset.mesh, asset.name, int(params.get("preview_size", 512)), 2, views=views)
        pv.save_png(sheet, path)
        out.append(path)
        cont = params.get("continent")
        if cont:
            dest = kp.kingdom_preview_dir(cont) / f"{asset.name}.png"
            pv.save_png(sheet, dest)
            out.append(dest)
    return out


@generator("arch_kit", DEFAULTS, "parametric architecture kit: bays, facades, arches, stairs, columns, domes, roofs and "
           "culture pieces for Ashveil, Thistlewind, Tidemarch and the Sunwound", preview=arch_preview)
def build(spec, params):
    _load_parts()
    name = params["piece"]
    if name not in PIECES:
        raise ValueError(f"{spec.name}: unknown arch_kit piece '{name}' (known: {', '.join(sorted(PIECES))})")
    st, slots = _style_and_slots(params)
    p = dict(params.get(name) or {})
    for key, value in params.items():
        if key not in DEFAULTS and key != name and key not in ("preview_views", "preview_size"):
            p.setdefault(key, value)
    mesh, sockets, info = PIECES[name](spec, p, st, slots)
    mesh.remove_degenerate(1e-6)
    batter = float(p.get("batter_deg", st.get("batter_deg", 0.0))) if info.get("batter", True) else 0.0
    if batter:
        _shear(mesh, batter)
    if params.get("bake", True) and not info.get("baked"):
        B.bake(mesh, spec.seed, small=float(info.get("ao_small", 5.0)), large=float(info.get("ao_large", 60.0)),
               period=info.get("period") if p.get("tileable", True) else None, streaks=info.get("streaks", ()),
               a_mode=info.get("a_mode", p.get("a_mode", "grime")), tide_z=info.get("tide_z"),
               ground_z=info.get("ground_z", 0.0), wear_gain=float(info.get("wear_gain", 1.0)))
    collision = params.get("collision") or info.get("collision", "simple")
    lo, hi = mesh.bounds()
    extras = {"piece": name, "style": params["style"], "size_cm": [round(float(v), 1) for v in hi - lo]}
    if info.get("period"):
        extras["tile_period_cm"] = float(info["period"])
    extras.update(info.get("extras", {}))
    return [Asset(spec.name, mesh, nanite=bool(params.get("nanite", True)), collision=collision, pivot="base",
                  sockets=sockets, extras=extras, preview=False)]
