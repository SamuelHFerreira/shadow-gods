"""
Read-only probe for the 2026-11 material upgrade (Game/Docs/art-pipeline.md, "Rebuilding the plugin
after the 2026-11 recalibration"). Loads the plugin's masters, instances and a few SGDE meshes and
logs what the rebuild produced; nothing is modified or saved.

    UnrealEditor-Cmd.exe <art root>/Builder/ArtBuilder.uproject -run=pythonscript
        -script="<this file>" -unattended -nullrhi -nosplash -nop4 -log=probe_materials.log
    with UE_ADDITIONAL_PLUGIN_PATHS=<art root>/Plugins (rebuild_all.bat does this).

Every line starts with "[probe]"; the last one is "[probe] RESULT: OK" or "[probe] RESULT: n problem(s)".
"""

import json
import os

import unreal

MOUNT = "/ShadowGodsArt"
MAT_DIR = MOUNT + "/Materials"
TEX_DIR = MOUNT + "/Textures"
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
PROBLEMS = []

SURFACE_SCALARS = ("UVScale", "NormalStrength", "RoughnessScale", "MetallicScale", "Porosity", "WetRoughness",
                   "EmissiveDay", "EmissiveNight", "DyeAmount", "DyeValueMatch", "ValueScale", "MacroStrength",
                   "DetailStrength", "VertexMaskAmount", "MossAmount", "DustAmount", "SnowAmount", "PuddleAmount")
SURFACE_VECTORS = ("Color", "EmissiveColor", "DyeColor")
KIT_SCALARS = ("UVScale", "WearStrength", "WearThreshold", "GrimeStrength", "DirtStrength", "VariationStrength",
               "AOStrength", "MetallicBias", "WearBreakup", "MossAmount", "Porosity", "WetRoughness")
SWITCHES = ("UseMacro", "UseDetail", "UseHeight")
MPC_SCALARS = ("NightFactor", "Wetness", "Puddles", "RainIntensity", "Lightning", "WindStrength", "Snow", "SnowLineZ", "Dust")
NEW_SETS = ("Limestone_PaleAshlar", "Limestone_PaleNatural", "Plaster_Whitewash", "Copper_Verdigris", "Metal_Brass",
            "Canvas_Sailcloth", "Envelope_Fabric", "Wood_HullPlanks", "Rope_Hemp", "Rock_Strata", "Snow_Drift", "Glass_Leaded")
# Family: texture set its MI_SGDE_ instance should now sample.
KIT_SETS = {"Metal_Brass": "Metal_Brass", "Metal_Gilt": "Metal_Brass", "Metal_Copper": "Metal_Brass",
            "Cloth_Envelope": "Envelope_Fabric", "Cloth_Canvas": "Canvas_Sailcloth", "Wood_HullOak": "Wood_HullPlanks",
            "Plaster_Whitewash": "Plaster_Whitewash", "Copper_Verdigris": "Copper_Verdigris", "Rope_Hemp": "Rope_Hemp",
            "Paint_NavyWale": "Wood_HullPlanks"}
ROOT = os.environ.get("SHADOWGODS_ART_ROOT", "J:/ShadowGodsArt").replace("\\", "/")
# Expected Nanite fallback errors (ue/import_meshes.py): tight where the fallback is the collision.
FALLBACK_ERROR = float(os.environ.get("SGDE_NANITE_FALLBACK_ERROR", "0.5"))
COLLISION_FALLBACK_ERROR = float(os.environ.get("SGDE_NANITE_COLLISION_FALLBACK_ERROR", "0.05"))


def log(message):
    unreal.log("[probe] " + message)


def problem(message):
    PROBLEMS.append(message)
    unreal.log_warning("[probe] PROBLEM: " + message)


def load(path):
    return EAL.load_asset(path) if EAL.does_asset_exist(path) else None


def names(values):
    return {str(value) for value in (values or [])}


def reads_world(material):
    for expression in MEL.get_material_expressions(material) or []:
        if isinstance(expression, unreal.MaterialExpressionCollectionParameter):
            collection = expression.get_editor_property("collection")
            if collection and collection.get_name() == "MPC_SG_World":
                return True
    return False


def stats(material):
    try:
        s = MEL.get_statistics(material)
        return (f"ps {s.num_pixel_shader_instructions} instr, vs {s.num_vertex_shader_instructions}, "
                f"{s.num_samplers} samplers, {s.num_pixel_texture_samples} ps texture samples")
    except Exception as error:
        return f"statistics unavailable ({error})"


def probe_master(name, scalars, vectors, usages=()):
    material = load(f"{MAT_DIR}/{name}")
    if not material:
        problem(f"{name} missing")
        return None
    log(f"{name}: {stats(material)}; reads MPC_SG_World: {reads_world(material)}")
    if not reads_world(material):
        problem(f"{name} does not read MPC_SG_World")
    have_scalars = names(MEL.get_scalar_parameter_names(material))
    have_vectors = names(MEL.get_vector_parameter_names(material))
    have_switches = names(MEL.get_static_switch_parameter_names(material))
    for missing in sorted(set(scalars) - have_scalars):
        problem(f"{name}: scalar parameter {missing} missing")
    for missing in sorted(set(vectors) - have_vectors):
        problem(f"{name}: vector parameter {missing} missing")
    for missing in sorted(set(SWITCHES) - have_switches):
        problem(f"{name}: static switch {missing} missing")
    for usage in usages:
        if not material.get_editor_property(usage):
            problem(f"{name}: {usage} not set")
    return material


def switch_values(instance):
    values = []
    for switch in SWITCHES:
        try:
            values.append(f"{switch}={MEL.get_material_instance_static_switch_parameter_value(instance, switch)}")
        except Exception as error:
            values.append(f"{switch}=? ({error})")
    return " ".join(values)


def texture_name(instance, parameter):
    texture = MEL.get_material_instance_texture_parameter_value(instance, parameter)
    return texture.get_name() if texture else "none"


def probe_surface_instances(surface):
    for set_name in NEW_SETS:
        instance = load(f"{MAT_DIR}/MI_{set_name}")
        if not instance:
            problem(f"MI_{set_name} missing (textures step)")
            continue
        parent = instance.get_editor_property("parent")
        if parent != surface:
            problem(f"MI_{set_name} parent is {parent.get_name() if parent else 'none'}, not M_SG_Surface")
        log(f"MI_{set_name}: {texture_name(instance, 'BaseColorTex')}, height {texture_name(instance, 'HeightTex')}, "
            f"{switch_values(instance)}, moss {MEL.get_material_instance_scalar_parameter_value(instance, 'MossAmount'):.2f}")
    for name in ("MI_Char_Cloth_Rough", "MI_Glow_Candle"):
        instance = load(f"{MAT_DIR}/{name}")
        if instance:
            log(f"{name}: {switch_values(instance)}, vertex masks {MEL.get_material_instance_scalar_parameter_value(instance, 'VertexMaskAmount'):.1f}, "
                f"EmissiveDay {MEL.get_material_instance_scalar_parameter_value(instance, 'EmissiveDay'):.3f}")
        else:
            problem(f"{name} missing")
    terrain = load(f"{MAT_DIR}/MI_Terrain_Vale")
    if terrain:
        tint = MEL.get_material_instance_vector_parameter_value(terrain, "L0_Tint")
        log(f"MI_Terrain_Vale L0_Tint = ({tint.r:.2f}, {tint.g:.2f}, {tint.b:.2f})")
        if min(tint.r, tint.g, tint.b) < 0.99:
            problem("MI_Terrain_Vale still darkens L0")


def probe_kit_instances(kit):
    for family, set_name in KIT_SETS.items():
        instance = load(f"{MAT_DIR}/MI_SGDE_{family}")
        if not instance:
            log(f"MI_SGDE_{family}: not built (no manifest asset uses it)")
            continue
        texture = texture_name(instance, "BaseColorTex")
        tint = MEL.get_material_instance_vector_parameter_value(instance, "Color")
        wear = MEL.get_material_instance_scalar_parameter_value(instance, "WearStrength")
        log(f"MI_SGDE_{family}: {texture}, tint ({tint.r:.2f}, {tint.g:.2f}, {tint.b:.2f}), wear {wear:.2f}, {switch_values(instance)}")
        if texture != f"T_{set_name}_BC":
            problem(f"MI_SGDE_{family} samples {texture}, expected T_{set_name}_BC (run `sgde hints` before the meshes step)")
        if family == "Paint_NavyWale" and wear > 0.1:
            problem(f"MI_SGDE_Paint_NavyWale edge wear {wear:.2f} > 0.1")
        if instance.get_editor_property("parent") != kit:
            problem(f"MI_SGDE_{family} is not parented to M_SG_Kit")


def sample_meshes():
    """The Kittiwake plus the largest Nanite mesh with and without complex collision."""
    with open(os.path.join(ROOT, "Source", "Design", "Meshes", "manifest.json"), "r", encoding="utf-8") as handle:
        assets = json.load(handle).get("assets", [])
    picks = [a for a in assets if a.get("name") == "Airship_Kittiwake"]
    for complex_collision in (True, False):
        candidates = [a for a in assets if a.get("nanite") and (a.get("collision") == "complex") == complex_collision]
        if candidates:
            picks.append(max(candidates, key=lambda a: a.get("triangles", 0)))
    return picks


def probe_meshes():
    for entry in sample_meshes():
        path = entry["ue_path"]
        mesh = load(path)
        if not mesh:
            problem(f"{path} missing")
            continue
        nanite = mesh.get_editor_property("nanite_settings")
        error = nanite.get_editor_property("fallback_relative_error")
        slots = [str(m.get_editor_property("material_slot_name")) for m in mesh.get_editor_property("static_materials")]
        log(f"{path}: {entry.get('triangles', 0):,} source triangles, collision {entry.get('collision')}, nanite "
            f"{nanite.get_editor_property('enabled')}, fallback error {error:.2f}, LOD0 (fallback) {mesh.get_num_triangles(0):,} "
            f"triangles, slots {', '.join(slots)}")
        expected = COLLISION_FALLBACK_ERROR if entry.get("collision") == "complex" else FALLBACK_ERROR
        if entry.get("nanite") and abs(error - expected) > 1e-3:
            problem(f"{path}: fallback error {error:.2f}, expected {expected:.2f} (was the mesh re-imported? SGDE_FORCE_REIMPORT=1)")
        if entry.get("name") == "Airship_Kittiwake" and "Paint_NavyWale" not in slots:
            problem("the Kittiwake has no Paint_NavyWale slot (rebuild airship_kittiwake.json with sgde build)")


def main():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    registry.scan_paths_synchronous([MOUNT], True)
    mpc = load(f"{MAT_DIR}/MPC_SG_World")
    if mpc:
        have = names(p.get_editor_property("parameter_name") for p in mpc.get_editor_property("scalar_parameters"))
        missing = sorted(set(MPC_SCALARS) - have)
        log(f"MPC_SG_World: {len(have)} scalars" + (f", missing {', '.join(missing)}" if missing else ""))
        if missing:
            problem("MPC_SG_World misses " + ", ".join(missing))
    else:
        problem("MPC_SG_World missing (sky step)")
    for name in ("T_SG_Macro", "T_SG_Grunge", "T_SG_DetailNormal", "T_Default_H"):
        if not EAL.does_asset_exist(f"{TEX_DIR}/{name}"):
            problem(f"{name} missing (textures step)")
    surface = guarded("M_SG_Surface", probe_master, "M_SG_Surface", SURFACE_SCALARS, SURFACE_VECTORS, ("used_with_skeletal_mesh",))
    kit = guarded("M_SG_Kit", probe_master, "M_SG_Kit", KIT_SCALARS, ("Color", "GrimeColor", "DirtColor", "EmissiveColor"),
                  ("used_with_nanite", "used_with_instanced_static_meshes", "used_with_skeletal_mesh"))
    landform = load(f"{MAT_DIR}/M_SG_Landform")
    if landform:
        log(f"M_SG_Landform: {stats(landform)}; reads MPC_SG_World: {reads_world(landform)}")
        if not reads_world(landform):
            problem("M_SG_Landform does not read MPC_SG_World")
    terrain = load(f"{MAT_DIR}/M_SG_Terrain")
    if terrain and not reads_world(terrain):
        problem("M_SG_Terrain does not read MPC_SG_World (the world step did not run)")
    if surface:
        guarded("surface instances", probe_surface_instances, surface)
    if kit:
        guarded("kit instances", probe_kit_instances, kit)
    guarded("meshes", probe_meshes)
    log("RESULT: OK" if not PROBLEMS else f"RESULT: {len(PROBLEMS)} problem(s)")


def guarded(label, function, *args):
    """Runs one probe section; an API error is a reported problem, not the end of the probe."""
    try:
        return function(*args)
    except Exception as error:
        problem(f"{label}: probe failed ({type(error).__name__}: {error})")
        return None


main()
