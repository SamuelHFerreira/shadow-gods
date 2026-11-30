"""Culture presets for arch_kit (no generator kind lives here).

A style is a dict of defaults that a spec's params override (deep merge): slot families, the
masonry (bond, course height, unit lengths, joints, chamfers), wall and storey sizes, the
default arch and surround of openings, window and door sizes, mouldings, roof covering and the
batter. Sizes are centimetres; every number comes from the culture's GDD document or, for
Galeport and Millhaven, from blueprint/regions.json's proportions.

Seamless bays: the masonry pattern repeats every period_cm (a divisor of the bay widths a culture
uses) and is keyed by the style's masonry seed, not the spec's, so every bay of one style shares
its coursing.
"""
import copy

from . import deep_merge

SLOT_KEYS = ("wall", "wall_reveal", "mortar", "interior", "trim", "metal", "frame", "glass", "glow", "door", "door_metal",
             "timber", "roof", "ridge", "accent", "gilt", "paving")

STYLES = {
    # Ballast (GDD continent-03, "Art direction"): dark banded basalt, load-bearing, segmental
    # arches only, stepped lintels, iron straps with rivets every 1-1.2 m, deep reveals.
    "ashveil_basalt": {
        "slots": {"wall": "Stone_AshveilBasalt", "wall_reveal": "Stone_AshveilBasalt", "mortar": "Ground_Scorched",
                  "interior": "Stone_AshveilBasalt", "trim": "Stone_AshveilBasalt", "metal": "Metal_SteelBlackened",
                  "frame": "Metal_IronCast", "glass": "Glass_Leaded", "glow": "Glow_Ember", "door": "Wood_Tarred",
                  "door_metal": "Metal_SteelBlackened", "timber": "Wood_Tarred", "roof": "Metal_SteelBlackened",
                  "ridge": "Metal_IronCast", "accent": "Mineral_SulphurCrust", "gilt": "Metal_Copper",
                  "paving": "Stone_AshveilBasalt"},
        "masonry": {"bond": "ashlar", "course_cm": 52.0, "course_jitter": 0.06, "length_cm": [70.0, 140.0], "period_cm": 300.0,
                    "joint_cm": 1.4, "recess_cm": 2.0, "depth_cm": 24.0, "chamfer_cm": 3.0, "proud_cm": 1.5, "seed": 31},
        "wall_cm": 100.0, "storey_cm": 350.0, "bay_cm": 600.0,
        "bands": {"every_cm": 110.0, "kind": "strap", "height_cm": 9.0, "proud_cm": 1.2},
        "plinth": {"height_cm": 60.0, "proud_cm": 8.0},
        "cornice": {"kind": "corbel_table", "height_cm": 45.0, "proud_cm": 22.0},
        "window": {"width": 120.0, "height": 90.0, "bottom": 110.0, "arch": "shouldered", "shoulder": 14.0, "reveal_cm": 80.0,
                   "glazing": [2, 2], "frame": {"width_cm": 6.0, "depth_cm": 6.0, "bar_cm": 2.2},
                   "surround": {"lintel": {"kind": "stepped", "height_cm": 32.0, "bearing_cm": 30.0, "step_cm": 12.0, "inset_cm": 28.0},
                                "jambs": {"width_cm": [42.0, 26.0]}, "sill": {"height_cm": 16.0, "horn_cm": 14.0, "proud_cm": 7.0}}},
        "door": {"width": 160.0, "height": 210.0, "arch": "segmental", "rise": 34.0, "reveal_cm": 60.0,
                 "surround": {"voussoirs": {"width_cm": 34.0, "depth_cm": 46.0, "extrados": "stepped", "keystone": {"proud": 3.0, "extra": 0.18}},
                              "jambs": {"width_cm": [44.0, 28.0]}},
                 "leaf": {"style": "boarded", "studs": True, "board_cm": 18.0, "slot": "door", "straps": 3}},
        "roof": {"type": "flat"},
        "batter_deg": 0.0,
    },
    # Hush (GDD continent-04): grown, not built. Coral pieces are SDF sculpts (arch_coral);
    # this preset serves their slots and the few masonry-like pieces (oval openings, lobed walls).
    "thistlewind_coral": {
        "slots": {"wall": "Coral_Bone", "wall_reveal": "Coral_Bone", "mortar": "Coral_Rose", "interior": "Coral_Bone",
                  "trim": "Coral_Rose", "metal": "Metal_WhiteBronze", "frame": "Metal_WhiteBronze", "glass": "Glass_StormClear",
                  "glow": "Glow_Vein", "door": "Cloth_ThistleGauze", "door_metal": "Metal_WhiteBronze", "timber": "Wood_Weathered",
                  "roof": "Coral_Bone", "ridge": "Coral_Rose", "accent": "Cloth_Oilcloth", "gilt": "Metal_WhiteBronze",
                  "paving": "Coral_Bone"},
        "masonry": {"bond": "rubble", "course_cm": 30.0, "course_jitter": 0.25, "length_cm": [30.0, 70.0], "period_cm": 300.0,
                    "joint_cm": 2.0, "recess_cm": 2.5, "depth_cm": 16.0, "chamfer_cm": 5.0, "proud_cm": 3.0, "seed": 41},
        "wall_cm": 35.0, "storey_cm": 320.0, "bay_cm": 600.0,
        "bands": None, "plinth": {"height_cm": 45.0, "proud_cm": 12.0}, "cornice": None,
        "window": {"width": 75.0, "height": 75.0, "bottom": 110.0, "kind": "oculus", "reveal_cm": 20.0, "glazing": [1, 1],
                   "surround": {"voussoirs": {"width_cm": 22.0, "depth_cm": 18.0}}},
        "door": {"width": 120.0, "height": 220.0, "arch": "oval", "rise": 70.0, "reveal_cm": 20.0,
                 "surround": {"voussoirs": {"width_cm": 24.0, "depth_cm": 22.0}}, "leaf": {"style": "panelled", "slot": "door"}},
        "roof": {"type": "dome"},
        "batter_deg": 0.0,
    },
    # Moonhythe (GDD continent-06): salt-glazed blue-grey brick, white render trim, black glazed
    # pantiles at 40-45 degrees, storeys of 3 m, walls battered 1-2 degrees landward.
    "tidemarch_brick": {
        "slots": {"wall": "Brick_SaltGlazed", "wall_reveal": "Plaster_Whitewash", "mortar": "Stone_GraniteTrim",
                  "interior": "Plaster_Whitewash", "trim": "Plaster_Whitewash", "metal": "Metal_SteelBlackened",
                  "frame": "Plaster_Whitewash", "glass": "Glass_Leaded", "glow": "Glow_OilLamp", "door": "Wood_Tarred",
                  "door_metal": "Metal_Pewter", "timber": "Wood_Tarred", "roof": "Tile_GlazedBlack", "ridge": "Tile_GlazedBlack",
                  "accent": "Cloth_Saffron", "gilt": "Metal_Pewter", "paving": "Brick_SaltGlazed"},
        "masonry": {"bond": "flemish", "course_cm": 7.0, "course_jitter": 0.0, "length_cm": 22.0, "period_cm": 300.0,
                    "joint_cm": 1.0, "recess_cm": 0.6, "depth_cm": 10.0, "chamfer_cm": 0.6, "proud_cm": 0.3, "seed": 51,
                    "min_piece_cm": 3.0},
        "wall_cm": 33.0, "storey_cm": 300.0, "bay_cm": 600.0,
        "bands": {"floors": True, "kind": "band", "height_cm": 14.0, "proud_cm": 3.0},
        "plinth": {"height_cm": 42.0, "proud_cm": 4.0},
        "cornice": {"kind": "corbel_table", "height_cm": 28.0, "proud_cm": 12.0},
        "window": {"width": 90.0, "height": 150.0, "bottom": 85.0, "arch": "segmental", "rise": 14.0, "reveal_cm": 12.0,
                   "glazing": [2, 3], "frame": {"width_cm": 7.0, "depth_cm": 8.0, "bar_cm": 3.0},
                   "surround": {"voussoirs": {"width_cm": 7.0, "depth_cm": 22.0, "rings": 2}, "sill": {"height_cm": 10.0, "horn_cm": 6.0, "proud_cm": 4.0}}},
        "door": {"width": 110.0, "height": 210.0, "arch": "segmental", "rise": 16.0, "reveal_cm": 12.0,
                 "surround": {"voussoirs": {"width_cm": 7.0, "depth_cm": 22.0, "rings": 2}},
                 "leaf": {"style": "panelled", "slot": "door", "panels": 3}},
        "roof": {"type": "gable", "pitch_deg": 42.0, "covering": "pantile", "eaves_cm": 35.0, "verge_cm": 20.0},
        "batter_deg": 1.5,
    },
    # Gildmaw (GDD continent-07): soot basalt ashlar, deep plain windows, round arches, flat roofs,
    # gilt only on the up-slope backs and edge strips, malachite doors and lattice.
    "sunwound_gilt": {
        "slots": {"wall": "Stone_SootBasalt", "wall_reveal": "Stone_SootBasalt", "mortar": "Ground_RoadDust",
                  "interior": "Plaster_LimewashCream", "trim": "Stone_CitadelBasalt", "metal": "Metal_Bronze",
                  "frame": "Lacquer_Malachite", "glass": "Glass_Leaded", "glow": "Glow_Candle", "door": "Lacquer_Malachite",
                  "door_metal": "Metal_Gilt", "timber": "Wood_Walnut", "roof": "Stone_SootBasalt", "ridge": "Metal_Gilt",
                  "accent": "Lacquer_Malachite", "gilt": "Metal_Gilt", "paving": "Stone_CitadelBasalt"},
        "masonry": {"bond": "ashlar", "course_cm": 40.0, "course_jitter": 0.0, "length_cm": [60.0, 100.0], "period_cm": 400.0,
                    "joint_cm": 0.8, "recess_cm": 1.0, "depth_cm": 20.0, "chamfer_cm": 1.2, "proud_cm": 0.6, "seed": 61},
        "wall_cm": 60.0, "storey_cm": 320.0, "bay_cm": 800.0,
        "bands": {"floors": True, "kind": "band", "height_cm": 18.0, "proud_cm": 5.0},
        "plinth": {"height_cm": 50.0, "proud_cm": 6.0},
        "cornice": {"kind": "cornice", "height_cm": 40.0, "proud_cm": 28.0},
        "window": {"width": 90.0, "height": 140.0, "bottom": 95.0, "arch": "flat", "reveal_cm": 50.0, "glazing": [1, 2],
                   "frame": {"width_cm": 6.0, "depth_cm": 6.0},
                   "surround": {"lintel": {"kind": "plain", "height_cm": 30.0, "bearing_cm": 22.0}, "sill": {"height_cm": 14.0, "horn_cm": 8.0, "proud_cm": 5.0}}},
        "door": {"width": 110.0, "height": 220.0, "arch": "round", "reveal_cm": 40.0,
                 "surround": {"voussoirs": {"width_cm": 30.0, "depth_cm": 36.0, "keystone": {"proud": 2.0, "extra": 0.1}}},
                 "leaf": {"style": "panelled", "slot": "door", "panels": 3, "gilt_edges": True}},
        "roof": {"type": "flat"},
        "batter_deg": 0.0,
    },
    # Galeport (blueprint regions.galeport): pale limestone ashlar, round
    # arches, cornices and balustrades, verdigris copper roofs and domes.
    "galeport_limestone": {
        "slots": {"wall": "Stone_Limestone", "wall_reveal": "Stone_Limestone", "mortar": "Plaster_LimewashCream",
                  "interior": "Plaster_Whitewash", "trim": "Stone_Limestone", "metal": "Metal_Brass", "frame": "Paint_NavyBlack",
                  "glass": "Glass_Leaded", "glow": "Glow_Aether", "door": "Paint_NavyBlack", "door_metal": "Metal_Brass",
                  "timber": "Wood_HoneyOak", "roof": "Copper_Verdigris", "ridge": "Copper_VerdigrisDeep", "accent": "Cloth_Navy",
                  "gilt": "Metal_BrassPolished", "paving": "Stone_GraniteTrim"},
        "masonry": {"bond": "ashlar", "course_cm": 40.0, "course_jitter": 0.0, "length_cm": [70.0, 110.0], "period_cm": 300.0,
                    "joint_cm": 0.9, "recess_cm": 1.0, "depth_cm": 18.0, "chamfer_cm": 1.0, "proud_cm": 0.4, "seed": 71},
        "wall_cm": 52.0, "storey_cm": 380.0, "upper_storey_cm": 290.0, "bay_cm": 600.0,
        "bands": {"floors": True, "kind": "band", "height_cm": 20.0, "proud_cm": 7.0},
        "plinth": {"height_cm": 50.0, "proud_cm": 6.0},
        "cornice": {"kind": "cornice", "height_cm": 45.0, "proud_cm": 38.0},
        "window": {"width": 80.0, "height": 165.0, "bottom": 90.0, "arch": "round", "reveal_cm": 22.0, "glazing": [2, 3],
                   "surround": {"voussoirs": {"width_cm": 24.0, "depth_cm": 30.0, "keystone": {"proud": 3.0, "extra": 0.2}},
                                "sill": {"height_cm": 12.0, "horn_cm": 8.0, "proud_cm": 5.0}}},
        "door": {"width": 130.0, "height": 250.0, "arch": "round", "reveal_cm": 30.0,
                 "surround": {"voussoirs": {"width_cm": 26.0, "depth_cm": 34.0, "keystone": {"proud": 4.0, "extra": 0.25}}},
                 "leaf": {"style": "panelled", "slot": "door", "panels": 3}},
        "roof": {"type": "hip", "pitch_deg": 38.0, "covering": "copper", "eaves_cm": 40.0, "verge_cm": 30.0},
        "batter_deg": 0.0,
    },
    # Millhaven (blueprint regions.millhaven): coursed fieldstone rubble, pointed arches, slate
    # roofs at 55-62 degrees, small deep-set windows.
    "millhaven_gothic": {
        "slots": {"wall": "Stone_Fieldstone", "wall_reveal": "Plaster_LimewashCream", "mortar": "Plaster_LimewashCream",
                  "interior": "Plaster_LimewashCream", "trim": "Stone_GraniteAshlar", "metal": "Metal_SteelBlackened",
                  "frame": "Wood_Timber", "glass": "Glass_Leaded", "glow": "Glow_Candle", "door": "Wood_Timber",
                  "door_metal": "Metal_SteelBlackened", "timber": "Wood_Timber", "roof": "Slate_Roof", "ridge": "Slate_Roof",
                  "accent": "Cloth_Crimson", "gilt": "Metal_Gilt", "paving": "Ground_Cobble"},
        "masonry": {"bond": "rubble", "course_cm": 28.0, "course_jitter": 0.3, "length_cm": [28.0, 62.0], "period_cm": 300.0,
                    "joint_cm": 1.8, "recess_cm": 1.6, "depth_cm": 16.0, "chamfer_cm": 3.0, "proud_cm": 2.5, "seed": 81},
        "wall_cm": 60.0, "storey_cm": 315.0, "upper_storey_cm": 270.0, "bay_cm": 600.0,
        "bands": None,
        "plinth": {"height_cm": 55.0, "proud_cm": 8.0},
        "cornice": {"kind": "band", "height_cm": 22.0, "proud_cm": 10.0},
        "window": {"width": 60.0, "height": 120.0, "bottom": 100.0, "arch": "pointed", "ratio": 1.0, "reveal_cm": 35.0,
                   "glazing": [2, 3], "frame": {"width_cm": 6.0, "depth_cm": 6.0, "bar_cm": 1.6},
                   "surround": {"voussoirs": {"width_cm": 20.0, "depth_cm": 26.0}, "jambs": {"width_cm": [32.0, 20.0]},
                                "sill": {"height_cm": 12.0, "horn_cm": 6.0, "proud_cm": 5.0}}},
        "door": {"width": 105.0, "height": 230.0, "arch": "pointed", "ratio": 1.0, "reveal_cm": 20.0,
                 "surround": {"voussoirs": {"width_cm": 22.0, "depth_cm": 30.0}, "jambs": {"width_cm": [34.0, 22.0]}},
                 "leaf": {"style": "boarded", "board_cm": 16.0, "slot": "door", "straps": 2}},
        "roof": {"type": "gable", "pitch_deg": 57.0, "covering": "slate", "eaves_cm": 50.0, "verge_cm": 30.0},
        "batter_deg": 0.0,
    },
}


def style(name, overrides=None):
    """The preset merged with overrides (a spec's params.style_overrides)."""
    if name not in STYLES:
        raise ValueError(f"unknown style '{name}' (known: {', '.join(STYLES)})")
    return deep_merge(copy.deepcopy(STYLES[name]), overrides or {})


def slots_for(st, overrides=None):
    s = dict(st["slots"])
    for key in SLOT_KEYS:
        s.setdefault(key, s.get("wall", "Default"))
    s.update(overrides or {})
    return s
