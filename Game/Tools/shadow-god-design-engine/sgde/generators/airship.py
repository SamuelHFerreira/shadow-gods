"""kind "airship": Galeport's ships from the airship brief (blueprint/airships.json; airships review
sections 5-7).

A spec names a class (petrel | tern | kittiwake | cormorant | skua | albatross) and optionally a
livery; the class's sizes come from the blueprint, its structure from CLASS_PRESETS below, and any
parameter in the spec overrides both (deep merge). Liveries map ship roles (envelope, tapes,
hull topsides, wales, upperworks, deck, belly, trim, gilt, iron, rope, cells, pennant, ...) to
material families; `livery_slots` overrides single roles.

Outputs, in kit "Airships":
    Airship_<Class>[_<Livery>]          the ship (Nanite), bow +X, starboard +Y, the deck's edge
                                        amidships at the origin (the frame AddAirship uses)
    Airship_<Class>_Screw<N>            one rotor per distinct screw size, pivot on its shaft,
                                        spinning about local X (emitted by the class's standard
                                        livery; variants reference the same meshes)
    Airship_<Class>[_<Livery>]_Rig      the rigging alone (non-Nanite), only with rigging.split
The ship's manifest entry carries extras.sockets: every screw pivot (location cm, rotation
[pitch, yaw, roll] degrees, the rotor mesh, spin axis X), the envelope's mooring bridle point, the
gangway points, the deck centre, lanterns and wing hinges; extras.ratios holds the measured brief
ratios and extras.warnings anything outside the brief.

Vertex colours (as the kit material reads them): R ambient occlusion, G edge wear, B per-part
variation (planks, plates, boards), A grime (cavities, under fittings).
"""
import copy
import math
from pathlib import Path

import numpy as np

from .. import color
from ..mesh import Mesh, merge
from . import Asset, deep_merge, generator
from . import airship_envelope as aenv
from . import airship_hull as ahull
from . import airship_kit as kit
from . import airship_parts as ap

KIT = "Airships"
CLASSES = ("petrel", "tern", "kittiwake", "cormorant", "skua", "albatross")

# Roles a livery may leave out, with their defaults.
ROLE_DEFAULTS = {
    "envelope_aged": "Cloth_EnvelopeAged",
    "rail": "Wood_HoneyOak",
    "spar": "Wood_HoneyOak",
    "roof": "Metal_Copper",
    "dark": "Wood_Tarred",
    "window": "Glow_Candle",
    "lamp": "Glow_Candle",
    "copper": "Metal_Copper",
    "cargo": "Wood_Weathered",
    "upperworks_trim": None,       # falls back to upperworks
    "figurehead": None,            # falls back to gilt
    "figurehead_accent": None,
}

DEFAULTS = {
    "class": "kittiwake",
    "livery": None,
    "livery_slots": {},
    "age": 0.35,
    "collision": "complex",     # per-poly: decks are walkable (the ferry is boarded)
}

# Structure per class (the blueprint supplies the sizes; these are the design decisions the
# brief describes in words). Lengths cm, fractions of the hull length unless noted.
CLASS_PRESETS = {
    "petrel": {
        "hull": {"depth": 140, "section_family": "dory", "sheer_aft": 0.03, "sheer_fore": 0.066,
                 "rail": {"height": 72, "bulwark": 72, "wall": 5},
                 "curves": {"half_breadth": [[0, 0.62], [0.2, 0.92], [0.5, 1.0], [0.8, 0.82], [0.95, 0.4], [1.0, 0.0]],
                            "depth": [[0, 0.85], [0.4, 1.0], [0.9, 0.9], [1.0, 0.8]]},
                 "stem": {"rake_deg": 32, "cutwater": False}, "stern": {"transom_rake_deg": 14, "counter_overhang": 0.0},
                 "planking": {"strake_width": 18, "plank_length": [300, 680]}, "wales": {"count": 1, "size": 9, "z": [0.9]},
                 "sheathing": {"below": 0.45, "plate": [60, 25]},
                 "paint": [{"from": 0.86, "to": 1.01, "role": "upperworks"}], "castles": {}},
        "deck": {"plank_width": 14},
        "envelope": {"nose_fraction": 0.34, "tail_fraction": 0.66, "tail_power": 0.75, "flatten": 0.96, "offset_x": -0.02, "gores": 8,
                     "gore_sag": 0.016, "frames": {"spacing": 0.2, "band_width": 10, "material": "brass"}, "tapes": {"width": 7},
                     "load_band": {"height": 0.4, "width": 16}, "nose_cap": {"diameter": 0.22, "mooring_cone": True},
                     "tail": {"staff": 0.03, "pennant": True, "pennant_length": 80},
                     "fins": {"layout": "v_tail", "count": 2, "chord": 0.2, "span": 0.42, "edge": "scalloped", "sweep_deg": 38, "rib_spacing": 40, "flap": 0.25}},
        "suspension": {"type": "cradle", "spacing": 110, "hoops": 2},
        "spine": {"type": "spar", "depth": 0},
        "lift": {"placement": "deck_rack"},
        "propulsion": {"screws": [{"mount": "stern_pylon", "diameter": 140, "blades": 4, "duct": True}],
                       "sail_wings": [{"mount": "hull", "at": 0.52, "span": 200, "ribs": 5, "fan_deg": 85, "billow": 0.08, "edge": "scalloped",
                                       "elevation_deg": 25, "sweep_deg": 30}]},
        "control": {"rudder": "ventral", "rudder_depth": 45},
        "deck_kit": {"hatches": [], "wheel": False, "tiller": True, "capstan": False, "crates": 1, "barrels": 0, "seat": True, "vents": 0},
        "armament": {},
        "lights": {"lanterns": [{"at": "bow", "glow": "cells"}, {"at": "stern", "glow": "lamp"}]},
        "figurehead": {"kind": "none"},
        "bowsprit": {"length": 0.0},
        "asymmetry": "side_lamp",
        "lod": {"detail": 1.3, "target_tris": 300000},
    },
    "tern": {
        "hull": {"depth": 246, "section_family": "cutter", "bow_flare": -0.12, "sheer_aft": 0.05, "sheer_fore": 0.035,
                 "rail": {"height": 100, "bulwark": 40, "wall": 7},
                 "curves": {"half_breadth": [[0, 0.62], [0.15, 0.86], [0.45, 1.0], [0.7, 0.9], [0.88, 0.55], [1.0, 0.0]],
                            "depth": [[0, 0.8], [0.35, 1.0], [0.8, 1.0], [1.0, 0.9]]},
                 "stem": {"rake_deg": 34}, "stern": {"transom_rake_deg": 16, "counter_overhang": 0.035, "counter_rise": 0.55, "gallery_tiers": 0},
                 "planking": {"strake_width": 20}, "wales": {"count": 1, "size": 12, "z": [0.82]},
                 "sheathing": {"below": 0.5}, "castles": {},
                 "deckhouses": [{"at": 0.18, "length": 0.22, "height": 190, "width": 0.62, "windows": 3, "window": "square", "sunk": 30}]},
        "deck": {"plank_width": 16},
        "envelope": {"nose_fraction": 0.22, "tail_fraction": 0.45, "flatten": 0.95, "offset_x": -0.1, "gores": 16, "gore_sag": 0.01,
                     "frames": {"spacing": 0.08, "band_width": 12, "material": "brass"}, "tapes": {"width": 8}, "dorsal_stripe": 70,
                     "load_band": {"height": 0.36, "width": 22}, "nose_cap": {"diameter": 0.22}, "tail": {"staff": 0.0, "pennant": False},
                     "fins": {"layout": "y_tail", "count": 3, "chord": 0.13, "span": 0.75, "edge": "straight", "sweep_deg": 45, "rib_spacing": 60}},
        "suspension": {"type": "load_band_lines", "spacing": 140},
        "spine": {"type": "warren", "depth": 60, "catwalk": False, "struts_per_side": 2},
        "lift": {"placement": "spine_horizontal"},
        "propulsion": {"screws": [{"mount": "outrigger", "at": 0.6, "diameter": 150, "blades": 3, "duct": False, "tractor": True, "reach": 0.8, "sweep_deg": 18}],
                       "sail_wings": [{"mount": "dorsal_mast", "at": 0.55, "span": 600, "type": "lateen"}],
                       "masts": [{"at": "envelope", "x": 0.1, "height": 520, "rake_deg": 14, "pennant": 900}]},
        "control": {"rudder": "ventral", "rudder_depth": 70},
        "deck_kit": {"hatches": [[0.62, 120, 90]], "wheel": True, "capstan": False, "crates": 2, "barrels": 2, "mail_nets": 2, "vents": 1},
        "armament": {"swivels": 1},
        "lights": {"lanterns": [{"at": "bow", "glow": "lamp"}, {"at": "side_port", "glow": "lamp"}, {"at": "side_starboard", "glow": "lamp"}]},
        "figurehead": {"kind": "none"},
        "bowsprit": {"length": 0.16, "angle_deg": 12},
        "asymmetry": "swivel",
        "lod": {"detail": 1.2, "target_tris": 600000},
    },
    "kittiwake": {
        "hull": {"depth": 460, "section_family": "round", "tumblehome": 0.06, "sheer_aft": 0.05, "sheer_fore": 0.035,
                 "rail": {"height": 105, "bulwark": 55, "wall": 9},
                 "curves": {"half_breadth": [[0, 0.6], [0.06, 0.82], [0.2, 0.96], [0.45, 1.0], [0.7, 0.97], [0.88, 0.74], [1.0, 0.0]],
                            "depth": [[0, 0.82], [0.3, 1.0], [0.8, 1.0], [1.0, 0.92]]},
                 "stem": {"rake_deg": 16, "head": "scroll"}, "stern": {"transom_rake_deg": 8, "counter_overhang": 0.04, "counter_rise": 0.5,
                                                                      "gallery_tiers": 1, "gallery_windows": 5, "gallery_below_deck": True},
                 "planking": {"strake_width": 22}, "wales": {"count": 2, "size": 15, "z": [0.68, 0.88]},
                 "sheathing": {"below": 0.52},
                 "paint": [{"from": 0.7, "to": 0.86, "role": "hull_wales"}],
                 "castles": {"forecastle": [0.12, 150]},
                 "deckhouses": [{"at": 0.5, "length": 0.45, "height": 260, "width": 0.78, "windows": 9, "window": "arched", "sunk": 110,
                                 "cell_house": True}],
                 "brow": {"at": 0.5}},
        "deck": {"plank_width": 17},
        "envelope": {"nose_fraction": 0.25, "tail_fraction": 0.42, "flatten": 0.94, "offset_x": 0.04, "gores": 20, "gore_sag": 0.01,
                     "frames": {"spacing": 0.08, "band_width": 16, "material": "brass"}, "tapes": {"width": 8},
                     "load_band": {"height": 0.38, "width": 34}, "nose_cap": {"diameter": 0.2, "mooring_cone": True},
                     "tail": {"staff": 0.025, "pennant": True, "pennant_length": 80},
                     "fins": {"layout": "cruciform", "count": 4, "chord": 0.15, "span": 0.42, "edge": "scalloped", "sweep_deg": 40, "rib_spacing": 80, "flap": 0.3}},
        "suspension": {"type": "load_band_lines", "spacing": 160},
        "spine": {"type": "warren", "depth": 70, "catwalk": True, "struts_per_side": 3},
        "lift": {"placement": "cell_house"},
        "propulsion": {"screws": [{"mount": "sponson", "at": 0.5, "diameter": 260, "blades": 5, "duct": True, "duct_chord": 0.6},
                                  {"mount": "stern_post", "diameter": 240, "blades": 4, "duct": False}]},
        "control": {"rudder": "ventral", "rudder_depth": 90},
        "deck_kit": {"hatches": [[0.86, 120, 100]], "wheel": True, "capstan": True, "crates": 4, "barrels": 6, "vents": 2, "deck_lamps": 4},
        "armament": {},
        "lights": {"lanterns": [{"at": "masthead_bow", "glow": "lamp"}, {"at": "masthead_stern", "glow": "lamp"}]},
        "figurehead": {"kind": "kittiwake", "size": 150},
        "bowsprit": {"length": 0.08, "angle_deg": 14},
        "asymmetry": "boat",
        "lod": {"detail": 1.3, "target_tris": 1300000},
    },
    "cormorant": {
        "hull": {"depth": 640, "section_family": "round", "tumblehome": 0.05, "sheer_aft": 0.055, "sheer_fore": 0.03,
                 "rail": {"height": 105, "bulwark": 75, "wall": 10},
                 "curves": {"half_breadth": [[0, 0.74], [0.12, 0.93], [0.4, 1.0], [0.75, 0.98], [0.9, 0.8], [0.97, 0.45], [1.0, 0.0]],
                            "depth": [[0, 0.85], [0.3, 1.0], [0.85, 1.0], [1.0, 0.94]]},
                 "stem": {"rake_deg": 10}, "stern": {"transom_rake_deg": 10, "counter_overhang": 0.035, "counter_rise": 0.45,
                                                     "gallery_tiers": 1, "gallery_windows": 4},
                 "planking": {"strake_width": 24}, "wales": {"count": 3, "size": 17, "z": [0.55, 0.7, 0.86]},
                 "sheathing": {"below": 0.5},
                 "castles": {"forecastle": [0.1, 120], "stern_castle": [0.2, 210]}},
        "deck": {"plank_width": 18},
        "envelope": {"nose_fraction": 0.24, "tail_fraction": 0.4, "flatten": 0.93, "offset_x": 0.0, "gores": 22, "gore_sag": 0.012,
                     "frames": {"spacing": 0.09, "band_width": 18, "material": "tape"}, "tapes": {"width": 9},
                     "load_band": {"height": 0.38, "width": 40}, "net": {"cell": 65}, "nose_cap": {"diameter": 0.18},
                     "tail": {"staff": 0.03, "pennant": True},
                     "patch": {"at": 0.58, "theta": 4.35, "size": [340, 260], "role": "envelope_aged"},
                     "fins": {"layout": "cruciform", "count": 4, "chord": 0.14, "span": 0.36, "edge": "straight", "sweep_deg": 30, "rib_spacing": 90}},
        "suspension": {"type": "load_band_lines", "spacing": 170},
        "spine": {"type": "warren", "depth": 95, "catwalk": True, "struts_per_side": 3},
        "lift": {"placement": "spine_racks", "racks": 2},
        "propulsion": {"screws": [{"mount": "outrigger", "at": 0.12, "diameter": 300, "blades": 4, "duct": False, "reach": 0.9}],
                       "sail_wings": [{"mount": "spine", "at": 0.5, "span": 620, "ribs": 6, "fan_deg": 50, "billow": 0.06, "edge": "scalloped",
                                       "type": "lug", "droop_deg": 48}]},
        "control": {"rudder": "ventral", "rudder_depth": 110},
        "deck_kit": {"hatches": [[0.5, 420, 300], [0.78, 160, 120]], "wheel": True, "capstan": True, "crates": 12, "barrels": 8, "vents": 1,
                     "derrick": {"at": 0.67, "height": 1200, "side": -1}, "cargo_nets": 3},
        "armament": {},
        "lights": {"lanterns": [{"at": "stern", "glow": "lamp"}, {"at": "bow", "glow": "lamp"}]},
        "figurehead": {"kind": "none"},
        "bowsprit": {"length": 0.1, "angle_deg": 16},
        "asymmetry": "patch",
        "lod": {"detail": 1.1, "target_tris": 1450000},
    },
    "skua": {
        "hull": {"depth": 620, "section_family": "wineglass", "tumblehome": 0.12, "sheer_aft": 0.06, "sheer_fore": 0.035,
                 "rail": {"height": 105, "bulwark": 70, "wall": 11},
                 "curves": {"half_breadth": [[0, 0.68], [0.15, 0.9], [0.42, 1.0], [0.68, 0.93], [0.86, 0.6], [1.0, 0.0]],
                            "depth": [[0, 0.88], [0.4, 1.0], [0.85, 0.97], [1.0, 0.9]]},
                 "stem": {"rake_deg": 26, "ram": 0.045}, "stern": {"transom_rake_deg": 12, "counter_overhang": 0.045, "counter_rise": 0.5,
                                                                  "gallery_tiers": 2, "gallery_windows": 6},
                 "planking": {"strake_width": 22}, "wales": {"count": 2, "size": 16, "z": [0.58, 0.84]},
                 "sheathing": {"below": 0.5},
                 "castles": {"forecastle": [0.14, 170], "stern_castle": [0.3, 210]},
                 "gunports": {"per_side": 8, "z": -95, "size": [70, 60], "span": [0.22, 0.7], "lids": "open"}},
        "deck": {"plank_width": 17},
        "envelope": {"nose_fraction": 0.22, "tail_fraction": 0.44, "flatten": 0.94, "offset_x": 0.03, "gores": 24, "gore_sag": 0.009,
                     "frames": {"spacing": 0.075, "band_width": 18, "material": "brass"}, "tapes": {"width": 10},
                     "load_band": {"height": 0.4, "width": 40}, "nose_cap": {"diameter": 0.2},
                     "armour": {"cover": 0.33, "plate": [60, 40]}, "tail": {"staff": 0.03, "pennant": True},
                     "fins": {"layout": "cruciform", "count": 4, "chord": 0.14, "span": 0.4, "edge": "straight", "sweep_deg": 42, "rib_spacing": 85, "flap": 0.3}},
        "suspension": {"type": "load_band_lines", "spacing": 160},
        "spine": {"type": "warren", "depth": 90, "catwalk": True, "struts_per_side": 4, "swivels": 4},
        "lift": {"placement": "spine_racks", "racks": 2},
        "propulsion": {"screws": [{"mount": "outrigger", "at": 0.1, "diameter": 320, "blades": 4, "duct": False, "reach": 0.85},
                                  {"mount": "bow_quarter", "at": 0.84, "diameter": 220, "blades": 3, "duct": True, "duct_chord": 0.22, "tractor": True}],
                       "sail_wings": [{"mount": "dorsal", "at": 0.6, "span": 980, "ribs": 8, "fan_deg": 105, "billow": 0.07, "edge": "scalloped"}]},
        "control": {"rudder": "ventral", "rudder_depth": 120},
        "deck_kit": {"hatches": [[0.5, 180, 140], [0.62, 140, 120]], "wheel": True, "capstan": True, "crates": 4, "barrels": 6, "vents": 0},
        "armament": {"guns_per_side": 8, "chasers": 2, "swivels": 0, "ram": True},
        "lights": {"lanterns": [{"at": "stern_port", "glow": "lamp", "size": 70}, {"at": "stern_starboard", "glow": "lamp", "size": 70}]},
        "figurehead": {"kind": "none"},
        "bowsprit": {"length": 0.1, "angle_deg": 12},
        "asymmetry": "boat",
        "lod": {"detail": 1.0, "target_tris": 1480000},
    },
    "albatross": {
        "hull": {"depth": 960, "section_family": "wineglass", "tumblehome": 0.14, "sheer_aft": 0.06, "sheer_fore": 0.035,
                 "rail": {"height": 105, "bulwark": 60, "wall": 12},
                 "curves": {"half_breadth": [[0, 0.7], [0.15, 0.92], [0.42, 1.0], [0.7, 0.95], [0.87, 0.66], [1.0, 0.0]],
                            "depth": [[0, 0.9], [0.4, 1.0], [0.85, 0.96], [1.0, 0.9]]},
                 "stem": {"rake_deg": 22, "head": "beakhead"}, "stern": {"transom_rake_deg": 10, "counter_overhang": 0.045, "counter_rise": 0.48,
                                                                        "gallery_tiers": 2, "gallery_windows": 6, "quarter_galleries": True},
                 "planking": {"strake_width": 24}, "wales": {"count": 3, "size": 18, "z": [0.5, 0.66, 0.82]},
                 "sheathing": {"below": 0.5},
                 "castles": {"forecastle": [0.13, 200], "stern_castle": [[0.32, 250], [0.18, 500]]},
                 "gunports": {"per_side": 6, "z": -140, "size": [70, 60], "span": [0.36, 0.66], "lids": "closed"},
                 "gilt_castles": True},
        "deck": {"plank_width": 18},
        "envelope": {"nose_fraction": 0.22, "tail_fraction": 0.42, "flatten": 0.94, "offset_x": 0.07, "gores": 24, "gore_sag": 0.01,
                     "frames": {"spacing": 0.08, "band_width": 18, "material": "tape"}, "tapes": {"width": 10},
                     "load_band": {"height": 0.38, "width": 40}, "net": {"cell": 75}, "nose_cap": {"diameter": 0.2},
                     "tail": {"staff": 0.03, "pennant": True},
                     "fins": {"layout": "cruciform", "count": 4, "chord": 0.13, "span": 0.36, "edge": "scalloped", "sweep_deg": 38, "rib_spacing": 95}},
        "suspension": {"type": "load_band_lines", "spacing": 170},
        "spine": {"type": "saddle", "depth": 110, "catwalk": True, "struts_per_side": 3},
        "lift": {"placement": "saddle", "racks": 2},
        "propulsion": {"screws": [{"mount": "outrigger", "at": 0.18, "diameter": 360, "blades": 4, "reach": 0.85, "tier": 0},
                                  {"mount": "outrigger", "at": 0.5, "diameter": 360, "blades": 4, "reach": 0.85, "tier": 1},
                                  {"mount": "outrigger", "at": 0.76, "diameter": 360, "blades": 4, "reach": 0.85, "tier": 0}],
                       "sail_wings": [{"mount": "hull", "at": 0.56, "span": 1200, "ribs": 8, "fan_deg": 70, "billow": 0.07, "edge": "scalloped",
                                       "elevation_deg": 14, "sweep_deg": 22}]},
        "control": {"rudder": "ventral", "rudder_depth": 140},
        "deck_kit": {"hatches": [[0.5, 360, 260], [0.6, 200, 160]], "wheel": True, "capstan": True, "crates": 10, "barrels": 10, "vents": 2,
                     "booms": 2, "cargo_nets": 2},
        "armament": {},
        "lights": {"lanterns": [{"at": "stern_port", "glow": "lamp", "size": 80}, {"at": "stern_starboard", "glow": "lamp", "size": 80},
                                {"at": "stern_top", "glow": "lamp", "size": 90}, {"at": "bow", "glow": "lamp"},
                                {"at": "side_port", "glow": "lamp"}, {"at": "side_starboard", "glow": "lamp"}]},
        "figurehead": {"kind": "albatross", "size": 230},
        "bowsprit": {"length": 0.13, "angle_deg": 15},
        "asymmetry": "boat",
        "lod": {"detail": 0.85, "target_tris": 1480000},
    },
}


# ------------------------------------------------------------------------------- parameters

def _blueprint():
    from ..blueprint import load_blueprint
    return load_blueprint()


def class_params(name, bp=None):
    """The full parameter tree for a class: blueprint sizes over the class preset."""
    name = name.lower()
    if name not in CLASS_PRESETS:
        raise ValueError(f"unknown airship class '{name}' (known: {', '.join(CLASSES)})")
    bp = bp or _blueprint()
    data = bp.airships.get(name, {})
    p = copy.deepcopy(CLASS_PRESETS[name])
    size = data.get("size", {})
    env = data.get("envelope", {})
    lift = data.get("lift", {})
    hull = p["hull"]
    hull.setdefault("length", size.get("hull_length_cm", 2600))
    hull.setdefault("beam", size.get("beam_cm", 620))
    hd = (data.get("hull") or {}).get("depth_cm")
    if hd and "depth" not in CLASS_PRESETS[name]["hull"]:
        hull["depth"] = hd
    e = p["envelope"]
    e.setdefault("count", env.get("count", 1))
    e.setdefault("layout", env.get("layout", "single"))
    e.setdefault("length", env.get("length_cm", 3400))
    e.setdefault("diameter", env.get("diameter_cm", 760))
    e.setdefault("gap", env.get("gap_cm", 140))
    e.setdefault("spacing", env.get("spacing_cm", 0))
    lp = p["lift"]
    lp.setdefault("cells", lift.get("cells", 4))
    lp.setdefault("cell_diameter", lift.get("cell_diameter_cm", 45 if name != "petrel" else 35))
    lp.setdefault("cell_height", lift.get("cell_height_cm", 140 if name != "petrel" else 100))
    p["livery"] = data.get("livery")
    p["class"] = name
    p["loa_brief_cm"] = size.get("loa_cm")
    p["height_brief_cm"] = size.get("height_cm")
    return p


def resolve_params(spec_params, bp=None):
    """Class preset deep-merged with the spec's params (underscore keys and propose-only keys
    dropped). Accepts `ship_class` (from `sgde refs propose`) as an alias of `class`."""
    sp = {k: v for k, v in (spec_params or {}).items() if not k.startswith("_") and k not in ("ratios", "envelope_on_top")}
    cls = sp.pop("ship_class", None) or sp.get("class") or DEFAULTS["class"]
    sp.pop("class", None)
    base = class_params(cls, bp)
    out = deep_merge(base, sp)
    out["class"] = cls.lower()
    for key, value in DEFAULTS.items():
        out.setdefault(key, copy.deepcopy(value))
    if not out.get("livery"):
        out["livery"] = base.get("livery")
    return out


def livery_slots(params, bp=None):
    bp = bp or _blueprint()
    name = params.get("livery")
    entry = bp.airships.get(name) if name else None
    if not entry or entry.get("kind") != "livery":
        raise ValueError(f"unknown livery '{name}'")
    slots = dict(entry.get("slots", {}))
    slots.update(params.get("livery_slots") or {})
    for role, default in ROLE_DEFAULTS.items():
        slots.setdefault(role, default)
    if slots.get("upperworks_trim") is None:
        slots["upperworks_trim"] = slots["upperworks"]
    if slots.get("figurehead") is None:
        slots["figurehead"] = slots.get("gilt", "Metal_Gilt")
    if slots.get("envelope") in ("Cloth_SootCanvas",):
        slots["envelope_aged"] = slots["envelope"]
    if slots.get("hull_topsides") in ("Wood_Tarred",) and "roof" not in (params.get("livery_slots") or {}):
        slots["roof"] = "Wood_Tarred"
    return slots


def asset_name(params):
    cls = params["class"].capitalize()
    std = class_params(params["class"]).get("livery")
    suffix = params.get("variant_name")
    if suffix:
        return f"Airship_{cls}_{suffix}"
    if params.get("livery") and params["livery"] != std:
        return f"Airship_{cls}_" + "".join(w.capitalize() for w in params["livery"].split("_"))
    return f"Airship_{cls}"


# ================================================================================ assembly

class Ship:
    def __init__(self, params, seed):
        self.p = params
        self.rng = np.random.default_rng(seed)
        self.seed = seed
        self.slots = livery_slots(params)
        self.detail = float((params.get("lod") or {}).get("detail", 1.0))
        self.parts = []          # main mesh parts
        self.rig = []            # rigging (split when rigging.split)
        self.sockets = []
        self.screws = []         # (diameter, blades) per socket, for the rotor assets
        self.notes = []

    def S(self, role):
        value = self.slots.get(role)
        if value is None:
            raise KeyError(f"livery {self.p.get('livery')} has no slot for role '{role}'")
        return value

    def socket(self, name, kind, location, rotation=(0.0, 0.0, 0.0), **extra):
        """A socket in the manifest's schema (name, position_cm, rotation_deg as pitch, yaw, roll)
        plus its type and any extra fields (the screw's rotor mesh, diameter, spin)."""
        entry = {"name": name, "type": kind, "position_cm": [round(float(v), 2) for v in location],
                 "rotation_deg": [round(float(v), 3) for v in rotation]}
        entry.update(extra)
        self.sockets.append(entry)

    # --- build ---------------------------------------------------------------------------

    def build(self):
        p = self.p
        hp = p["hull"]
        self.hb = ahull.HullBuild(hp, p.get("deck", {}), self.S, self.rng, self.detail)
        hb = self.hb
        m = hb.m
        hb.build_shell()
        holes = []
        for at, ln, wd in (p.get("deck_kit") or {}).get("hatches", []):
            x = float(m.x(at))
            holes.append((x - ln / 2.0 + 6, x + ln / 2.0 - 6, -wd / 2.0 + 6, wd / 2.0 - 6))
        hb.build_decks(holes)
        hb.build_castle_fronts()
        hb.build_rails()
        self.rail_top_mid = float(m.rail_h)                 # deck edge is z = 0 amidships
        self.keel_mid = float(m.keel(0.5)) - 7.0 - 11.0       # keel beam below the shell
        self._envelopes()
        self._spine_and_suspension()
        self._deckhouses()          # before the cells: the Kittiwake's cells live in its cell house
        self._lift()
        self._galleries()
        self._castle_windows()
        self._gunports()
        self._bow()
        self._rudder()
        self._propulsion()
        self._wings()
        self._masts()
        self._deck_kit()
        self._lights()
        self._asymmetry()
        hull = hb.finish()
        self.parts.insert(0, hull)
        self.anchors = hb.anchors
        self._deck_sockets()
        mesh = merge(self.parts)
        rig = merge(self.rig) if self.rig else Mesh.empty()
        return mesh, rig

    # --- envelopes -------------------------------------------------------------------------

    def _envelopes(self):
        p = self.p
        e = p["envelope"]
        m = self.hb.m
        count = int(e.get("count", 1))
        D = float(e["diameter"])
        flatten = float(e.get("flatten", 0.94))
        gap = float(e["gap"])
        zc = self.rail_top_mid + gap + D / 2.0 * flatten * 0.965
        xc = float(e.get("offset_x", 0.0)) * m.L
        spacing = float(e.get("spacing", 0.0))
        ys = [0.0] if count == 1 else [(-spacing / 2.0 + spacing * k / (count - 1)) for k in range(count)]
        self.envs = []
        for k, y in enumerate(ys):
            ep = copy.deepcopy(e)
            if count > 1 and k > 0:
                ep.pop("patch", None)
            eb = aenv.EnvelopeBuild(ep, (xc, y, zc), self.S, np.random.default_rng(self.seed * 31 + k), self.detail)
            mesh = eb.build()
            self.parts.append(mesh)
            self.envs.append(eb)
            tip = eb.anchors["bridle"]
            self.socket(f"bridle_{k}" if count > 1 else "bridle", "mooring", tip, (0.0, 0.0, 0.0),
                        note="envelope nose mooring cone: run the mast's 3-line bridle to this point")
        self.env_bottom = min(float(eb.m.bottom_z(np.array([0.0]))[0]) for eb in self.envs)

    def _spine_and_suspension(self):
        p = self.p
        sp = p.get("spine") or {}
        su = p.get("suspension") or {}
        hb = self.hb
        m = hb.m
        S = self.S
        kind = sp.get("type", "warren")
        depth = float(sp.get("depth", 70.0))
        self.spine_info = None
        env = self.envs[0]
        x_lo = max(float(m.x(0.12)), env.m.c[0] - env.m.L * 0.38)
        x_hi = min(float(m.x(0.86)), env.m.c[0] + env.m.L * 0.38)
        if kind in ("warren", "saddle") and depth > 0:
            if kind == "saddle" and len(self.envs) > 1:
                # A box truss between the two envelopes' inner bellies.
                truss = self._saddle(x_lo, x_hi, depth)
                self.parts.append(truss)
            else:
                truss, info = aenv.spine_truss(env.m, x_lo, x_hi, depth, max(40.0, depth * 0.9), S("iron"), S("deck") if sp.get("catwalk") else None)
                self.parts.append(truss)
                self.spine_info = info
            self._struts(int(sp.get("struts_per_side", 3)), x_lo, x_hi)
        elif kind == "spar":
            self._cradle()
        # Suspension lines: load band -> chain-plates on the channel below the rail.
        if su.get("type", "load_band_lines") == "load_band_lines":
            self._suspension_lines(float(su.get("spacing", 160.0)), float(su.get("sag", 0.012)), float(su.get("radius", 2.0)))

    def _channel_points(self, spacing):
        """Chain-plate points along the starboard channel (just under the cap rail)."""
        hb = self.hb
        m = hb.m
        t0, t1 = 0.08, 0.93
        xs = np.arange(float(m.x(t0)), float(m.x(t1)), spacing)
        pts, nrms = [], []
        for x in xs:
            t = (x + m.L / 2.0) / m.L
            z = float(m.main_top(t)) - 22.0
            p, n = hb.point_z(t, z, 2.0)
            pts.append(p)
            nrms.append(n)
        return np.array(pts), np.array(nrms)

    def _suspension_lines(self, spacing, sag, radius):
        S = self.S
        pts, nrms = self._channel_points(spacing)
        if not len(pts):
            return
        lines = []
        deadeye = ap.lathe([[0, -5], [11, -5], [11.5, 0], [11, 5], [0, 5]], 10, slot=S("rail"))
        plate = ap.boxes([[0, 0, -30.0]], [4.0, 9.0, 60.0], None, S("iron"))
        channel = []
        mats_de, mats_pl = [], []
        envs = self.envs
        for side in (1.0, -1.0):
            for p0, n0 in zip(pts, nrms):
                base = p0 * [1.0, side, 1.0]
                nn = n0 * [1.0, side, 1.0]
                outer = base + ap.unit(nn * [0, 1, 0]) * 14.0
                if len(envs) > 1:
                    env = envs[-1] if side > 0 else envs[0]
                else:
                    env = envs[0]
                top = env.band_points(np.array([base[0]]), side)[0]
                lines.append(ap.catenary(outer + [0, 0, 10.0], top, sag, 14))
                mats_de.append(ap.matrix(outer + [0, 0, 4.0], ap.z_to([0, side, 0.0], roll_hint=(0, 0, 1))))
                mats_pl.append(ap.matrix(outer, ap.z_to([0, 0, 1.0], roll_hint=(1, 0, 0))))
            # Channel ledge.
            ch = pts * [1.0, side, 1.0] + ap.unit(nrms * [0, side, 0]) * 8.0
            ch[:, 2] -= 2.0
            channel.append(ch)
        if lines:
            self.rig.append(ap.tubes(np.stack(lines), radius, 6, slot=S("rope"), caps=False))
            self.parts.append(ap.instance(deadeye, np.stack(mats_de)))
            self.parts.append(ap.instance(plate, np.stack(mats_pl)))
            for ch in channel:
                if len(ch) >= 2:
                    self.parts.append(ap.sweep(ch[None], ap.rect_profile(18.0, 7.0, 1.0), slot=S("rail"), flat=True))
        # End fans: from the band's ends to the stem head and the stern.
        stem = self.hb.anchors.get("stem_head")
        fans = []
        for env in envs:
            a0, a1 = env.band_range
            for side in (1.0, -1.0):
                for frac in (0.0, 0.08):
                    xb = env.m.c[0] + a1 - frac * env.m.L
                    top = env.band_points(np.array([xb]), side)[0]
                    if stem is not None:
                        fans.append(ap.catenary(stem + [-30.0, side * 10.0, -10.0], top, 0.015, 14))
                for frac in (0.0, 0.06):
                    xb = env.m.c[0] + a0 + frac * env.m.L
                    top = env.band_points(np.array([xb]), side)[0]
                    stern = np.array([float(self.hb.m.x(0.02)), side * float(self.hb.m.half_breadth(0.02)) * 0.8, float(self.hb.m.top(0.02))])
                    fans.append(ap.catenary(stern, top, 0.015, 14))
        if fans:
            self.rig.append(ap.tubes(np.stack(fans), radius * 1.1, 6, slot=S("rope"), caps=False))

    def _struts(self, per_side, x_lo, x_hi):
        """Iron struts with turnbuckles from the spine's lower chord to the bulwark cap."""
        if per_side <= 0:
            return
        hb = self.hb
        m = hb.m
        S = self.S
        xs = np.linspace(x_lo + 0.12 * (x_hi - x_lo), x_hi - 0.12 * (x_hi - x_lo), per_side)
        paths = []
        tbs = []
        for x in xs:
            t = (x + m.L / 2.0) / m.L
            yr = float(m.y_at_z(t, float(m.top(t)), 4.0))
            zr = float(m.top(t)) + 6.0
            if self.spine_info is not None:
                bottom = self.spine_info["bottom"]
                zb = float(np.interp(x, bottom[:, 0], bottom[:, 2]))
                top = np.array([x, 0.0, zb])
            else:
                top = np.array([x, 0.0, self.env_bottom])
            for side in (1.0, -1.0):
                a = np.array([x, side * yr, zr])
                paths.append(ap.resample(np.stack([a, top + [0, side * 20.0, 0]]), 4))
                tbs.append((a * 0.5 + top * 0.5 + [0, side * 10.0, 0], top - a))
        if paths:
            self.parts.append(ap.tubes(np.stack(paths), 4.5, 8, slot=S("iron")))
            tb = ap.lathe([[0, -16], [7.5, -14], [7.5, 14], [0, 16]], 8, slot=S("trim"))
            self.parts.append(ap.instance(tb, np.stack([ap.matrix(c, ap.z_to(d)) for c, d in tbs])))
            # Feet: brass shoes on the cap rail.
            shoe = ap.boxes([[0, 0, 0]], [26.0, 16.0, 8.0], None, S("trim"))
            self.parts.append(ap.instance(shoe, np.stack([ap.matrix(pth[0]) for pth in paths])))

    def _saddle(self, x_lo, x_hi, depth):
        """The Albatross's saddle: a box truss slung between both envelopes' inner bellies."""
        S = self.S
        e0, e1 = self.envs[0], self.envs[-1]
        n = int((x_hi - x_lo) / depth) | 1
        xs = np.linspace(x_lo, x_hi, n)
        y_in = (e1.m.c[1] - e0.m.c[1]) / 2.0
        w = y_in * 0.9
        zb = np.minimum(e0.m.bottom_z(xs - e0.m.c[0]), e1.m.bottom_z(xs - e1.m.c[0]))
        z_top = zb + depth * 0.6
        z_low = zb.min() - depth * 0.4
        chords = []
        for y in (-w, w):
            chords.append(np.stack([xs, np.full(n, y), z_top], 1))
            chords.append(np.stack([xs, np.full(n, y * 0.6), np.full(n, z_low)], 1))
        parts = [ap.tubes(np.stack(chords), 6.0, 8, slot=S("iron"))]
        mem = []
        for i in range(n - 1):
            for y in (-w, w):
                a = np.array([xs[i], y, z_top[i]])
                b = np.array([xs[i + 1], y * 0.6, z_low])
                mem.append(np.stack([a, b]) if i % 2 == 0 else np.stack([[xs[i], y * 0.6, z_low], [xs[i + 1], y, z_top[i + 1]]]))
            mem.append(np.stack([[xs[i], -w * 0.6, z_low], [xs[i], w * 0.6, z_low]]))
            mem.append(np.stack([[xs[i], -w, z_top[i]], [xs[i], w, z_top[i]]]))
        parts.append(ap.tubes(np.stack([ap.resample(mm, 3) for mm in mem]), 4.0, 6, slot=S("iron")))
        # Hangers from each envelope's belly to the top chords.
        hang = []
        for env, y in ((e0, -w), (e1, w)):
            for x in xs[::2]:
                a = env.m.c[0]
                th = math.pi + (0.25 if y < 0 else -0.25)
                pt = env.m.point(np.array([x - a]), np.array([th]))[0]
                hang.append(np.stack([pt, [x, y, float(np.interp(x, xs, z_top))]]))
        parts.append(ap.tubes(np.stack([ap.resample(h, 3) for h in hang]), 3.0, 6, slot=S("iron")))
        parts.append(ap.sweep(np.stack([xs, np.zeros(n), np.full(n, z_low + 8.0)], 1)[None], ap.rect_profile(60.0, 4.0, 0.5), slot=S("deck"), flat=True))
        self.saddle = {"xs": xs, "z_low": float(z_low), "w": w, "z_top": z_top}
        self.spine_info = {"bottom": np.stack([xs, np.zeros(n), np.full(n, z_low)], 1), "z_low": float(z_low)}
        return merge(parts)

    def _cradle(self):
        """The Petrel's wishbone cradle: an ash spar under the envelope, brass hoops round it and
        struts down to the gunwales."""
        hb = self.hb
        m = hb.m
        S = self.S
        env = self.envs[0]
        su = self.p.get("suspension") or {}
        a = np.linspace(-env.m.L * 0.3, env.m.L * 0.3, 12)
        zb = env.m.bottom_z(a)
        spar = np.stack([env.m.c[0] + a, np.zeros(12), zb - 6.0], 1)
        self.parts.append(ap.tube(spar, 6.0, 10, slot=S("spar")))
        hoops = int(su.get("hoops", 2))
        for k in range(hoops):
            ax = (-0.18 + 0.36 * k / max(hoops - 1, 1)) * env.m.L
            th = np.linspace(0.0, 2.0 * np.pi, 48, endpoint=False)
            r = env.m.r_full(np.array([ax]), th)[0] + 3.0
            ring = env.m.point(np.full(48, ax), th, r)
            self.parts.append(ap.sweep(ring[None], ap.rect_profile(9.0, 3.0, 0.8), up=env.m.normal(np.full(48, ax), th)[None],
                                       slot=S("trim"), closed_path=True, caps=False, flat=True))
            xw = env.m.c[0] + ax
            t = float(np.clip((xw + m.L / 2.0) / m.L, 0.05, 0.95))
            yr = float(m.y_at_z(t, float(m.top(t)), 2.0))
            zr = float(m.top(t)) + 3.0
            for side in (1.0, -1.0):
                low = np.array([xw, side * yr, zr])
                hi = env.m.point(np.array([ax]), np.array([math.pi + side * 0.9]))[0]
                self.parts.append(ap.tube(np.stack([low, low * 0.5 + hi * 0.5 + [0, side * 4.0, 0], hi]), 3.2, 8, slot=S("trim")))
        self.spine_info = {"bottom": spar, "z_low": float(spar[:, 2].min())}

    # --- lift ------------------------------------------------------------------------------

    def _lift(self):
        lp = self.p["lift"]
        S = self.S
        n = int(lp.get("cells", 4))
        if n <= 0:
            return
        d, h = float(lp["cell_diameter"]), float(lp["cell_height"])
        cell = kit.aether_cell(d, h, S("cells"), S("trim"), S("copper"))
        place = lp.get("placement", "spine")
        hb = self.hb
        m = hb.m
        mats = []
        if place == "spine_horizontal" and self.spine_info is not None:
            bottom = self.spine_info["bottom"]
            xs = np.linspace(bottom[0, 0], bottom[-1, 0], n + 2)[1:-1]
            for x in xs:
                zb = float(np.interp(x, bottom[:, 0], bottom[:, 2]))
                zt = float(self.envs[0].m.bottom_z(np.array([x - self.envs[0].m.c[0]]))[0])
                zc = (zb + zt) / 2.0 - d * 0.1
                mats.append(ap.matrix((x + h / 2.0, 0.0, zc), ap.z_to([-1.0, 0.0, 0.0])))
        elif place in ("spine_racks", "spine") and self.spine_info is not None:
            racks = int(lp.get("racks", 2))
            per = int(math.ceil(n / racks))
            bottom = self.spine_info["bottom"]
            span = bottom[-1, 0] - bottom[0, 0]
            centres = [bottom[0, 0] + span * (k + 0.5) / racks for k in range(racks)]
            z_low = self.spine_info["z_low"]
            count = 0
            frame_parts = []
            for c in centres:
                xs = c + (np.arange(per) - (per - 1) / 2.0) * d * 1.6
                for x in xs:
                    if count >= n:
                        break
                    mats.append(ap.matrix((x, 0.0, z_low - h - 6.0)))
                    count += 1
                # Rack frame: two rails under the spine with hangers.
                x0, x1 = xs[0] - d, xs[-1] + d
                for y in (-d * 0.7, d * 0.7):
                    frame_parts.append(np.stack([[x0, y, z_low - h - 10.0], [x1, y, z_low - h - 10.0]]))
                    frame_parts.append(np.stack([[x0, y, z_low - h - 10.0], [x0, y * 0.3, z_low]]))
                    frame_parts.append(np.stack([[x1, y, z_low - h - 10.0], [x1, y * 0.3, z_low]]))
            self.parts.append(ap.tubes(np.stack([ap.resample(f, 3) for f in frame_parts]), 3.5, 6, slot=S("trim")))
        elif place == "cell_house" and getattr(self, "cell_house", None) is not None:
            ch = self.cell_house
            xs = np.linspace(ch["x0"], ch["x1"], n + 2)[1:-1]
            for i, x in enumerate(xs):
                y = (-1) ** i * ch["w"] * 0.22
                mats.append(ap.matrix((x, y, ch["z"])))
        elif place == "deck_rack":
            # An A-rack behind the seat.
            t = 0.3
            x = float(m.x(t))
            z = float(m.deck(t)) + 2.0
            for i in range(n):
                y = (i - (n - 1) / 2.0) * d * 1.5
                mats.append(ap.matrix((x, y, z)))
            rack = [np.stack([[x - d, -d * 1.6, z], [x, 0, z + h * 1.05], [x + d, d * 1.6, z]]),
                    np.stack([[x + d, -d * 1.6, z], [x, 0, z + h * 1.05], [x - d, d * 1.6, z]])]
            self.parts.append(ap.tubes(np.stack(rack), 3.0, 6, slot=S("trim")))
        elif place == "saddle" and getattr(self, "saddle", None) is not None:
            sd = self.saddle
            racks = int(lp.get("racks", 2))
            per = int(math.ceil(n / racks))
            xs_all = sd["xs"]
            for r in range(racks):
                y = (-1 if r == 0 else 1) * sd["w"] * 0.25
                xs = np.linspace(xs_all[0] + 0.15 * (xs_all[-1] - xs_all[0]), xs_all[-1] - 0.15 * (xs_all[-1] - xs_all[0]), per)
                for x in xs:
                    mats.append(ap.matrix((x, y, sd["z_low"] - h * 0.55)))
        if mats:
            self.parts.append(ap.instance(cell, np.stack(mats)))
            for i, mt in enumerate(mats):
                self.socket(f"cell_{i}", "light", mt[:3, 3] + mt[:3, 2] * h * 0.5, glow=self.S("cells"))

    # --- superstructure ----------------------------------------------------------------------

    def _galleries(self):
        hp = self.p["hull"]
        st = hp.get("stern") or {}
        tiers = int(st.get("gallery_tiers", 0))
        if tiers <= 0:
            return
        S = self.S
        m = self.hb.m
        n_win = int(st.get("gallery_windows", 5))
        z_top = float(m.top(0.0))
        below = st.get("gallery_below_deck", False)
        tier_h = 230.0
        parts = []
        trans = self.hb.anchors.get("transom")
        if trans is None:
            return
        rake = m.transom_rake
        nrm = ap.unit([-1.0, 0.0, math.tan(rake)])
        for k in range(tiers):
            if below:
                floor = float(m.deck(0.0)) - 40.0 - (k + 1) * tier_h
            else:
                floor = z_top - m.bulwark - 30.0 - (k + 1) * tier_h
            if floor < float(m.keel(0.0)) + 40.0:
                break
            zw = floor + 125.0
            # Transom width at that height.
            sel = trans[np.abs(trans[:, 2] - zw) < 40.0]
            if not len(sel):
                continue
            half = float(np.abs(sel[:, 1]).max()) - 20.0
            if half < 80:
                continue
            x_at = lambda z: -m.L / 2.0 + (z_top - z) * math.tan(rake)
            proj = 70.0 + 20.0 * k
            # Balcony floor and roof.
            parts.append(ap.boxes([[x_at(floor) - proj / 2.0, 0.0, floor]], [proj + 10.0, 2 * half + 30.0, 14.0], None, S("upperworks_trim")))
            parts.append(ap.boxes([[x_at(floor + tier_h - 20) - proj / 2.0 + 8, 0.0, floor + tier_h - 16]], [proj + 24.0, 2 * half + 50.0, 12.0], None, S("gilt")))
            # Balustrade.
            bal_x = x_at(floor) - proj + 4.0
            ny = max(4, int(2 * half / 18.0))
            posts = [[bal_x, y, floor + 7.0] for y in np.linspace(-half, half, ny)]
            post = ap.lathe([[0, 0], [3.5, 0], [4.5, 12], [2.2, 30], [3.5, 52], [3.5, 58], [0, 58]], 8, slot=S("gilt"))
            parts.append(ap.instance(post, np.stack([ap.matrix(pp) for pp in posts])))
            parts.append(ap.boxes([[bal_x, 0.0, floor + 68.0]], [9.0, 2 * half + 6.0, 6.0], None, S("rail")))
            # Windows on the transom wall.
            ws = np.linspace(-half * 0.82, half * 0.82, n_win)
            for y in ws:
                c = np.array([x_at(zw) - 2.0, y, zw])
                parts.append(ahull._framed_opening(c, nrm, 80.0, 120.0, S("gilt"), S("window"), self.rng, arched=True))
            # Pilasters between windows.
            pil = [[x_at(zw) - 4.0, y, floor + tier_h * 0.5] for y in (ws[:-1] + ws[1:]) / 2.0]
            if pil:
                parts.append(ap.boxes(pil, [8.0, 14.0, tier_h - 30.0], None, S("upperworks_trim")))
        # Quarter galleries.
        if st.get("quarter_galleries") and tiers:
            for side in (1.0, -1.0):
                t = 0.05
                for k in range(min(tiers, 2)):
                    z = z_top - 160.0 - k * tier_h
                    p, n = self.hb.point_z(t, z, 0.0)
                    p = p * [1, side, 1]
                    n = n * [1, side, 1]
                    out = ap.unit([0.0, n[1], 0.0])
                    body = ap.bevel_slabs([p + out * 40.0], [190.0, 80.0, 200.0], None, 10.0, S("upperworks_trim"), self.rng)
                    parts.append(body)
                    roof = ap.lathe([[0, 0], [70, 0], [40, 40], [8, 70], [0, 80]], 12, slot=S("gilt"))
                    parts.append(roof.transform(ap.matrix(p + out * 40.0 + [0, 0, 100.0], None, [1.3, 0.6, 1.0])))
                    drop = ap.lathe([[0, -90], [8, -70], [40, -30], [70, 0], [0, 0]], 12, slot=S("gilt"))
                    parts.append(drop.transform(ap.matrix(p + out * 40.0 + [0, 0, -100.0], None, [1.3, 0.6, 1.0])))
                    for dx in (-50.0, 0.0, 50.0):
                        parts.append(ahull._framed_opening(p + out * 81.0 + [dx, 0, 10.0], out, 34.0, 90.0, S("gilt"), S("window"), self.rng))
        if parts:
            self.parts.append(merge(parts))

    def _castle_windows(self):
        """Lit windows and pilasters along the castle walls (above the main bulwark)."""
        m = self.hb.m
        S = self.S
        parts = []
        steps = [(0.0, length, h) for length, h in m.aft_steps] + [(1.0 - length, 1.0, h) for length, h in m.fore_steps]
        for t0, t1, h in steps:
            if h < 140:
                continue
            x0, x1 = float(m.x(t0)), float(m.x(t1))
            xs = np.arange(x0 + 120.0, x1 - 80.0, 170.0)
            for x in xs:
                t = (x + m.L / 2.0) / m.L
                z = float(m.deck(t)) + h * 0.55
                if z > float(m.top(t)) - 30:
                    continue
                p, n = self.hb.point_z(t, z, 1.0)
                if p[1] < 30:
                    continue
                parts.append(ahull._framed_opening(p, n * [1, 1, 0], 50.0, 64.0, S("gilt") if self.p["hull"].get("gilt_castles") else S("trim"),
                                                   S("window"), self.rng))
        if parts:
            star = merge(parts)
            self.parts.append(merge([star, star.copy().mirror("y")]))

    def _deckhouses(self):
        hp = self.p["hull"]
        S = self.S
        m = self.hb.m
        self.cell_house = None
        for dh in hp.get("deckhouses", []) or []:
            at, ln = float(dh["at"]), float(dh["length"]) * m.L
            xc = float(m.x(at))
            zdeck = float(min(m.deck(at - dh["length"] / 2), m.deck(at + dh["length"] / 2), m.deck(at)))
            sunk = float(dh.get("sunk", 0.0))
            h = float(dh["height"])
            width = float(dh.get("width", 0.7)) * m.B
            # Keep the house inside the bulwarks along its length.
            for tt in np.linspace(at - dh["length"] / 2, at + dh["length"] / 2, 9):
                width = min(width, 2.0 * m.y_at_z(float(tt), zdeck + 20.0, 60.0))
            z0 = zdeck - sunk
            z1 = z0 + h
            r = min(60.0, width * 0.25)
            body = ap.pm.extrude(ap.pm.rounded_rect(ln, width, r, 4).points, h, bevel=3.0, bevel_segments=2, slot=S("upperworks"))
            body.translate([xc, 0.0, z0])
            parts = [body]
            # Cornice and base moulding.
            for zz, hh, slot in ((z1 - 6.0, 12.0, S("upperworks_trim")), (zdeck + 6.0, 10.0, S("rail"))):
                ring = ap.pm.extrude(ap.pm.rounded_rect(ln + 12.0, width + 12.0, r + 6.0, 4).points, hh, slot=slot)
                parts.append(ring.translate([xc, 0.0, zz - hh / 2.0]))
            # Roof: a cambered copper roof overhanging the walls.
            nx, ny = 12, 9
            gx = np.linspace(-ln / 2.0 - 20, ln / 2.0 + 20, nx)
            gy = np.linspace(-width / 2.0 - 20, width / 2.0 + 20, ny)
            X, Y = np.meshgrid(gx, gy, indexing="ij")
            Z = z1 + 6.0 + 26.0 * (1.0 - (Y / (width / 2.0 + 20)) ** 2)
            roof = ap.grid(np.stack([xc + X, Y, Z], -1), S("roof"), flip=True)
            parts.append(merge([roof, ap.grid(np.stack([xc + X, Y, Z - 3.0], -1), S("roof"))]))
            # Windows along both sides.
            n_w = int(dh.get("windows", 3))
            arched = dh.get("window", "square") == "arched"
            ww, wh = (70.0, 110.0) if arched else (60.0, 70.0)
            zw = max(z0 + h * 0.55, zdeck + wh * 0.5 + 30.0)
            xs = np.linspace(xc - ln / 2.0 + ln / (2 * n_w), xc + ln / 2.0 - ln / (2 * n_w), n_w)
            for side in (1.0, -1.0):
                for x in xs:
                    parts.append(ahull._framed_opening((x, side * (width / 2.0 + 0.5), zw), (0.0, side, 0.0), ww, wh, S("gilt") if arched else S("trim"),
                                                       S("window"), self.rng, arched=arched))
            # Doors at both ends.
            for side in (1.0, -1.0):
                parts.append(ahull._framed_opening((xc + side * (ln / 2.0 + 0.5), 0.0, zdeck + 95.0), (side, 0.0, 0.0), 80.0, 190.0, S("trim"), S("dark"),
                                                   self.rng, panel=True))
            self.parts.append(merge(parts))
            if dh.get("cell_house"):
                ch_len = ln * 0.55
                ch_w = width * 0.5
                zr = z1 + 30.0
                env_b = self.env_bottom
                ch_h = max(80.0, env_b - zr + 10.0)
                posts = []
                for x in np.linspace(xc - ch_len / 2.0, xc + ch_len / 2.0, 7):
                    for y in (-ch_w / 2.0, ch_w / 2.0):
                        posts.append(np.stack([[x, y, zr], [x, y, zr + ch_h]]))
                hp_ = [ap.tubes(np.stack([ap.resample(pp, 3) for pp in posts]), 4.0, 8, slot=S("trim"))]
                for z in (zr + 4.0, zr + ch_h - 6.0):
                    loop = np.array([[xc - ch_len / 2, -ch_w / 2, z], [xc + ch_len / 2, -ch_w / 2, z], [xc + ch_len / 2, ch_w / 2, z], [xc - ch_len / 2, ch_w / 2, z]])
                    hp_.append(ap.sweep(loop[None], ap.rect_profile(10.0, 10.0, 1.5), slot=S("trim"), closed_path=True, caps=False, flat=True))
                hp_.append(ap.boxes([[xc, 0.0, zr - 4.0]], [ch_len + 20.0, ch_w + 20.0, 12.0], None, S("trim")))
                self.parts.append(merge(hp_))
                self.cell_house = {"x0": xc - ch_len / 2.0, "x1": xc + ch_len / 2.0, "w": ch_w, "z": zr + 4.0}
                lp = self.p["lift"]
                lp["cell_height"] = min(float(lp["cell_height"]), ch_h - 30.0)

    def _gunports(self):
        gp = self.p["hull"].get("gunports") or {}
        n = int(gp.get("per_side", 0))
        if n <= 0:
            return
        S = self.S
        m = self.hb.m
        w, h = (float(v) for v in gp.get("size", [70, 60]))
        span = gp.get("span", [0.2, 0.75])
        z = float(gp.get("z", -95.0))
        armed = int((self.p.get("armament") or {}).get("guns_per_side", 0)) > 0
        lids_open = gp.get("lids", "open") == "open"
        parts = []
        gun = kit.cannon(200.0, S("iron"), S("dark")) if armed else None
        for t in np.linspace(span[0], span[1], n):
            p, nrm = self.hb.point_z(float(t), z, 0.6)
            nrm_h = ap.unit(nrm * [1, 1, 0.3])
            port = ahull._framed_opening(p, nrm_h, w, h, S("trim"), S("dark"), self.rng, panel=True, frame_w=9.0)
            parts.append(port)
            r = ap.z_to(nrm_h, roll_hint=(0.0, 0.0, 1.0))
            up, side = r[:, 0], r[:, 1]
            hinge = p + up * (h / 2.0 + 9.0) + nrm_h * 4.0
            if lids_open:
                lid_dir = ap.unit(up * 0.35 + nrm_h * 0.94)
                c = hinge + lid_dir * (h / 2.0)
                rot = np.stack([side, lid_dir, np.cross(side, lid_dir)], 1)
                parts.append(ap.boxes([c], [w + 6.0, h + 4.0, 6.0], [rot], S("hull_wales")))
            else:
                parts.append(ap.boxes([p + nrm_h * 4.5], [w + 6.0, h + 4.0, 5.0], [np.stack([side, up, nrm_h], 1)], S("hull_wales")))
            if gun is not None:
                g = gun.copy()
                yaw = ap.frame(nrm_h * [1, 1, 0])
                g.transform(ap.matrix(p - nrm_h * 150.0 - up * (h * 0.5 + 4.0), yaw))
                parts.append(g)
        star = merge(parts)
        self.parts.append(merge([star, star.copy().mirror("y")]))
        if armed:
            ch = int((self.p.get("armament") or {}).get("chasers", 0))
            if ch:
                cp = []
                for side in (-1.0, 1.0)[:ch]:
                    t = 0.95
                    zz = float(m.deck_level(t))
                    y = side * max(25.0, float(m.y_at_z(t, zz + 40.0, 40.0)) * 0.5)
                    g = kit.cannon(160.0, S("iron"), S("dark"))
                    g.transform(ap.matrix((float(m.x(t)) - 150.0, y, zz)))
                    cp.append(g)
                self.parts.append(merge(cp))

    def _bow(self):
        p = self.p
        S = self.S
        m = self.hb.m
        stem = self.hb.anchors["stem_head"]
        bs = p.get("bowsprit") or {}
        ln = float(bs.get("length", 0.0)) * m.L
        parts = []
        if ln > 0:
            ang = math.radians(float(bs.get("angle_deg", 14.0)))
            d = np.array([math.cos(ang), 0.0, math.sin(ang)])
            base = stem + [-ln * 0.2, 0.0, -8.0]
            tip = stem + d * ln
            r = max(6.0, m.B * 0.018)
            parts.append(ap.tubes(ap.resample(np.stack([base, tip]), 8)[None], r, 10, slot=S("spar"), scale=np.linspace(1.0, 0.55, 8)[None]))
            parts.append(ap.lathe([[r * 0.6, -6], [r * 1.2, -6], [r * 1.2, 6], [r * 0.6, 6]], 12, slot=S("trim")).transform(ap.matrix(stem + d * ln * 0.45, ap.z_to(d))))
            self.rig.append(ap.tube(ap.catenary(tip, self.hb.anchors.get("forefoot", stem - [0, 0, 200]) + [80, 0, 40], 0.01, 12), 1.8, 6, slot=S("rope")))
            self.bowsprit_tip = tip
        else:
            self.bowsprit_tip = stem
        st = p["hull"].get("stem") or {}
        if st.get("head") == "scroll":
            sc = kit.scroll_head(min(110.0, m.depth * 0.22), S("gilt"))
            parts.append(sc.transform(ap.matrix(stem + [-25.0, 0.0, -50.0])))
        if st.get("head") == "beakhead":
            # Head rails: curved gilt rails from the stem head down to the cutwater either side.
            for side in (1.0, -1.0):
                pts = np.array([[m.L / 2.0 - 260, side * 70.0, float(m.top(0.95)) - 40], [m.L / 2.0 - 60, side * 45.0, float(m.deck(1.0)) - 60],
                                [m.L / 2.0 + 60, side * 15.0, float(m.deck(1.0)) - 160]])
                parts.append(ap.tube(pts, 7.0, 8, slot=S("gilt"), smooth=6))
        fk = (p.get("figurehead") or {}).get("kind", "none")
        if fk and fk != "none":
            size = float((p.get("figurehead") or {}).get("size", 150.0))
            fig = kit.figurehead(fk, size, S("figurehead"), self.slots.get("figurehead_accent"))
            x_tip = m.L / 2.0
            z = float(m.deck(1.0)) - size * 0.55
            tilt = ap.rot("y", -18.0)
            fig.transform(ap.matrix((x_tip + size * 0.08, 0.0, z), tilt))
            parts.append(fig)
        ram = float(st.get("ram", 0.0))
        if ram > 0 and (p.get("armament") or {}).get("ram", False):
            ln_r = ram * m.L
            z = float(m.keel(0.93)) + 20.0
            base_x = m.L / 2.0 - (float(m.deck(1.0)) - z) * math.tan(m.stem_rake) - 10.0
            spike = ap.lathe([[0.0, 0.0], [26.0, 0.0], [30.0, 15.0], [22.0, ln_r * 0.4], [9.0, ln_r * 0.85], [0.0, ln_r]], 16, slot=S("iron") if self.p.get("livery") == "pirate" else S("trim"))
            parts.append(spike.transform(ap.matrix((base_x, 0.0, z), ap.z_to([1.0, 0.0, -0.05]), [1.0, 0.7, 1.0])))
        if parts:
            self.parts.append(merge(parts))

    def _rudder(self):
        c = self.p.get("control") or {}
        if not c.get("rudder"):
            return
        S = self.S
        m = self.hb.m
        sp = self.hb.anchors["sternpost"]
        bottom_z = float(m.keel(0.05)) - float(c.get("rudder_depth", 80.0))
        chord = max(60.0, 0.055 * m.L)
        x = sp[0][0] - 4.0
        z0, z1 = bottom_z, float(m.deck(0.03)) - 20.0
        zs = np.linspace(z0, z1, 10)
        lead = np.stack([np.full(10, x), np.zeros(10), zs], 1)
        cs = chord * (1.0 - 0.45 * (zs - z0) / (z1 - z0))
        trail = lead - np.stack([cs, np.zeros(10), np.zeros(10)], 1)
        trail[:, 2] += np.linspace(chord * 0.25, 0.0, 10)
        grid = np.stack([lead, lead * 0.5 + trail * 0.5, trail], 1)
        thick = max(8.0, chord * 0.07)
        star = ap.grid(grid + [0, thick / 2.0, 0], S("hull_topsides"))
        port = ap.grid(grid - [0, thick / 2.0, 0], S("hull_topsides"), flip=True)
        edge = ap.tube(np.vstack([trail[::-1], lead[:1]]), thick / 2.0, 6, slot=S("hull_topsides"))
        parts = [star, port, edge]
        hinges = [[x - chord * 0.12, 0.0, z] for z in np.linspace(z0 + 0.15 * (z1 - z0), z1 - 0.15 * (z1 - z0), 4)]
        parts.append(ap.boxes(hinges, [chord * 0.3, thick + 3.0, max(4.0, chord * 0.06)], None, S("trim")))
        self.parts.append(merge(parts))
        self.socket("rudder", "hinge", (x, 0.0, (z0 + z1) / 2.0), (0.0, 0.0, 0.0), axis="Z")

    # --- propulsion --------------------------------------------------------------------------

    def _propulsion(self):
        pp = self.p.get("propulsion") or {}
        index = {"L": 0, "R": 0, "C": 0}
        for sc in pp.get("screws", []) or []:
            mount = sc.get("mount", "outrigger")
            D = float(sc["diameter"])
            blades = int(sc.get("blades", 4))
            ducted = bool(sc.get("duct", False))
            tractor = bool(sc.get("tractor", False))
            key = (int(round(D)), blades)
            if mount in ("stern_post", "stern_pylon"):
                sides = [0.0]
            else:
                sides = [1.0, -1.0]
            for side in sides:
                hub, axis_dir, parts = self._mount_screw(mount, sc, side, D, ducted, tractor)
                self.parts.append(parts)
                tag = "C" if side == 0 else ("R" if side > 0 else "L")
                name = f"prop_{tag}{index[tag]}"
                index[tag] += 1
                rot = ap.frame(axis_dir)
                self.socket(name, "screw", hub, ap.rotator_from_matrix(rot), axis="X", diameter_cm=D, blades=blades,
                            spin=1 if side >= 0 else -1, screw_key=list(key))
                self.screws.append(key)

    def _mount_screw(self, mount, sc, side, D, ducted, tractor):
        """Builds the static mount (outrigger, nacelle, duct, sponson, pylon) for one screw.
        Returns (hub location, the rotor's +X direction (spinner side), mesh)."""
        S = self.S
        hb = self.hb
        m = hb.m
        parts = []
        reach = float(sc.get("reach", 0.8))
        at = float(sc.get("at", 0.5))
        if mount == "outrigger":
            tier = int(sc.get("tier", 0))
            t = at
            z_mount = float(m.main_top(t)) - 70.0 - tier * 210.0
            p_hull, n = hb.point_z(t, z_mount, -4.0)
            out_y = float(p_hull[1]) + D * 0.5 + reach * D
            sweep = math.radians(float(sc.get("sweep_deg", 0.0)))
            end = np.array([p_hull[0] - math.tan(sweep) * (out_y - p_hull[1]), out_y, z_mount + 20.0 + tier * 40.0])
            strut_from, _ = hb.point_z(t, z_mount - min(220.0, m.Dk * 0.4), -4.0)
            beam = kit.outrigger(p_hull, end, max(18.0, D * 0.08), S("iron"), S("trim"), strut_from=strut_from)
            nac, r_n, L_n = kit.nacelle(D, S("copper"), S("trim"))
            nac.translate(end)
            parts += [beam, nac]
            x_hub = end[0] + (L_n * 0.5 + 6.0 if tractor else -(L_n * 0.5 + 6.0))
            hub = np.array([x_hub, end[1], end[2]])
            axis_dir = np.array([1.0, 0.0, 0.0]) if tractor else np.array([-1.0, 0.0, 0.0])
            if ducted:
                dct = kit.duct(D, D * float(sc.get("duct_chord", 0.18)), S("copper"), S("trim"), 3, S("iron"), r_n)
                parts.append(dct.translate(hub))
        elif mount == "bow_quarter":
            t = at
            z_mount = float(m.main_top(t)) - 40.0
            p_hull, n = hb.point_z(t, z_mount, -4.0)
            arm_len = D * 0.5 + 60.0
            end = p_hull + np.array([0.0, arm_len, 30.0])
            beam = kit.outrigger(p_hull, end, max(14.0, D * 0.07), S("iron"), S("trim"))
            pivot = ap.lathe([[0, -20], [D * 0.1, -20], [D * 0.1, 20], [0, 20]], 12, slot=S("trim"))
            parts += [beam, pivot.translate(end)]
            nac, r_n, L_n = kit.nacelle(D, S("copper"), S("trim"), length=D * 0.6)
            parts.append(nac.translate(end))
            hub = end + [L_n * 0.5 + 6.0, 0, 0]
            axis_dir = np.array([1.0, 0.0, 0.0])
            if ducted:
                dct = kit.duct(D, D * float(sc.get("duct_chord", 0.22)), S("copper"), S("trim"), 3, S("iron"), r_n)
                parts.append(dct.translate(hub))
        elif mount == "sponson":
            t = at
            chord = D * float(sc.get("duct_chord", 0.4))
            z = float(m.deck(t)) - 110.0
            p_hull, n = hb.point_z(t, z, 0.0)
            R = D / 2.0 + max(4.0, 0.015 * D)
            centre = np.array([p_hull[0], p_hull[1] + R + 24.0, z])
            dct = kit.duct(D, chord, S("hull_wales"), S("trim"), 4, S("iron"), D * 0.12)
            parts.append(dct.translate(centre))
            # Fairing: a lofted web from the hull side to the drum.
            web_pts = []
            for dx in np.linspace(-chord * 0.45, chord * 0.45, 6):
                tt = float(np.clip(t + dx / m.L, 0.0, 1.0))
                ph, _ = hb.point_z(tt, z, -6.0)
                web_pts.append(np.stack([ph + [0, 0, R * 0.55], centre + [dx, -R * 0.85, R * 0.4], centre + [dx, -R * 0.85, -R * 0.4],
                                         ph + [0, 0, -R * 0.55]]))
            web = np.stack(web_pts)
            parts.append(ap.grid(web, S("hull_wales"), flip=True))
            parts.append(ap.grid(web - [0, 0, 0], S("hull_wales")))
            # A walkway with a rail over the drum.
            top = centre + [0.0, 0.0, R + 14.0]
            parts.append(ap.boxes([top], [chord + 40.0, R * 1.3, 8.0], None, S("deck")))
            hub_n, r_n, L_n = kit.nacelle(D * 0.7, S("copper"), S("trim"), length=chord * 0.8)
            parts.append(hub_n.translate(centre))
            hub = centre + [chord * 0.15, 0, 0]
            axis_dir = np.array([1.0, 0.0, 0.0])
        elif mount == "stern_post":
            sp = hb.anchors["sternpost"]
            z = float(m.keel(0.06)) + D * 0.15
            shaft = np.array([sp[0][0], 0.0, z])
            nac, r_n, L_n = kit.nacelle(D, S("copper"), S("trim"), length=D * 0.5)
            nac.translate(shaft + [-L_n * 0.3, 0, 0])
            parts.append(nac)
            hub = shaft + [-L_n * 0.8 - 6.0, 0, 0]
            axis_dir = np.array([-1.0, 0.0, 0.0])
            bracket = ap.tube(np.stack([shaft + [-L_n * 0.3, 0, 0], shaft + [-L_n * 0.3, 0, float(m.keel(0.04)) - z + 60.0]]), D * 0.04, 8, slot=S("iron"))
            parts.append(bracket)
            if ducted:
                parts.append(kit.duct(D, D * 0.2, S("copper"), S("trim"), 3, S("iron"), r_n).translate(hub))
        elif mount == "stern_pylon":
            z_top = float(m.top(0.0))
            x0 = -m.L / 2.0
            base = np.array([x0 + 25.0, 0.0, z_top - 20.0])
            centre = np.array([x0 - D * 0.35, 0.0, z_top + D * 0.45])
            parts.append(ap.tube(np.stack([base, base * 0.5 + centre * 0.5 + [0, 0, 10], centre]), max(6.0, D * 0.05), 10, slot=S("iron")))
            nac, r_n, L_n = kit.nacelle(D, S("copper"), S("trim"), length=D * 0.55)
            parts.append(nac.translate(centre))
            hub = centre + [-L_n * 0.5 - 4.0, 0, 0]
            axis_dir = np.array([-1.0, 0.0, 0.0])
            if ducted:
                parts.append(kit.duct(D, D * 0.32, S("copper"), S("trim"), 4, S("iron"), r_n).translate(hub + [L_n * 0.12, 0, 0]))
        else:
            raise ValueError(f"unknown screw mount '{mount}'")
        mesh = merge(parts)
        if side < 0 and mount not in ("stern_post", "stern_pylon"):
            mesh.mirror("y")
            hub = hub * [1.0, -1.0, 1.0]
        return hub, axis_dir, mesh

    # --- wings and masts --------------------------------------------------------------------

    def _wings(self):
        pp = self.p.get("propulsion") or {}
        S = self.S
        m = self.hb.m
        k_index = {"L": 0, "R": 0, "C": 0}
        for wing in pp.get("sail_wings", []) or []:
            mount = wing.get("mount", "hull")
            span = float(wing.get("span", 400.0))
            edge = wing.get("edge", "scalloped")
            if self.p.get("livery") == "pirate" and wing.get("tatter_for_pirate", True):
                edge = "tattered"
            ribs = int(wing.get("ribs", 5))
            fan = float(wing.get("fan_deg", 80.0))
            billow = float(wing.get("billow", 0.08))
            if mount == "dorsal_mast":
                continue   # built with the mast
            for side in (1.0, -1.0):
                if mount == "hull":
                    t = float(wing.get("at", 0.5))
                    z = float(m.main_top(t)) - 10.0
                    hinge, n = self.hb.point_z(t, z, 12.0)
                    hinge = hinge * [1, side, 1]
                    el = math.radians(float(wing.get("elevation_deg", 25.0)))
                    sw = math.radians(float(wing.get("sweep_deg", 30.0)))
                    out = np.array([-math.sin(sw), side * math.cos(sw) * math.cos(el), math.sin(el) * math.cos(sw)])
                    a = ap.unit([-1.0, side * 0.25, -0.15])
                    b = ap.unit(out)
                    lengths = span * (0.55 + 0.45 * np.sin(np.linspace(0.25, np.pi - 0.25, ribs)))
                    mesh, tips = kit.fan_wing(hinge, a, b, ribs, fan, lengths, billow, edge, S("sail"), S("spar"), self.rng,
                                              rib_radius=max(3.0, span * 0.012), start_deg=fan * 0.1)
                elif mount == "spine":
                    t = float(wing.get("at", 0.5))
                    x = float(m.x(t))
                    env = self.envs[0]
                    th = math.pi + side * 1.15
                    hinge = env.m.point(np.array([x - env.m.c[0]]), np.array([th]))[0]
                    droop = math.radians(float(wing.get("droop_deg", 20.0)))
                    out = ap.unit([0.0, side * math.cos(droop), -math.sin(droop)])
                    a = ap.unit([-1.0, side * 0.4, -0.1])
                    lengths = np.full(ribs, span)
                    lengths[0] *= 0.85
                    lengths[-1] *= 0.92
                    mesh, tips = kit.fan_wing(hinge, a, out, ribs, fan, lengths, billow, edge, S("sail"), S("spar"), self.rng,
                                              rib_radius=4.5, start_deg=40.0)
                elif mount == "dorsal":
                    t = float(wing.get("at", 0.6))
                    x = float(m.x(t))
                    env = self.envs[0]
                    th = side * -0.55
                    hinge = env.m.point(np.array([x - env.m.c[0]]), np.array([th]), lift=10.0)[0]
                    out = ap.unit([0.0, side * 0.78, 0.62])
                    a = ap.unit([-1.0, side * 0.1, 0.25])
                    lengths = span * (0.55 + 0.45 * np.sin(np.linspace(0.25, np.pi - 0.25, ribs)))
                    mesh, tips = kit.fan_wing(hinge, a, out, ribs, fan, lengths, billow, edge, S("sail"), S("spar"), self.rng,
                                              rib_radius=6.0, start_deg=-5.0)
                else:
                    raise ValueError(f"unknown sail-wing mount '{mount}'")
                self.parts.append(mesh)
                tag = "R" if side > 0 else "L"
                self.socket(f"wing_{tag}{k_index[tag]}", "hinge", hinge, (0.0, 0.0, 0.0), note="sail-wing hinge (fold pivot)")
                k_index[tag] += 1

    def _masts(self):
        pp = self.p.get("propulsion") or {}
        S = self.S
        for k, mt in enumerate(pp.get("masts", []) or []):
            env = self.envs[0]
            if mt.get("at") == "envelope":
                x = env.m.c[0] + float(mt.get("x", 0.0)) * env.m.L
                base = env.m.point(np.array([x - env.m.c[0]]), np.array([0.0]))[0] - [0, 0, 6.0]
            else:
                base = np.array([0.0, 0.0, 0.0])
            h = float(mt.get("height", 500.0))
            rake = float(mt.get("rake_deg", 10.0))
            mesh, top = kit.mast(base, h, rake, max(7.0, h * 0.016), S("spar"))
            self.parts.append(mesh)
            # A collar plate on the envelope.
            self.parts.append(ap.lathe([[0, 0], [30, 0], [26, 6], [12, 10], [0, 10]], 16, slot=S("trim")).translate(base))
            # Lateen sail-wing on the mast.
            for wing in pp.get("sail_wings", []) or []:
                if wing.get("mount") != "dorsal_mast":
                    continue
                span = float(wing.get("span", 600.0))
                tack = base + (top - base) * 0.12 + [span * 0.18, 0, 0]
                yard_dir = ap.unit([-0.82, 0.0, 0.57])
                foot_dir = ap.unit([-1.0, 0.0, 0.02])
                edge = "tattered" if self.p.get("livery") == "pirate" else wing.get("edge", "straight")
                mesh, tips = kit.fan_wing(tack, foot_dir, yard_dir, 4, math.degrees(math.acos(float(np.dot(foot_dir, yard_dir)))),
                                          [span * 0.62, span * 0.72, span * 0.86, span], 0.06, edge, S("sail"), S("spar"), self.rng, rib_radius=4.0)
                self.parts.append(mesh)
                self.rig.append(ap.tube(ap.catenary(tips[-1], top, 0.02, 10), 1.5, 6, slot=S("rope")))
            # Pennant at the masthead.
            pl = float(mt.get("pennant", 0.0))
            if pl > 0:
                self.parts.append(aenv.pennant(top + [0, 0, -10.0], pl, max(40.0, pl * 0.07), S("pennant"), self.rng, direction=(-1.0, 0.0, -0.06)))
            # Stays to the envelope.
            for frac in (-0.25, 0.25):
                a = env.m.point(np.array([x - env.m.c[0] + frac * env.m.L * 0.5]), np.array([0.0]))[0]
                self.rig.append(ap.tube(ap.catenary(top, a, 0.01, 10), 1.4, 6, slot=S("rope")))
            for side in (1.0, -1.0):
                a = env.m.point(np.array([x - env.m.c[0]]), np.array([side * -1.1]))[0]
                self.rig.append(ap.tube(ap.catenary(top, a, 0.01, 10), 1.4, 6, slot=S("rope")))
            self.socket(f"pennant_{k}", "pennant", top, (0.0, 0.0, 0.0))

    # --- deck kit, lights, asymmetry -----------------------------------------------------------

    def _deck_kit(self):
        dk = self.p.get("deck_kit") or {}
        S = self.S
        m = self.hb.m
        rng = self.rng
        parts = []
        occupied = []

        def free(x, y, r):
            for (ox, oy, orr) in occupied:
                if math.hypot(x - ox, y - oy) < r + orr:
                    return False
            return True

        def deck_z(t):
            return float(m.deck_level(t))

        for at, ln, wd in dk.get("hatches", []):
            x = float(m.x(at))
            parts.append(kit.hatch(ln, wd, S("rail"), S("iron"), rng).translate([x, 0.0, deck_z(at)]))
            occupied.append((x, 0.0, max(ln, wd) * 0.55))
        # Helm on the aftmost deck.
        t_helm = 0.1
        for length, h in self.hb.m.aft_steps:
            t_helm = min(length * 0.45, 0.12)
        if dk.get("wheel"):
            x = float(m.x(t_helm))
            parts.append(kit.ship_wheel(110.0 if m.L > 2000 else 90.0, S("rail"), S("trim")).translate([x, 0.0, deck_z(t_helm)]))
            parts.append(kit.binnacle(S("trim"), S("lamp")).translate([x + 120.0, 0.0, deck_z(t_helm)]))
            occupied.append((x, 0.0, 120.0))
        if dk.get("tiller"):
            x = float(m.x(0.04))
            z = deck_z(0.04) + 40.0
            parts.append(ap.tube(np.array([[x - 30, 0, z + 20], [x + 90, 0, z + 25]]), 3.5, 8, slot=S("rail")))
        if dk.get("seat"):
            x = float(m.x(0.42))
            parts.append(ap.boxes([[x, 0.0, deck_z(0.42) + 40.0]], [36.0, 2 * m.y_at_z(0.42, deck_z(0.42) + 40.0, 4.0), 5.0], None, S("rail")))
        if dk.get("capstan"):
            t = 0.8 if not self.hb.m.fore_steps else 1.0 - self.hb.m.fore_steps[0][0] - 0.06
            x = float(m.x(t))
            if free(x, 0.0, 150):
                parts.append(kit.capstan(80.0, S("rail"), S("iron")).translate([x, 0.0, deck_z(t)]))
                occupied.append((x, 0.0, 150.0))
        # Crates and barrels in clusters near the bulwarks.
        crate_t = kit.crate((90.0, 70.0, 60.0), S("cargo"), S("iron"), rng)
        barrel_t = kit.barrel(90.0, 30.0, S("cargo"), S("iron"))
        placed = 0
        tries = 0
        mats_c, mats_b = [], []
        n_c, n_b = int(dk.get("crates", 0)), int(dk.get("barrels", 0))
        while (placed < n_c + n_b) and tries < 400:
            tries += 1
            t = rng.uniform(0.18, 0.82)
            if self.hb.m.castle(t) > 1.0:
                continue
            z = deck_z(t)
            hw = m.y_at_z(t, z + 10.0, 60.0)
            if hw < 80:
                continue
            side = rng.choice([-1.0, 1.0])
            y = side * rng.uniform(hw * 0.55, hw * 0.95)
            x = float(m.x(t))
            if not free(x, y, 70.0) or self._in_deckhouse(x, y):
                continue
            occupied.append((x, y, 60.0))
            rot = ap.rot("z", rng.uniform(-15, 15))
            if placed < n_c:
                mats_c.append(ap.matrix((x, y, z), rot))
                if rng.random() < 0.35:
                    mats_c.append(ap.matrix((x + rng.uniform(-8, 8), y, z + 60.0), ap.rot("z", rng.uniform(-30, 30)), 0.8))
            else:
                mats_b.append(ap.matrix((x, y, z), rot))
            placed += 1
        if mats_c:
            parts.append(ap.instance(crate_t, np.stack(mats_c), "random", rng))
        if mats_b:
            parts.append(ap.instance(barrel_t, np.stack(mats_b), "random", rng))
        # Breather vents (teal vapour sockets).
        for i in range(int(dk.get("vents", 0))):
            t = 0.25 + 0.5 * (i + 0.5) / max(int(dk.get("vents", 0)), 1)
            x = float(m.x(t))
            y = (1 if i % 2 else -1) * m.y_at_z(t, deck_z(t) + 10.0, 60.0) * 0.6
            if self._in_deckhouse(x, y):
                y = (1 if i % 2 else -1) * m.y_at_z(t, deck_z(t) + 10.0, 30.0) * 0.85
            parts.append(kit.breather_vent(120.0, S("copper"), S("trim")).translate([x, y, deck_z(t)]))
            self.socket(f"vent_{i}", "vapour", (x, y, deck_z(t) + 130.0), (0.0, 0.0, 0.0), note="teal breather vapour (Niagara)")
        # Deck lamps.
        for i in range(int(dk.get("deck_lamps", 0))):
            t = 0.22 + 0.56 * (i // 2) / max(int(dk.get("deck_lamps", 0)) // 2 - 1, 1)
            side = 1.0 if i % 2 else -1.0
            z = deck_z(t)
            y = side * (m.y_at_z(t, z + 20.0, 14.0) - 4.0)
            x = float(m.x(t))
            lamp = kit.lamp_post(150.0, S("lamp"), S("trim"), S("iron"))
            parts.append(lamp.translate([x, y, z]))
            self.socket(f"lantern_deck_{i}", "light", (x, y, z + 150.0 - 18.0), (0.0, 0.0, 0.0), colour="warm")
        # Mail-bag nets (Tern) slung outside the hull under the deckhouse.
        for i in range(int(dk.get("mail_nets", 0))):
            side = 1.0 if i % 2 else -1.0
            t = 0.2
            p, n = self.hb.point_z(t, float(m.deck(t)) - 30.0, 30.0)
            bag = kit.cargo_net(110.0, S("rope"), S("cargo"), S("iron"), rng, hook_height=40.0)
            parts.append(bag.translate(p * [1, side, 1] + [0, side * 50.0, 30.0]))
        # Derrick on a king post (Cormorant).
        der = dk.get("derrick")
        if der:
            t = float(der.get("at", 0.65))
            x = float(m.x(t))
            z = deck_z(t)
            hgt = min(float(der.get("height", 1000.0)) * 0.45, self.env_bottom - z - 60.0)
            post_top = np.array([x, 0.0, z + hgt])
            parts.append(ap.tubes(ap.resample(np.array([[x, 0, z], post_top]), 4)[None], 16.0, 12, slot=S("spar"), scale=np.linspace(1.0, 0.7, 4)[None]))
            side = float(der.get("side", -1))
            boom_len = float(der.get("height", 1000.0)) * 0.75
            heel = np.array([x, 0.0, z + 120.0])
            tip = heel + np.array([-boom_len * 0.35, side * boom_len * 0.85, boom_len * 0.32])
            parts.append(ap.tubes(ap.resample(np.stack([heel, tip]), 5)[None], 11.0, 10, slot=S("spar"), scale=np.linspace(1.0, 0.6, 5)[None]))
            self.rig.append(ap.tube(ap.catenary(post_top, tip, 0.01, 10), 2.0, 6, slot=S("rope")))
            hang = tip - [0, 0, 380.0]
            self.rig.append(ap.tube(np.stack([tip, tip * 0.5 + hang * 0.5, hang]), 1.8, 6, slot=S("rope")))
            parts.append(kit.cargo_net(200.0, S("rope"), S("cargo"), S("iron"), rng, hook_height=20.0).translate(hang))
            block = ap.lathe([[0, -14], [10, -12], [10, 12], [0, 14]], 10, slot=S("iron"))
            parts.append(block.translate(tip - [0, 0, 16]))
        # Cargo nets slung under the belly (Cormorant, Albatross merchant fit).
        n_nets = int(dk.get("cargo_nets", 0))
        if n_nets:
            ts = np.linspace(0.35, 0.65, n_nets)
            for i, t in enumerate(ts):
                x = float(m.x(t))
                zk = float(m.keel(t))
                d = 240.0
                net = kit.cargo_net(d, S("rope"), S("cargo"), S("iron"), rng, hook_height=60.0)
                ring = np.array([x, 0.0, zk - 110.0])
                parts.append(net.translate(ring))
                for side in (1.0, -1.0):
                    p, n = self.hb.point_z(t, float(m.deck(t)) - 120.0, 4.0)
                    self.rig.append(ap.tube(ap.catenary(p * [1, side, 1], ring + [0, 0, 6.0], 0.005, 10), 2.2, 6, slot=S("rope")))
        # Cargo booms (Albatross merchant fit): two booms topped up from the main deck.
        for i in range(int(dk.get("booms", 0))):
            t = 0.42 + 0.2 * i
            x = float(m.x(t))
            z = deck_z(t)
            side = 1.0 if i % 2 else -1.0
            heel = np.array([x, side * 60.0, z + 80.0])
            tip = heel + np.array([200.0, side * 620.0, 280.0])
            parts.append(ap.tubes(ap.resample(np.stack([heel, tip]), 5)[None], 10.0, 10, slot=S("spar"), scale=np.linspace(1.0, 0.6, 5)[None]))
            self.rig.append(ap.tube(np.stack([tip, tip - [0, 0, 160], tip - [0, 0, 320]]), 1.8, 6, slot=S("rope")))
            parts.append(ap.lathe([[0, -14], [10, -12], [10, 12], [0, 14]], 10, slot=S("iron")).translate(tip - [0, 0, 330]))
        # Swivel guns on the rail (Tern) and on the Skua's catwalk.
        sw = int((self.p.get("armament") or {}).get("swivels", 0))
        if sw:
            t = 0.9
            z = deck_z(t)
            parts.append(kit.swivel_gun(S("iron"), S("rail")).translate([float(m.x(t)), 0.0, z]))
        spine_sw = int((self.p.get("spine") or {}).get("swivels", 0))
        if spine_sw and self.spine_info is not None:
            bottom = self.spine_info["bottom"]
            xs = np.linspace(bottom[0, 0], bottom[-1, 0], spine_sw + 2)[1:-1]
            for i, x in enumerate(xs):
                z = float(np.interp(x, bottom[:, 0], bottom[:, 2]))
                g = kit.swivel_gun(S("iron"), S("rail"))
                g.transform(ap.matrix((x, 0.0, z - 110.0), ap.rot("z", 90.0 if i % 2 else -90.0)))
                parts.append(g)
        if parts:
            self.parts.append(merge(parts))

    def _in_deckhouse(self, x, y):
        m = self.hb.m
        for dh in self.p["hull"].get("deckhouses", []) or []:
            xc = float(m.x(dh["at"]))
            ln = float(dh["length"]) * m.L
            w = float(dh.get("width", 0.7)) * m.B
            if abs(x - xc) < ln / 2.0 + 60 and abs(y) < w / 2.0 + 60:
                return True
        return False

    def _lights(self):
        lt = self.p.get("lights") or {}
        S = self.S
        m = self.hb.m
        for i, ln in enumerate(lt.get("lanterns", []) or []):
            at = ln.get("at", "stern")
            glow_role = ln.get("glow", "lamp")
            size = float(ln.get("size", 45.0))
            lan = kit.lantern(size, S(glow_role), S("trim"))
            bracket_len = 60.0
            if at == "bow":
                anchor = self.hb.anchors["stem_head"] + [10.0, 0, 40.0]
                pos = anchor + [bracket_len, 0, 0]
            elif at == "stern" or at == "stern_top":
                pos = np.array([-m.L / 2.0 - 40.0, 0.0, float(m.top(0.0)) + (90.0 if at == "stern_top" else 60.0)])
                anchor = pos + [bracket_len, 0, 0]
            elif at in ("stern_port", "stern_starboard"):
                side = -1.0 if at == "stern_port" else 1.0
                y = float(m.half_breadth(0.0)) * 0.9 * side
                pos = np.array([-m.L / 2.0 - 50.0, y, float(m.top(0.0)) + 30.0])
                anchor = pos + [bracket_len, 0, 0]
            elif at in ("side_port", "side_starboard"):
                side = -1.0 if at == "side_port" else 1.0
                t = 0.62
                p, n = self.hb.point_z(t, float(m.top(t)), 2.0)
                anchor = p * [1, side, 1] + [0, 0, 10.0]
                pos = anchor + [0, side * bracket_len, 0]
            elif at == "masthead_bow":
                base = self.hb.anchors["stem_head"] - [40.0, 0, 0]
                top = base + [0, 0, 260.0]
                self.parts.append(ap.tube(np.stack([base, top]), 6.0, 8, slot=S("spar")))
                anchor = top
                pos = top + [bracket_len * 0.6, 0, 0]
            elif at == "masthead_stern":
                base = np.array([-m.L / 2.0 + 40.0, 0.0, float(m.top(0.0))])
                top = base + [0, 0, 300.0]
                self.parts.append(ap.tube(np.stack([base, top]), 6.0, 8, slot=S("spar")))
                self.parts.append(aenv.pennant(top + [0, 0, -10], 260.0, 50.0, S("pennant"), self.rng))
                anchor = top
                pos = top + [-bracket_len * 0.6, 0, 0]
            else:
                continue
            self.parts.append(ap.tube(np.stack([anchor, pos + [0, 0, 4.0]]), 2.5, 6, slot=S("iron")))
            self.parts.append(lan.translate(pos))
            colour = "aether" if glow_role == "cells" else "warm"
            self.socket(f"lantern_{i}", "light", pos - [0, 0, size * 0.55], (0.0, 0.0, 0.0), colour=colour)

    def _asymmetry(self):
        kind = self.p.get("asymmetry")
        S = self.S
        m = self.hb.m
        if kind == "boat":
            # A boat on davits on the port quarter.
            t = 0.22
            ln = min(520.0, 0.14 * m.L)
            boat = kit.dinghy(ln, S("rail"), S("trim"), S("belly"), self.rng)
            p, n = self.hb.point_z(t, float(m.top(t)), 0.0)
            y = -(float(p[1]) + 90.0)
            z = float(m.top(t)) - 60.0
            boat.translate([float(m.x(t)), y, z])
            self.parts.append(boat)
            for dx in (-ln * 0.35, ln * 0.35):
                base = np.array([float(m.x(t)) + dx, -float(p[1]) + 4.0, float(m.top(t))])
                arm, tip = kit.davit(170.0, -95.0, S("iron"))
                arm.translate(base)
                self.parts.append(arm)
                self.rig.append(ap.tube(np.stack([base + tip, base + tip - [0, 0, 60.0], [base[0], y, z + 70.0]]), 1.5, 6, slot=S("rope")))
        elif kind == "side_lamp":
            p, n = self.hb.point_z(0.6, float(m.top(0.6)), 2.0)
            lan = kit.lantern(30.0, S("lamp"), S("trim"))
            pos = p + [0, 30.0, 10.0]
            self.parts.append(ap.tube(np.stack([p + [0, 0, 6], pos + [0, 0, 3]]), 1.6, 6, slot=S("iron")))
            self.parts.append(lan.translate(pos))
            self.socket("lantern_side", "light", pos - [0, 0, 16.0], (0.0, 0.0, 0.0), colour="warm")
        # "patch" and "swivel" are built by the envelope and the deck kit.

    def _deck_sockets(self):
        m = self.hb.m
        brow = (self.p["hull"].get("brow") or {})
        t = float(brow.get("at", 0.5))
        z = float(m.deck(t))
        y = float(m.y_at_z(t, z + 20.0, 0.0))
        S = self.S
        if brow:
            # Fold-out brass brows: a short railed plank either side.
            parts = []
            for side in (1.0, -1.0):
                base = np.array([float(m.x(t)), side * (y + 4.0), z + 4.0])
                end = base + [0, side * 140.0, -6.0]
                parts.append(ap.boxes([(base + end) / 2.0], [120.0, 140.0, 6.0], None, S("trim")))
                for dx in (-58.0, 58.0):
                    pts = np.stack([base + [dx, 0, 0], end + [dx, 0, 0]])
                    posts = [p + [0, 0, 0] for p in ap.resample(pts, 3)]
                    parts.append(ap.tubes(np.stack([ap.resample(np.stack([pp, pp + [0, 0, 100]]), 2) for pp in posts]), 2.5, 6, slot=S("trim")))
                    parts.append(ap.tube(pts + [0, 0, 100.0], 2.5, 6, slot=S("trim")))
                self.socket("gangway_R" if side > 0 else "gangway_L", "gangway", end, (0.0, 90.0 * side, 0.0),
                            note="outer end of the fold-out brow at deck height")
            self.parts.append(merge(parts))
        else:
            for side in (1.0, -1.0):
                self.socket("gangway_R" if side > 0 else "gangway_L", "gangway", (float(m.x(t)), side * (y + 10.0), z + float(m.bulwark)),
                            (0.0, 90.0 * side, 0.0), note="boarding point over the rail amidships")
        self.socket("deck_centre", "deck", (0.0, 0.0, float(m.deck(0.5))), (0.0, 0.0, 0.0))


# ================================================================================== metrics

def measure(ship, mesh):
    """The brief's ratios measured on the built geometry."""
    p = ship.p
    m = ship.hb.m
    lo, hi = mesh.bounds()
    loa = float(hi[0] - lo[0])
    height = float(hi[2] - lo[2])
    env = ship.envs[0].m
    a = np.linspace(-env.L / 2.0, env.L / 2.0, 400)
    env_d_v = float(env.radius(a).max() * 2.0 * env.flatten)
    env_d = float(env.D)
    hull_h = float(m.rail_h - m.keel(0.5)) + 7.0 + 11.0
    gap = float(ship.env_bottom - m.rail_h)
    twin = len(ship.envs) > 1
    skiff = m.L < 1000
    ratios = {
        "loa_cm": round(loa, 1),
        "overall_height_cm": round(height, 1),
        "envelope_to_hull_length": round(env.L / m.L, 3),
        "envelope_fineness": round(env.L / env_d, 3),
        "envelope_diameter_to_hull_height": round(env_d / hull_h, 3),
        "gap_to_envelope_diameter": round(gap / env_d, 3),
        "hull_height_to_length": round(hull_h / m.L, 3),
        "beam_to_length": round(m.B / m.L, 3),
        "overall_height_to_length": round(height / loa, 3),
        "hull_height_cm": round(hull_h, 1),
        "gap_cm": round(gap, 1),
        "envelope_vertical_diameter_cm": round(env_d_v, 1),
    }
    screws = [s for s in ship.sockets if s["type"] == "screw"]
    if screws:
        ratios["propeller_diameter_to_hull_length"] = round(max(s["diameter_cm"] for s in screws) / m.L, 3)
    rules = {}
    try:
        bp = _blueprint()
        rules = bp.airships.get("galeport_brief", {}).get("proportions", {})
    except Exception:
        pass
    warnings, errors = [], []

    def check(key, rule_key):
        rule = rules.get(rule_key)
        if rule and key in ratios and not rule[0] - 1e-6 <= ratios[key] <= rule[1] + 1e-6:
            warnings.append(f"{key} {ratios[key]} outside the brief's {rule[0]}-{rule[1]}")

    check("envelope_to_hull_length", "envelope_to_hull_length_twin" if twin else "envelope_to_hull_length_skiff" if skiff else "envelope_to_hull_length")
    check("envelope_fineness", "envelope_fineness_skiff" if skiff else "envelope_fineness")
    if not twin:
        check("envelope_diameter_to_hull_height", "envelope_diameter_to_hull_height")
    check("gap_to_envelope_diameter", "gap_to_envelope_diameter")
    check("hull_height_to_length", "hull_height_to_length")
    check("overall_height_to_length", "overall_height_to_length")
    check("beam_to_length", "beam_to_length")
    check("propeller_diameter_to_hull_length", "propeller_diameter_to_hull_length")
    fail_gap = rules.get("gap_to_envelope_diameter_fail", 0.35)
    if ratios["gap_to_envelope_diameter"] > fail_gap:
        errors.append(f"gap/diameter {ratios['gap_to_envelope_diameter']} above the hard limit {fail_gap}")
    fail_h = rules.get("hull_height_to_length_fail", 0.15)
    if ratios["hull_height_to_length"] < fail_h:
        errors.append(f"hull height/length {ratios['hull_height_to_length']} below the hard limit {fail_h}")
    # The three-value stack: envelope, topsides, belly at least 0.15 apart in OKLab L (pirates invert it).
    try:
        from .. import palette
        ls = {}
        for role in ("envelope", "hull_topsides", "belly"):
            fam = palette.family(ship.slots[role])
            ls[role] = float(color.linear_to_oklab(fam["base_color"])[0])
        ratios["value_stack_L"] = {k: round(v, 3) for k, v in ls.items()}
        if p.get("livery") != "pirate":
            vals = sorted(ls.values())
            if min(b - a for a, b in zip(vals, vals[1:])) < 0.15 - 1e-6:
                warnings.append(f"value stack {ratios['value_stack_L']} has bands closer than 0.15 L")
    except Exception as error:  # palette or colour helpers unavailable
        warnings.append(f"value stack not checked ({error})")
    return ratios, warnings, errors


# ================================================================================ generator

def _screw_assets(prefix, keys, slots):
    out = []
    for i, (d, blades) in enumerate(keys):
        rotor = kit.screw_rotor(float(d), int(blades), slots["trim"], slots["trim"])
        ap.bake_colors(rotor, 7, ao_small=max(4.0, d * 0.03), ao_large=max(10.0, d * 0.2), large_samples=200000)
        out.append((f"{prefix}_Screw{i}", rotor, (d, blades)))
    return out


def build_ship(spec_name, seed, spec_params):
    params = resolve_params(spec_params)
    ship = Ship(params, seed)
    mesh, rig = ship.build()
    split = bool((params.get("rigging") or {}).get("split", False))
    if not split and rig.n_faces:
        mesh = merge([mesh, rig])
        rig = Mesh.empty()
    if not (params.get("lod") or {}).get("bake", True):
        return params, ship, mesh, rig
    D = float(params["envelope"]["diameter"])
    age = float(np.clip(params.get("age", 0.35), 0.0, 1.0))
    # Grime: vertical streaks (noise stretched along Z) scaled by age, heavier on the hull's
    # lower half and the envelope's belly.
    from ..noise import Noise
    pos = mesh.positions
    streak = Noise(seed + 17).fbm3(pos * np.array([1.0 / 45.0, 1.0 / 45.0, 1.0 / 600.0]), 1.0, 3)
    low = 1.0 - ap.smoothstep(-ship.hb.m.Dk, 0.0, pos[:, 2])
    belly = (pos[:, 2] > ship.rail_top_mid) & (pos[:, 2] < ship.env_bottom + 0.3 * D)
    grime = age * np.clip(0.35 + 0.9 * streak, 0.0, 1.0) * (0.45 + 0.55 * np.maximum(low, belly.astype(float)))
    ap.bake_colors(mesh, seed, ao_small=30.0, ao_large=max(150.0, 0.35 * D), wear_gain=1.0, grime=grime,
                   cavity_gain=0.4 + 0.8 * age)
    if rig.n_faces:
        ap.bake_colors(rig, seed, ao_small=10.0, ao_large=60.0)
    return params, ship, mesh, rig


def build_slipway(spec, p):
    """The hull alone on the slipway: frames (25 x 30 cm at 60 cm), ribbands, planking from the
    keel up to `slipway.completion` with a ragged top edge, deck beams, keel blocks, shores,
    staging on trestles, a steam box and a timber stack. Same frame as the finished ship."""
    sw = p.get("slipway") or {}
    rng = np.random.default_rng(spec.seed)
    slots = livery_slots(p)
    S = slots.get
    hp = copy.deepcopy(p["hull"])
    hp["sheathing"] = {"type": "none"}
    hp["paint"] = []
    hb = ahull.HullBuild(hp, p.get("deck", {}), lambda r: slots[r], rng, 1.0)
    hb.completion = float(sw.get("completion", 0.45))
    m = hb.m
    hb._planks()
    hb._keel_and_stem()
    parts = []
    # Frames: square-sectioned ribs following the sections, inside the planking.
    spacing = float(sw.get("frame_spacing", 60.0))
    fw, fd = (float(v) for v in sw.get("frame", [25.0, 30.0]))
    frames = []
    for x in np.arange(-m.L / 2.0 + 40.0, m.L / 2.0 - 30.0, spacing):
        t = (x + m.L / 2.0) / m.L
        if m.half_breadth(t) < 25.0:
            continue
        sec = m.section(t, 40)
        pts = np.stack([np.full(40, x), sec[:, 0], sec[:, 1]], 1)
        d = np.gradient(sec, axis=0)
        n2 = ap.unit(np.stack([d[:, 1], -d[:, 0]], 1))
        pts[:, 1] -= n2[:, 0] * (fd / 2.0 + 5.0)
        pts[:, 2] -= n2[:, 1] * (fd / 2.0 + 5.0)
        full = np.vstack([(pts * [1, -1, 1])[::-1], pts[1:]])
        frames.append(ap.resample(full, 60))
    parts.append(ap.sweep(np.stack(frames), ap.rect_profile(fd, fw, 1.5), up=np.array([1.0, 0.0, 0.0]), slot=S("rail"), flat=True,
                          values=rng.random(len(frames))))
    # Ribbands over the unplanked frames, every 80 cm of girth.
    i_mid = hb.station_index(0.5)
    girth = float(np.linalg.norm(np.diff(hb.grid[i_mid], axis=0), axis=1).sum())
    rows = np.arange(hb.completion + 0.08, 0.98, 80.0 / max(girth, 1.0))
    rib = []
    for sg in rows:
        sv = sg * hb.s_main
        pos, nrm = hb.at(np.arange(len(hb.ts)), sv[:, None])
        rib.append(ap.resample(pos[:, 0] + nrm[:, 0] * 5.0, 80))
    if rib:
        ribs = np.stack(rib)
        parts.append(ap.sweep(np.vstack([ribs, ribs * [1, -1, 1]]), ap.rect_profile(15.0, 10.0, 1.0), slot=S("rail"), flat=True))
    # Deck beams across the frame heads.
    beams = []
    for x in np.arange(-m.L / 2.0 + 70.0, m.L / 2.0 - 90.0, spacing * 2):
        t = (x + m.L / 2.0) / m.L
        z = float(m.deck(t)) - 12.0
        y = float(m.y_at_z(t, z, 12.0))
        if y > 30:
            beams.append(np.stack([[x, -y, z], [x, y, z]]))
    if beams:
        parts.append(ap.sweep(np.stack([ap.resample(b, 2) for b in beams]), ap.rect_profile(20.0, 15.0, 1.0), slot=S("rail"), flat=True))
    # Ground, keel blocks, shores, staging, steam box and timber stack.
    zk = float(m.keel(0.5)) - 18.0
    ground = zk - 40.0
    blocks = [[x, 0.0, zk - 20.0] for x in np.arange(-m.L * 0.42, m.L * 0.4, 150.0)]
    parts.append(ap.bevel_slabs(blocks, [40.0, 120.0, 40.0], None, 2.0, S("cargo"), rng))
    shores = []
    for x in np.arange(-m.L * 0.38, m.L * 0.38, 200.0):
        t = (x + m.L / 2.0) / m.L
        p_, n_ = hb.point_z(t, float(m.deck(t)) - 0.45 * m.Dk, 2.0)
        for side in (1.0, -1.0):
            top = p_ * [1, side, 1]
            foot = np.array([x, side * (top[1] + 0.9 * (top[2] - ground)), ground])
            shores.append(np.stack([foot, top]))
    parts.append(ap.sweep(np.stack([ap.resample(s_, 3) for s_ in shores]), ap.rect_profile(14.0, 14.0, 1.0), slot=S("cargo"), flat=True))
    for side in (1.0, -1.0):
        for h in (150.0, 300.0):
            z = ground + h
            t_vals = np.linspace(0.12, 0.85, 7)
            ys = [float(m.y_at_z(t, min(z, float(m.deck(t))), 0.0)) for t in t_vals]
            y = side * (max(ys) + 55.0)
            x0, x1 = float(m.x(0.1)), float(m.x(0.86))
            parts.append(ap.bevel_slabs([[(x0 + x1) / 2.0, y, z], [(x0 + x1) / 2.0, y + side * 32.0, z]], [x1 - x0, 30.0, 5.0], None, 0.8, S("deck"), rng))
            legs = []
            for x in np.linspace(x0 + 30, x1 - 30, 6):
                for dy in (-10.0, 42.0):
                    legs.append(np.stack([[x, y + side * dy, ground], [x, y + side * dy, z - 3.0]]))
            parts.append(ap.sweep(np.stack([ap.resample(l_, 2) for l_ in legs]), ap.rect_profile(8.0, 8.0, 0.8), slot=S("cargo"), flat=True))
    box_c = np.array([m.L * 0.15, m.B * 1.4, ground + 90.0])
    parts.append(ap.bevel_slabs([box_c], [500.0, 60.0, 60.0], None, 2.0, S("dark"), rng))
    parts.append(ap.tube(np.array([box_c + [180, 0, 30], box_c + [180, 0, 160]]), 7.0, 10, slot=S("copper")))
    legs = [np.stack([box_c + [dx, dy, -30], [box_c[0] + dx, box_c[1] + dy, ground]]) for dx in (-220.0, 220.0) for dy in (-25.0, 25.0)]
    parts.append(ap.sweep(np.stack([ap.resample(l_, 2) for l_ in legs]), ap.rect_profile(8.0, 8.0, 0.8), slot=S("iron"), flat=True))
    stack = []
    for layer in range(5):
        for k in range(6 - layer // 2):
            stack.append([-m.L * 0.25, -m.B * 1.5 + k * 34.0 + layer * 8.0, ground + 12.0 + layer * 24.0])
    parts.append(ap.bevel_slabs(stack, [600.0, 30.0, 22.0], None, 1.2, S("cargo"), rng))
    star = merge(hb.parts)
    mesh = merge([star, star.copy().mirror("y")] + hb.center_parts + parts)
    ap.bake_colors(mesh, spec.seed, ao_small=30.0, ao_large=200.0, cavity_gain=0.6)
    extras = {"class": p["class"], "slipway": True, "completion": hb.completion, "ground_z_cm": round(ground, 2),
              "sockets": [{"name": "deck_centre", "type": "deck", "position_cm": [0.0, 0.0, 0.0], "rotation_deg": [0.0, 0.0, 0.0]},
                          {"name": "ground", "type": "ground", "position_cm": [0.0, 0.0, round(ground, 2)], "rotation_deg": [0.0, 0.0, 0.0]}],
              "frame": "the finished ship's frame (deck edge amidships at the origin); the slipway ground is at ground_z_cm"}
    name = spec.name if spec.name.startswith("Airship_") else f"Airship_{p['class'].capitalize()}_Frame"
    return [Asset(name, mesh, nanite=True, collision="convex", pivot="world", kit=KIT, preview=False, extras=extras,
                  sockets=ue_sockets(extras["sockets"]))]


def build(spec, params):
    p = resolve_params(spec.params)
    if p.get("slipway"):
        return build_slipway(spec, p)
    name = spec.name if spec.name.startswith("Airship_") else asset_name(p)
    _, ship, mesh, rig = build_ship(spec.name, spec.seed, spec.params)
    composite = with_rotors(mesh, ship.sockets, ship.slots["trim"])
    ratios, warnings, errors = measure(ship, composite)
    target = int((p.get("lod") or {}).get("target_tris", 1_500_000))
    if mesh.n_faces > target:
        warnings.append(f"{mesh.n_faces:,} triangles above lod.target_tris {target:,}")
    if errors:
        raise RuntimeError(f"{spec.name}: " + "; ".join(errors))
    # Rotors: shared per class (the standard livery's screws) unless this variant changes them.
    cls = p["class"].capitalize()
    std = class_params(p["class"])
    std_keys = sorted(set(_screw_keys(std)))
    keys = sorted(set(ship.screws))
    emit = p.get("emit_screws")
    prefix = f"Airship_{cls}" if keys == std_keys else name
    if emit is None:
        emit = (p.get("livery") == std.get("livery") and not p.get("variant_name")) or keys != std_keys
    key_to_name = {tuple(k): f"{prefix}_Screw{i}" for i, k in enumerate(keys)}
    for s in ship.sockets:
        if s["type"] == "screw":
            s["mesh"] = f"/ShadowGodsArt/Meshes/{KIT}/SM_{key_to_name[tuple(s.pop('screw_key'))]}"
    extras = {
        "class": p["class"], "livery": p.get("livery"), "seed": spec.seed,
        "frame": "bow +X, starboard +Y, up +Z; origin at the deck's edge amidships (AddAirship's frame)",
        "socket_rotation": "rotation_deg is Unreal's FRotator [pitch, yaw, roll]; screws spin about their local X",
        "sockets": ship.sockets,
        "ratios": ratios,
        "warnings": warnings,
        "brief_loa_cm": p.get("loa_brief_cm"), "brief_height_cm": p.get("height_brief_cm"),
        "rigging_split": rig.n_faces > 0,
    }
    assets = [Asset(name, mesh, nanite=True, collision=p.get("collision", "complex"), pivot="world", kit=KIT,
                    preview=False, extras=extras, sockets=ue_sockets(ship.sockets))]
    if rig.n_faces:
        assets.append(Asset(f"{name}_Rig", rig, nanite=False, collision="none", pivot="world", kit=KIT, preview=False,
                            extras={"parent": f"SM_{name}", "cull_distance_m": 250}))
    if emit:
        for rotor_name, rotor, key in _screw_assets(prefix, keys, ship.slots):
            assets.append(Asset(rotor_name, rotor, nanite=True, collision="none", pivot="center", kit=KIT, preview=False,
                                extras={"diameter_cm": key[0], "blades": key[1], "spin_axis": "X", "pivot": "hub centre on the shaft"}))
    return assets


def ue_sockets(sockets):
    """The static-mesh sockets the importer creates: name, position, rotation, tag = type."""
    return [{"name": s["name"], "position_cm": s["position_cm"], "rotation_deg": s["rotation_deg"], "tag": s["type"]} for s in sockets]


def rotor_matrix(socket):
    """The 4x4 placing a rotor (built spinner +X) at a screw socket."""
    pitch, yaw, roll = (math.radians(v) for v in socket.get("rotation_deg", socket.get("rotation")))
    x = np.array([math.cos(pitch) * math.cos(yaw), math.cos(pitch) * math.sin(yaw), math.sin(pitch)])
    r = ap.frame(x)
    if abs(roll) > 1e-9:
        r = r @ ap.rot("x", math.degrees(roll))
    return ap.matrix(socket.get("position_cm", socket.get("location")), r)


def with_rotors(mesh, sockets, slot):
    """The ship mesh plus every rotor at its socket (for previews and overall measurements)."""
    parts = [mesh]
    cache = {}
    for s in sockets:
        if s.get("type") != "screw":
            continue
        key = (int(round(s["diameter_cm"])), int(s["blades"]))
        if key not in cache:
            cache[key] = kit.screw_rotor(float(key[0]), key[1], slot, slot)
        parts.append(ap.instance(cache[key], rotor_matrix(s)[None]))
    return merge(parts)


def _screw_keys(params):
    keys = []
    for sc in (params.get("propulsion") or {}).get("screws", []) or []:
        n = 1 if sc.get("mount") in ("stern_post", "stern_pylon") else 2
        keys += [(int(round(float(sc["diameter"]))), int(sc.get("blades", 4)))] * n
    return keys


# ================================================================================== previews

GLOW_PREVIEW = {"Glow_Aether": (0.35, 1.9, 1.55), "Glow_Candle": (2.2, 1.25, 0.5), "Glow_Ember": (2.4, 0.75, 0.18)}
SKY = ((0.16, 0.30, 0.62), (0.56, 0.62, 0.72))


def fit_camera(mesh, yaw, pitch, fov, aspect, margin=1.08, target=None):
    """An orbit camera at (yaw, pitch) whose view just holds the mesh (sampled vertices)."""
    from .. import preview as pv
    pts = mesh.positions[:: max(1, mesh.n_vertices // 40000)]
    lo, hi = pts.min(axis=0), pts.max(axis=0)
    centre = (lo + hi) / 2.0 if target is None else np.asarray(target, np.float64)
    dist = float(np.linalg.norm(hi - lo))
    # The preview camera's fov is horizontal (render() scales by the image width).
    tan_h = math.tan(math.radians(fov) / 2.0)
    tan_v = tan_h / aspect
    for _ in range(4):
        cam = pv.Camera.orbit(centre, dist, yaw, pitch, fov)
        rel = pts - cam.position
        z = np.maximum(rel @ cam.forward, 1.0)
        need = max(np.abs(rel @ cam.right / z).max() / tan_h, np.abs(rel @ cam.up / z).max() / tan_v)
        dist *= need * margin
        # Recentre on the projected extents.
        cam = pv.Camera.orbit(centre, dist, yaw, pitch, fov)
        rel = pts - cam.position
        z = np.maximum(rel @ cam.forward, 1.0)
        sx, sy = rel @ cam.right / z, rel @ cam.up / z
        centre = centre + cam.right * (sx.max() + sx.min()) / 2.0 * float(np.median(z)) + cam.up * (sy.max() + sy.min()) / 2.0 * float(np.median(z))
    return pv.Camera.orbit(centre, dist, yaw, pitch, fov)


def sky_gradient(width, height, top=(58, 98, 160), mid=(150, 176, 206), horizon=(226, 214, 192)):
    """An sRGB sky: deep blue at the top through pale blue to a warm haze at the bottom."""
    t = np.linspace(0.0, 1.0, height)[:, None]
    top, mid, horizon = (np.asarray(c, np.float64) for c in (top, mid, horizon))
    upper = top + (mid - top) * np.clip(t / 0.55, 0.0, 1.0)
    col = np.where(t < 0.55, upper, mid + (horizon - mid) * np.clip((t - 0.55) / 0.45, 0.0, 1.0) ** 0.8)
    return np.broadcast_to(col[:, None, :], (height, width, 3))


def render_on_sky(mesh, cam, width, height, ss, light, slot_colors=None, shadow_resolution=4096):
    """Render over black and over white with one shared shadow map, recover each pixel's
    coverage from the difference, and composite the ship onto sky_gradient()."""
    from .. import preview as pv
    sun = light.world_dirs(cam)[0][0]
    shadow = pv.ShadowMap(mesh, sun, shadow_resolution)
    a = pv.render(mesh, cam, width, height, ss, lighting=light, background=((0.0, 0.0, 0.0), (0.0, 0.0, 0.0)), shadows=shadow,
                  slot_colors=slot_colors).astype(np.float64)
    b = pv.render(mesh, cam, width, height, ss, lighting=light, background=((1.0, 1.0, 1.0), (1.0, 1.0, 1.0)), shadows=shadow,
                  slot_colors=slot_colors).astype(np.float64)
    white = float(np.median(b[0, :, :]))           # what a pure white background maps to
    uncovered = np.clip((b - a).mean(axis=2, keepdims=True) / max(white, 1.0), 0.0, 1.0)
    out = a + uncovered * sky_gradient(width, height)
    return np.clip(out + 0.5, 0, 255).astype(np.uint8)


def hero_render(mesh, width=1600, height=900, ss=2, yaw=38.0, pitch=7.0, fov=30.0):
    from .. import preview as pv
    cam = fit_camera(mesh, yaw, pitch, fov, width / height, 1.06)
    light = pv.Lighting.outdoor(sun_bearing_deg=yaw + 60.0, sun_elevation_deg=34.0)
    light.sky = np.array([0.30, 0.36, 0.46])
    light.ground = np.array([0.16, 0.13, 0.10])
    return render_on_sky(mesh, cam, width, height, ss, light, _glow_colors(mesh))


def _glow_colors(mesh):
    return {k: v for k, v in GLOW_PREVIEW.items() if k in mesh.slot_names}


def ship_sheet(mesh, title, size=640, ss=2, ratios=None):
    """Four views (starboard side, bow 3/4, stern 3/4 from above, bow-on) on a sky gradient."""
    from PIL import Image, ImageDraw
    from .. import preview as pv
    lo, hi = mesh.bounds()
    views = [("Starboard side", 90.0, 2.0), ("Bow 3/4", 35.0, 10.0), ("Stern 3/4 from above", 145.0, 26.0), ("Bow-on", 0.0, 4.0)]
    tiles = []
    for label, yaw, pitch in views:
        cam = fit_camera(mesh, yaw, pitch, 30.0, 1.0, 1.08)
        light = pv.Lighting.outdoor(sun_bearing_deg=yaw + 55.0, sun_elevation_deg=35.0)
        light.sky = np.array([0.30, 0.36, 0.46])
        img = Image.fromarray(render_on_sky(mesh, cam, size, size, ss, light, _glow_colors(mesh), 3072))
        ImageDraw.Draw(img).text((10, 8), label, fill=(250, 250, 245), font=pv._font(max(12, size // 30)))
        tiles.append(img)
    header = max(30, size // 14)
    sheet = Image.new("RGB", (size * 2, size * 2 + header), (20, 21, 24))
    for i, tile in enumerate(tiles):
        sheet.paste(tile, ((i % 2) * size, header + (i // 2) * size))
    ext = hi - lo
    text = f"{title}   {mesh.n_faces:,} tris   {ext[0] / 100:.1f} x {ext[1] / 100:.1f} x {ext[2] / 100:.1f} m"
    if ratios:
        text += (f"   env/hull {ratios['envelope_to_hull_length']}  L/D {ratios['envelope_fineness']}  gap/D {ratios['gap_to_envelope_diameter']}"
                 f"  hullH/L {ratios['hull_height_to_length']}")
    ImageDraw.Draw(sheet).text((10, 8), text, fill=(235, 235, 235), font=pv._font(max(12, header // 2)))
    return sheet


def preview_mesh(asset, assets=()):
    """The ship as the game will show it: the hull mesh, its rigging (when split) and every
    rotor at its socket."""
    parts = [asset.mesh] + [a.mesh for a in assets if a.name == f"{asset.name}_Rig"]
    trim = next((n for n in asset.mesh.slot_names if n.startswith("Metal_Brass")), "Metal_Brass")
    return with_rotors(merge(parts), asset.extras["sockets"], trim)


def _preview(spec, params, assets, out_dir):
    from .. import preview as pv
    written = []
    for asset in assets:
        if asset.extras.get("sockets") is None:
            continue
        folder = Path(out_dir) / (asset.kit or spec.kit)
        full = preview_mesh(asset, assets)
        sheet = ship_sheet(full, asset.name, 640, 2, asset.extras.get("ratios"))
        written.append(pv.save_png(sheet, folder / f"{asset.name}_sheet.png"))
        written.append(pv.save_png(hero_render(full), folder / f"{asset.name}_hero.png"))
    return written


generator("airship", DEFAULTS, "Galeport airships: hull loft, gored envelopes, spine, cells, screws, wings, deck kit "
          "(class presets from the blueprint)", preview=_preview)(build)
