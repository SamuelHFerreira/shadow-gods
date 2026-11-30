"""Slot colours for previews and glTF material factors, from the style blueprint when present.

Material slots are named after blueprint material families ("Rock", "Wood_Tarred", ...). When
sgde.blueprint is importable, load_blueprint().family(name) supplies the linear base colour,
roughness, metallic and the Unreal material instance name. Without it (or for an unknown
family) every slot falls back to a neutral grey, so nothing here depends on the blueprint.
"""
import functools

NEUTRAL_GREY = (0.18, 0.18, 0.18)

# Landform previews mix these layers by vertex colour: (blueprint family, fallback linear colour).
LANDFORM_LAYERS = {
    "Grass": ("Ground_AutumnMeadow", (0.105, 0.085, 0.045)),   # tawny autumn meadow and scrub
    "Rock": ("Stone_Rock", (0.16, 0.155, 0.15)),
    "Snow": ("Snow", (0.78, 0.80, 0.84)),
    "Forest": ("Foliage_Conifer", (0.035, 0.05, 0.035)),        # spruce and fir
    "Forest_Autumn": ("Foliage_Autumn", (0.13, 0.055, 0.02)),   # oak, beech and birch in rust and copper
    "Forest_Larch": ("Foliage_BeechCopper", (0.20, 0.12, 0.025)),  # larch and birch gold
}


@functools.lru_cache(maxsize=1)
def _blueprint():
    try:
        from sgde.blueprint import load_blueprint  # provided by the blueprint work; optional here
        return load_blueprint()
    except Exception:  # missing module, missing files or a malformed blueprint: fall back
        return None


@functools.lru_cache(maxsize=None)
def family(name):
    """Look and Unreal hints for a slot: base_color (linear), roughness, metallic, ue_material,
    texture_set, tile_cm, edge_wear, grime, emissive (linear or None), tags and known (False when
    the blueprint is missing or doesn't define the family)."""
    bp = _blueprint()
    if bp is not None:
        try:
            fam = bp.family(name)
            if fam is not None:
                emissive = getattr(fam, "emissive", None)
                tile = getattr(fam, "tile_cm", None)
                return {
                    "base_color": tuple(float(c) for c in fam.base_color)[:3],
                    "roughness": float(getattr(fam, "roughness", 0.8)),
                    "metallic": float(getattr(fam, "metallic", 0.0)),
                    "ue_material": getattr(fam, "ue_material", None),
                    "texture_set": getattr(fam, "texture_set", None),
                    "tile_cm": float(tile) if tile else None,
                    "edge_wear": float(getattr(fam, "edge_wear", 0.0) or 0.0),
                    "grime": float(getattr(fam, "grime", 0.0) or 0.0),
                    "emissive": tuple(float(c) for c in emissive) if emissive else None,
                    "tags": tuple(str(t) for t in getattr(fam, "tags", ()) or ()),
                    "known": True,
                }
        except Exception:
            pass
    return {"base_color": NEUTRAL_GREY, "roughness": 0.8, "metallic": 0.0, "ue_material": None, "texture_set": None,
            "tile_cm": None, "edge_wear": 0.0, "grime": 0.0, "emissive": None, "tags": (), "known": False}


def landform_layer(name):
    family_name, fallback = LANDFORM_LAYERS[name]
    fam = family(family_name)
    return fam["base_color"] if fam["known"] else fallback


def material_factors(slot_names):
    """glTF material factors per slot."""
    return {name: family(name) for name in slot_names}


def blueprint_available():
    return _blueprint() is not None
