"""
Imports SGDE meshes into the ShadowGodsArt content plugin (Unreal editor Python, UE 5.8).

Runs as the "meshes" step of Game/Tools/art/import_art.py (SHADOWGODS_ART_STEPS=meshes), inside
the throwaway builder project, or on its own:
    UnrealEditor-Cmd.exe <art root>/Builder/ArtBuilder.uproject -run=pythonscript -script="<this file>"
with UE_ADDITIONAL_PLUGIN_PATHS=<art root>/Plugins so /ShadowGodsArt/ is mounted.

Reads <art root>/Source/Design/Meshes/manifest.json (written by `sgde build`) and builds:
    Materials/M_SG_Kit            v2 (Game/Tools/art/material_layers.py, KIT_CODE): M_SG_Surface's
                                  inputs (BaseColorTex, NormalTex, ORMTex, HeightTex, UVScale, Color,
                                  RoughnessScale, MetallicScale, NormalStrength, EmissiveColor) plus
                                  the SGDE vertex colours: R ambient occlusion (AOStrength), G edge
                                  wear (brightens, desaturates and smooths edges, broken up by
                                  T_SG_Grunge: WearStrength, WearThreshold, WearContrast,
                                  WearBrightness, WearRoughness, WearBreakup), cavity grime from R
                                  (GrimeStrength, GrimeColor), B per-part variation (VariationStrength)
                                  and A ground dirt (DirtStrength, DirtColor); and M_SG_Surface v2's
                                  macro variation and anti-tiling (switch UseMacro), detail normal
                                  (UseDetail), moss, dust and snow on up-facing parts, wetness and
                                  puddles from MPC_SG_World (placed by the height map with UseHeight)
                                  and emissive by NightFactor (EmissiveDay, EmissiveNight). Usable on
                                  Nanite, instanced and skeletal meshes.
    Materials/M_SG_Landform       far terrain: meadow, rock, forest (deciduous, larch, conifer by
                                  altitude; autumn crowns muted by AutumnMute) and snow blended by
                                  vertex colour (G snow, B rock, A forest; R AO) with large-scale
                                  colour variation; MPC_SG_World's Wetness (Porosity, WetRoughness)
                                  and Snow above SnowLineZ on level ground.
    Materials/MI_SGDE_<Family>    one per material family the manifest uses (plus a default set):
                                  values from the manifest's blueprint hints when present, else
                                  built-in defaults; MI_SGDE_Default is the fallback. The tint takes
                                  the texture set's mean to the family colour; a channel that would
                                  need more than TINT_LIMIT scales all three down together, so the
                                  hue stays and only the value drops.
    Meshes/<Kit>/SM_<Name>        every asset in the manifest, via Interchange: Nanite as listed,
                                  vertex colours replaced (kept), normals as authored, tangents
                                  rebuilt, distance fields allowed, collision as listed
                                  (none | simple | convex | complex), slots -> MI_SGDE_<Slot>.
                                  Sockets from the manifest ("sockets": name, position_cm,
                                  rotation_deg as pitch/yaw/roll, scale, tag) replace the mesh's.
                                  Nanite meshes keep a fallback mesh of relative error
                                  SGDE_NANITE_FALLBACK_ERROR (default 0.5): the game renders at
                                  Shader Model 6 with Nanite on, so the fallback mostly feeds ray
                                  tracing. Meshes with complex collision, which is cooked from the
                                  fallback, keep SGDE_NANITE_COLLISION_FALLBACK_ERROR (default 0.05).
                                  Re-imported only when the .glb's hash changes (tag SGDEHash).
The glTF files are in Unreal axes and centimetres once imported (sgde/gltf.py), so no import
transform is applied.
"""

import json
import os

import unreal

ROOT = os.environ.get("SHADOWGODS_ART_ROOT", "J:/ShadowGodsArt").replace("\\", "/")
DESIGN = os.path.join(ROOT, "Source", "Design", "Meshes")
PLUGIN_CONTENT = os.path.join(ROOT, "Plugins", "ShadowGodsArt", "Content")
MOUNT = "/ShadowGodsArt"
TEX_DIR = MOUNT + "/Textures"
MAT_DIR = MOUNT + "/Materials"
MESH_ROOT = MOUNT + "/Meshes"
MATERIAL_VERSION = "sgde-materials-6"
SKIP_UNCHANGED = os.environ.get("SGDE_FORCE_REIMPORT", "") == ""
# A forced re-import tags each mesh with the run's value (SGDE_FORCE_REIMPORT=<tag>), so running it
# again with the same value resumes where an interrupted run stopped instead of starting over.
FORCE_RUN = os.environ.get("SGDE_FORCE_REIMPORT", "")
# Collect garbage every this many imports: one builder process imports hundreds of Nanite meshes,
# and holding them all ran a shared machine out of memory.
GC_EVERY = max(1, int(os.environ.get("SGDE_IMPORT_GC_EVERY", "6")))
# Nanite's fallback mesh renders only where Nanite is off. The game now runs Shader Model 6 with
# Nanite on, so the fallback is mostly the ray-tracing proxy: its relative error (hundredths of the
# mesh's size, FMeshNaniteSettings) goes back near the engine's Auto target (1.0, which cuts a
# 120k-triangle horizon sector to under 5k triangles); 0.05 made million-triangle proxies.
FALLBACK_RELATIVE_ERROR = float(os.environ.get("SGDE_NANITE_FALLBACK_ERROR", "0.5"))
# Except where the fallback is also the collision: complex collision is cooked from the render LODs
# (UStaticMesh::GetPhysicsTriMeshData), which for a Nanite mesh are the fallback. Walkable meshes
# (airship decks, coasts, the gangway) keep the tight fallback; at 0.5 a 300 m coast sector's
# ground could move by more than a metre.
COLLISION_FALLBACK_ERROR = float(os.environ.get("SGDE_NANITE_COLLISION_FALLBACK_ERROR", "0.05"))
# A tint channel may lift the texture's mean at most this much (hue-preserving clamp, kit_tint).
TINT_LIMIT = 6.0
HERE = os.path.dirname(os.path.abspath(globals().get("__file__", "")))
# The v2 layer stack shared with M_SG_Surface (plain Python next to Game/Tools/art/import_art.py).
MATERIAL_LAYERS = os.environ.get("SGDE_MATERIAL_LAYERS", os.path.join(HERE, "..", "..", "art", "material_layers.py"))
WORLD_MPC = MAT_DIR + "/MPC_SG_World"
# The MPC_SG_World scalars the masters read, with import_art.py's defaults (it adds the rest).
WORLD_SCALARS = (("NightFactor", 0.0), ("Wetness", 0.0), ("Puddles", 0.0), ("Snow", 0.0), ("SnowLineZ", 150000.0), ("Dust", 0.2))
SHARED_MAPS = {"Macro": "T_SG_Macro", "Grunge": "T_SG_Grunge", "Detail": "T_SG_DetailNormal"}
# Per texture category (Source/Textures/manifest.json): (MossAmount, Porosity, DustAmount), as in
# import_art.py's WEATHER_BY_CATEGORY.
WEATHER_BY_CATEGORY = {
    "stone": (0.35, 0.5, 1.0), "wall": (0.15, 0.6, 1.0), "roof": (0.3, 0.4, 1.0), "wood": (0.25, 0.7, 1.0),
    "ground": (0.2, 0.7, 1.0), "metal": (0.0, 0.0, 0.6), "fabric": (0.0, 0.9, 0.6), "organic": (0.0, 0.6, 0.3),
    "foliage": (0.0, 0.6, 0.3), "glass": (0.0, 0.0, 0.3),
}

AT = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary

# Built-in instance settings, used when the manifest carries no blueprint hint for a family:
# texture set, linear tint, roughness scale, metallic (scale, bias), wear, grime, normal strength.
BUILTIN_FAMILIES = {
    "Default": ("Stone_Rock", (0.7, 0.7, 0.7), 1.0, (0.0, 0.0), 0.2, 0.3, 0.8),
    "Stone_Rock": ("Stone_Rock", (1.0, 0.97, 0.93), 1.0, (0.0, 0.0), 0.25, 0.35, 1.0),
    "Stone_Limestone": ("Limestone_PaleAshlar", (1.0, 1.0, 1.0), 1.0, (0.0, 0.0), 0.3, 0.35, 1.0),
    "Snow": (None, (0.72, 0.77, 0.82), 0.65, (0.0, 0.0), 0.0, 0.0, 0.3),
    "Wood_Weathered": ("Wood_Planks", (1.0, 1.0, 1.0), 1.0, (0.0, 0.0), 0.35, 0.4, 1.0),
    "Wood_Tarred": ("Wood_HullPlanks", (0.8, 0.8, 0.8), 1.1, (0.0, 0.0), 0.4, 0.2, 1.0),
    "Metal_IronCast": ("Metal_DarkSteel", (0.8, 0.82, 0.85), 1.0, (0.3, 0.0), 0.45, 0.4, 1.0),
    "Metal_BrassPolished": ("Metal_Brass", (1.05, 1.03, 1.0), 1.0, (1.0, 0.0), 0.3, 0.2, 1.0),
    "Rope_Hemp": ("Rope_Hemp", (1.0, 1.0, 1.0), 1.0, (0.0, 0.0), 0.0, 0.35, 1.0),
    "Cloth_Canvas": ("Canvas_Sailcloth", (1.0, 1.0, 1.0), 1.0, (0.0, 0.0), 0.15, 0.4, 1.0),
}
# M_SG_Landform layers: parameter prefix -> (texture set, blueprint family, fallback tint).
LANDFORM_LAYERS = {
    "Grass": ("Ground_AutumnGrass", "Ground_AutumnMeadow", (0.9, 0.85, 0.8)),
    "Rock": ("Stone_Rock", "Stone_Rock", (1.0, 0.98, 0.95)),
    "Conifer": ("Foliage_Dark", "Foliage_Conifer", (1.0, 1.0, 1.0)),
    "Autumn": ("Foliage_Autumn", "Foliage_Autumn", (1.0, 1.0, 1.0)),
    "Larch": ("Foliage_Autumn", "Foliage_BeechCopper", (1.5, 1.25, 0.6)),
}
LANDFORM_TILE_CM = 2400.0   # far terrain: big tiles, no shimmer at kilometres


def log(message):
    unreal.log("[SGDE] " + message)


def warn(message):
    unreal.log_warning("[SGDE] " + message)


def fail(message):
    unreal.log_error("[SGDE] " + message)
    raise RuntimeError(message)


# --- material graph helpers (as in import_art.py) ----------------------------------------------

def get_or_create(directory, name, asset_class, factory):
    package = f"{directory}/{name}"
    if EAL.does_asset_exist(package):
        return EAL.load_asset(package)
    asset = AT.create_asset(name, directory, asset_class, factory)
    if not asset:
        fail(f"could not create {package}")
    return asset


def node(material, expression_class, x, y, **properties):
    expression = MEL.create_material_expression(material, expression_class, x, y)
    for key, value in properties.items():
        expression.set_editor_property(key, value)
    return expression


def link(source, source_output, target, target_input):
    if not MEL.connect_material_expressions(source, source_output, target, target_input):
        fail(f"could not connect {source.get_name()}.{source_output} -> {target.get_name()}.{target_input}")


def to_property(source, source_output, material_property):
    if not MEL.connect_material_property(source, source_output, material_property):
        fail(f"could not connect {source.get_name()}.{source_output} -> {material_property}")


def scalar(material, name, value, x, y):
    return node(material, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=value)


def vector(material, name, value, x, y):
    return node(material, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(*value))


def texture_param(material, name, texture, sampler_type, x, y):
    return node(material, unreal.MaterialExpressionTextureSampleParameter2D, x, y,
                parameter_name=name, texture=texture, sampler_type=sampler_type,
                sampler_source=unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)


def binary(material, expression_class, a, a_out, b, b_out, x, y):
    expression = node(material, expression_class, x, y)
    link(a, a_out, expression, "A")
    link(b, b_out, expression, "B")
    return expression


def mul(material, a, a_out, b, b_out, x, y):
    return binary(material, unreal.MaterialExpressionMultiply, a, a_out, b, b_out, x, y)


def add(material, a, a_out, b, b_out, x, y):
    return binary(material, unreal.MaterialExpressionAdd, a, a_out, b, b_out, x, y)


def sub(material, a, a_out, b, b_out, x, y):
    return binary(material, unreal.MaterialExpressionSubtract, a, a_out, b, b_out, x, y)


def constant(material, value, x, y):
    return node(material, unreal.MaterialExpressionConstant, x, y, r=value)


def lerp(material, a, a_out, b, b_out, alpha, alpha_out, x, y):
    expression = node(material, unreal.MaterialExpressionLinearInterpolate, x, y)
    link(a, a_out, expression, "A")
    link(b, b_out, expression, "B")
    link(alpha, alpha_out, expression, "Alpha")
    return expression


def saturate(material, a, a_out, x, y):
    expression = node(material, unreal.MaterialExpressionSaturate, x, y)
    link(a, a_out, expression, "")
    return expression


def one_minus(material, a, a_out, x, y):
    expression = node(material, unreal.MaterialExpressionOneMinus, x, y)
    link(a, a_out, expression, "")
    return expression


def mask(material, a, a_out, channels, x, y):
    expression = node(material, unreal.MaterialExpressionComponentMask, x, y,
                      r="r" in channels, g="g" in channels, b="b" in channels, a="a" in channels)
    link(a, a_out, expression, "")
    return expression


def sharpen(material, weight, weight_out, contrast, x, y):
    """saturate((w - 0.5) * contrast + 0.5)"""
    half = constant(material, 0.5, x - 160, y + 60)
    w = sub(material, weight, weight_out, half, "", x - 80, y)
    w = mul(material, w, "", contrast, "", x, y)
    w = add(material, w, "", half, "", x + 80, y)
    return saturate(material, w, "", x + 160, y)


def orm_sampler(texture):
    """The sampler type an ORM texture needs: TC_MASKS textures use Masks; linear textures of any
    other compression (the art pipeline moved ORM to linear BC7) use Linear Color."""
    if texture.get_editor_property("compression_settings") == unreal.TextureCompressionSettings.TC_MASKS:
        return unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    if texture.get_editor_property("srgb"):
        return unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
    return unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR


ORM_SAMPLER = [unreal.MaterialSamplerType.SAMPLERTYPE_MASKS]


def version_tag():
    # The ORM sampler type is part of the version: if the textures change format, rebuild.
    return f"{MATERIAL_VERSION}:{ORM_SAMPLER[0]}"


def needs_build(material):
    return EAL.get_metadata_tag(material, "SGDEVersion") != version_tag()


def finish_material(material, usages=("used_with_nanite", "used_with_static_lighting", "used_with_instanced_static_meshes")):
    """Usage flags, recompile, version tag, save. Compile errors stop the import before the master
    is saved (the plugin keeps the previous one, and its version tag makes the next run retry)."""
    for usage in usages:
        try:
            material.set_editor_property(usage, True)
        except Exception as error:
            warn(f"{material.get_name()}.{usage} not set ({error})")
    errors = MEL.recompile_material(material) or []
    if errors:
        for error in errors:
            unreal.log_error(f"[SGDE] {material.get_name()}: {error}")
        fail(f"{material.get_name()} failed to compile ({len(errors)} error(s)); not saved")
    EAL.set_metadata_tag(material, "SGDEVersion", version_tag())
    EAL.save_loaded_asset(material, False)


def constant3(material, value, x, y):
    return node(material, unreal.MaterialExpressionConstant3Vector, x, y, constant=unreal.LinearColor(value[0], value[1], value[2], 1.0))


def static_switch(material, name, true_node, true_out, false_node, false_out, x, y):
    """A static switch parameter, off in the master (instances opt in)."""
    expression = node(material, unreal.MaterialExpressionStaticSwitchParameter, x, y, parameter_name=name, default_value=False)
    link(true_node, true_out, expression, "True")
    link(false_node, false_out, expression, "False")
    return expression


CUSTOM_OUTPUT_TYPES = {"float": "CMOT_FLOAT1", "float2": "CMOT_FLOAT2", "float3": "CMOT_FLOAT3", "float4": "CMOT_FLOAT4"}


def custom(material, code, inputs, output_type, x, y, description="", outputs=()):
    """A Custom node (as in import_art.py); outputs adds named extra outputs [(name, HLSL type)]."""
    expression = node(material, unreal.MaterialExpressionCustom, x, y)
    expression.set_editor_property("code", code)
    expression.set_editor_property("output_type", getattr(unreal.CustomMaterialOutputType, CUSTOM_OUTPUT_TYPES[output_type]))
    expression.set_editor_property("description", description)
    entries = []
    for name in inputs:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        entries.append(entry)
    expression.set_editor_property("inputs", entries)
    if outputs:
        extra = []
        for name, kind in outputs:
            entry = unreal.CustomOutput()
            entry.set_editor_property("output_name", name)
            entry.set_editor_property("output_type", getattr(unreal.CustomMaterialOutputType, CUSTOM_OUTPUT_TYPES[kind]))
            extra.append(entry)
        expression.set_editor_property("additional_outputs", extra)
    return expression


def load_layers():
    """Game/Tools/art/material_layers.py: the HLSL and input tables shared with M_SG_Surface."""
    import runpy
    import types
    if not os.path.exists(MATERIAL_LAYERS):
        fail(f"material_layers.py not found at {MATERIAL_LAYERS} (stage Game/Tools/art next to the design engine, or set SGDE_MATERIAL_LAYERS)")
    return types.SimpleNamespace(**runpy.run_path(MATERIAL_LAYERS, run_name="material_layers"))


def world_parameters():
    """MPC_SG_World (import_art.py's "sky" step makes it; made here with the scalars the masters
    read when a meshes-only build runs first). Existing parameters are kept."""
    if EAL.does_asset_exist(WORLD_MPC):
        mpc = EAL.load_asset(WORLD_MPC)
    else:
        mpc = AT.create_asset("MPC_SG_World", MAT_DIR, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
        if not mpc:
            fail(f"could not create {WORLD_MPC}")
    scalars = list(mpc.get_editor_property("scalar_parameters"))
    have = {str(p.get_editor_property("parameter_name")) for p in scalars}
    missing = [(name, value) for name, value in WORLD_SCALARS if name not in have]
    for name, value in missing:
        parameter = unreal.CollectionScalarParameter()
        parameter.set_editor_property("parameter_name", name)
        parameter.set_editor_property("default_value", value)
        scalars.append(parameter)
    if missing:
        mpc.set_editor_property("scalar_parameters", scalars)
        EAL.save_loaded_asset(mpc, False)
        log(f"MPC_SG_World: added {', '.join(name for name, _ in missing)}")
    return mpc


def collection(material, mpc, name, x, y):
    return node(material, unreal.MaterialExpressionCollectionParameter, x, y, collection=mpc, parameter_name=name)


def custom_layers(material, code, inputs, sources, mpc, output_type, x, y, description, outputs=()):
    """A Custom node fed from a material_layers.py input table (see import_art.py)."""
    expression = custom(material, code, [entry[0] for entry in inputs], output_type, x, y, description, outputs)
    made = {}
    for row, (name, _, kind, source, default) in enumerate(inputs):
        py = y + row * 70 - len(inputs) * 35
        if kind == "mpc":
            source_node, pin = collection(material, mpc, source, x - 400, py), ""
        elif kind == "param":
            if source not in made:
                made[source] = (vector(material, source, tuple(default) + (1.0,), x - 400, py) if isinstance(default, tuple)
                                else scalar(material, source, float(default), x - 400, py))
            source_node, pin = made[source], ""
        else:
            source_node, pin = sources[source]
        link(source_node, pin, expression, name)
    return expression


def shared_maps(defaults):
    """The shared tiling maps import_art.py's "textures" step imports ({key: texture}); missing ones
    fall back to a default texture, and instances then keep UseMacro and UseDetail off."""
    maps, missing = {}, []
    for key, name in SHARED_MAPS.items():
        path = f"{TEX_DIR}/{name}"
        texture = EAL.load_asset(path) if EAL.does_asset_exist(path) else None
        if not texture:
            missing.append(name)
            texture = defaults["N"] if key == "Detail" else defaults["ORM"]
        maps[key] = texture
    if missing:
        warn(f"{', '.join(missing)} missing (run the textures step): macro, grunge and detail stay off")
    maps["complete"] = not missing
    return maps


def kit_tint(target, mean, limit=TINT_LIMIT):
    """Per-channel factor taking a texture set's mean albedo to the family's colour (both linear).
    When a channel would need more than `limit`, all three channels are scaled by the same factor,
    so the tinted mean keeps the target's hue (and only loses value) instead of drifting towards
    grey-green as a per-channel clamp did (brass #cfae6a over Metal_DarkSteel came out #a4a66a)."""
    ratios = [max(0.0, t) / max(m, 1e-3) for t, m in zip(target, mean)]
    peak = max(ratios) if ratios else 0.0
    scale = limit / peak if peak > limit else 1.0
    return [r * scale for r in ratios]


# --- materials -------------------------------------------------------------------------------

def build_kit_material(defaults):
    """M_SG_Kit v2: KIT_CODE from material_layers.py on the kit's v1 parameters (same names and
    meaning), plus the shared v2 features. Also used by sgde/skinning_ue.py for the garments."""
    material = get_or_create(MAT_DIR, "M_SG_Kit", unreal.Material, unreal.MaterialFactoryNew())
    if not needs_build(material):
        return material
    layers = load_layers()
    shared = shared_maps(defaults)
    MEL.delete_all_material_expressions(material)
    mpc = world_parameters()
    color_sampler = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
    normal_sampler = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
    height_default = load_height_default(defaults)

    coords = node(material, unreal.MaterialExpressionTextureCoordinate, -3200, 0)
    uv_scale = scalar(material, "UVScale", 1.0, -3200, 120)
    uv = mul(material, coords, "", uv_scale, "", -3000, 40)
    tiles = {name: scalar(material, name, value, -3200, 300 + index * 80) for index, (name, value) in enumerate(layers.TILING_PARAMS)}

    def tiled(key, y):
        return binary(material, unreal.MaterialExpressionDivide, coords, "", tiles[key], "", -3000, y)

    base = texture_param(material, "BaseColorTex", defaults["BC"], color_sampler, -2600, -900)
    normal = texture_param(material, "NormalTex", defaults["N"], normal_sampler, -2600, -600)
    masks = texture_param(material, "ORMTex", defaults["ORM"], ORM_SAMPLER[0], -2600, -300)
    samplers = [base, normal, masks]
    if height_default:
        height = texture_param(material, "HeightTex", height_default, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE, -2600, 0)
        samplers.append(height)
        height_on = static_switch(material, "UseHeight", height, "R", constant(material, 0.5, -2400, 80), "", -2200, 0)
    else:
        height_on = constant(material, 0.5, -2200, 0)
    for sampler in samplers:
        link(uv, "", sampler, "UVs")

    shared_sampler = orm_sampler(shared["Macro"])
    macro = texture_param(material, "MacroTex", shared["Macro"], shared_sampler, -2600, 300)
    link(tiled("MacroTileCm", 300), "", macro, "UVs")
    anti_uv = custom(material, layers.ANTI_TILE_UV, ["UV"], "float2", -2900, 600, "AntiTileUV")
    link(uv, "", anti_uv, "UV")
    base2 = texture_param(material, "BaseColorTex", defaults["BC"], color_sampler, -2600, 600)
    masks2 = texture_param(material, "ORMTex", defaults["ORM"], ORM_SAMPLER[0], -2600, 900)
    for sampler in (base2, masks2):
        link(anti_uv, "", sampler, "UVs")
    grunge = texture_param(material, "GrungeTex", shared["Grunge"], orm_sampler(shared["Grunge"]), -2600, 1200)
    link(tiled("GrungeTileCm", 1200), "", grunge, "UVs")
    detail = texture_param(material, "DetailNormalTex", shared["Detail"], normal_sampler, -2600, 1500)
    link(tiled("DetailTileCm", 1500), "", detail, "UVs")
    neutral = constant3(material, (0.5, 0.5, 0.5), -2400, 380)
    vc = node(material, unreal.MaterialExpressionVertexColor, -2600, 1800)
    sources = {
        "BC": (base, "RGB"), "ORM": (masks, "RGB"), "N": (normal, "RGB"), "H": (height_on, ""),
        "Macro": (static_switch(material, "UseMacro", macro, "RGB", neutral, "", -2200, 300), ""),
        "BC2": (static_switch(material, "UseMacro", base2, "RGB", base, "RGB", -2200, 600), ""),
        "ORM2": (static_switch(material, "UseMacro", masks2, "RGB", masks, "RGB", -2200, 900), ""),
        "Grunge": (static_switch(material, "UseMacro", grunge, "RGB", neutral, "", -2200, 1200), ""),
        "Detail": (static_switch(material, "UseDetail", detail, "RGB", constant3(material, (0.0, 0.0, 1.0), -2400, 1580), "", -2200, 1500), ""),
        "VertexRGB": (vc, ""), "VertexA": (vc, "A"),
        "WorldPos": (node(material, unreal.MaterialExpressionWorldPosition, -2600, 1900), ""),
        "VertexNormal": (node(material, unreal.MaterialExpressionVertexNormalWS, -2600, 2000), ""),
        "PixelDepth": (node(material, unreal.MaterialExpressionPixelDepth, -2600, 2100), ""),
        "ObjectPos": (node(material, unreal.MaterialExpressionObjectPositionWS, -2600, 2200), ""),
        "Time": (node(material, unreal.MaterialExpressionTime, -2600, 2300), ""),
    }
    stack = custom_layers(material, layers.KIT_CODE, layers.KIT_INPUTS, sources, mpc, "float4", -1200, 0, "KitLayers",
                          layers.LAYER_OUTPUTS)
    to_property(mask(material, stack, "", "rgb", -700, -100), "", unreal.MaterialProperty.MP_BASE_COLOR)
    to_property(mask(material, stack, "", "a", -700, 0), "", unreal.MaterialProperty.MP_ROUGHNESS)
    to_property(stack, "NormalOut", unreal.MaterialProperty.MP_NORMAL)
    to_property(mask(material, stack, "MetalAO", "r", -700, 100), "", unreal.MaterialProperty.MP_METALLIC)
    to_property(mask(material, stack, "MetalAO", "g", -700, 200), "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    emissive = custom_layers(material, layers.EMISSIVE_CODE, layers.EMISSIVE_INPUTS, sources, mpc, "float3", -1200, 2600, "KitEmissive")
    to_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    # Skinned garments (sgde/skinning_ue.py) and instanced props use it too.
    finish_material(material, ("used_with_nanite", "used_with_static_lighting", "used_with_instanced_static_meshes", "used_with_skeletal_mesh"))
    log("built M_SG_Kit (v2)")
    return material


def load_height_default(defaults):
    """T_Default_H (import_art.py's "textures" step), the HeightTex default; None before that ran,
    in which case the kit is built without a height input."""
    if "H" in defaults:
        return defaults["H"]
    path = f"{TEX_DIR}/T_Default_H"
    return EAL.load_asset(path) if EAL.does_asset_exist(path) else None


def build_landform_material(defaults):
    """Meadow base; rock (B), forest (A) and snow (G) blended on top, each sharpened; forest
    colour follows altitude (deciduous, larch, conifer); R darkens; large-scale variation."""
    material = get_or_create(MAT_DIR, "M_SG_Landform", unreal.Material, unreal.MaterialFactoryNew())
    if not needs_build(material):
        return material
    material_layers = load_layers()
    MEL.delete_all_material_expressions(material)
    mpc = world_parameters()

    coords = node(material, unreal.MaterialExpressionTextureCoordinate, -3600, 0)
    vc = node(material, unreal.MaterialExpressionVertexColor, -3600, -1200)
    world = node(material, unreal.MaterialExpressionWorldPosition, -3600, 1400)
    contrast = scalar(material, "BlendContrast", 3.0, -3600, -1050)

    layers = {}
    for index, name in enumerate(("Grass", "Rock", "Conifer", "Autumn", "Larch")):
        y = index * 600 - 1000
        uv_scale = scalar(material, f"{name}_UVScale", 1.0 / LANDFORM_TILE_CM, -3400, y + 200)
        uv = mul(material, coords, "", uv_scale, "", -3200, y + 200)
        bc = texture_param(material, f"{name}_BC", defaults["BC"], unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -3000, y)
        nm = texture_param(material, f"{name}_N", defaults["N"], unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, -3000, y + 200)
        orm = texture_param(material, f"{name}_ORM", defaults["ORM"], ORM_SAMPLER[0], -3000, y + 400)
        for sampler in (bc, nm, orm):
            link(uv, "", sampler, "UVs")
        tint = vector(material, f"{name}_Tint", (1.0, 1.0, 1.0, 1.0), -2800, y - 100)
        colour = mul(material, bc, "RGB", tint, "", -2650, y)
        if name in ("Autumn", "Larch"):
            # Autumn crowns read muted at landscape distances: desaturate them (AutumnMute 0..1).
            desat = node(material, unreal.MaterialExpressionDesaturation, -2550, y + 60)
            link(colour, "", desat, "")
            link(scalar(material, "AutumnMute", 0.7, -2700, y + 120), "", desat, "Fraction")
            colour = desat
        layers[name] = (colour, nm, orm)

    # Forest colour by altitude: ASL = WorldZ / 100 + BaseASL.
    base_asl = scalar(material, "BaseASL", 350.0, -3400, 1500)
    z = mask(material, world, "", "b", -3400, 1400)
    asl = add(material, mul(material, z, "", constant(material, 0.01, -3300, 1460), "", -3200, 1400), "", base_asl, "", -3050, 1440)
    deciduous_top = scalar(material, "DeciduousTop", 900.0, -3050, 1560)
    larch_bottom = scalar(material, "LarchBottom", 1500.0, -3050, 1660)
    t_conifer = saturate(material, binary(material, unreal.MaterialExpressionDivide,
                                          sub(material, asl, "", deciduous_top, "", -2900, 1500), "",
                                          constant(material, 200.0, -2900, 1580), "", -2750, 1500), "", -2600, 1500)
    t_larch = saturate(material, binary(material, unreal.MaterialExpressionDivide,
                                        sub(material, asl, "", larch_bottom, "", -2900, 1700), "",
                                        constant(material, 150.0, -2900, 1780), "", -2750, 1700), "", -2600, 1700)
    forest = lerp(material, layers["Autumn"][0], "", layers["Conifer"][0], "", t_conifer, "", -2400, 1200)
    larch_mix = lerp(material, layers["Conifer"][0], "", layers["Larch"][0], "", constant(material, 0.6, -2500, 1350), "", -2400, 1300)
    forest = lerp(material, forest, "", larch_mix, "", t_larch, "", -2200, 1250)

    w_rock = sharpen(material, vc, "B", contrast, -2200, -400)
    w_forest = sharpen(material, vc, "A", contrast, -2200, 0)
    w_snow = sharpen(material, vc, "G", contrast, -2200, 400)
    snow_color = vector(material, "SnowColor", (0.72, 0.77, 0.82, 1.0), -2000, 600)

    color = lerp(material, layers["Grass"][0], "", layers["Rock"][0], "", w_rock, "", -1800, -600)
    color = lerp(material, color, "", forest, "", w_forest, "", -1600, -500)
    color = lerp(material, color, "", snow_color, "", w_snow, "", -1400, -400)
    # Large-scale variation: two very low-frequency samples of the rock ORM in world space.
    macro_scale = scalar(material, "MacroScale", 1.0 / 180000.0, -2000, 1700)
    world_xy = mask(material, world, "", "rg", -2000, 1800)
    macro_uv = mul(material, world_xy, "", macro_scale, "", -1850, 1750)
    macro = texture_param(material, "MacroTex", defaults["ORM"], ORM_SAMPLER[0], -1700, 1700)
    link(macro_uv, "", macro, "UVs")
    macro_strength = scalar(material, "MacroStrength", 0.35, -1700, 1950)
    low = sub(material, constant(material, 1.0, -1550, 1900), "", macro_strength, "", -1450, 1900)
    high = add(material, constant(material, 1.0, -1550, 2000), "", macro_strength, "", -1450, 2000)
    factor = lerp(material, low, "", high, "", macro, "R", -1300, 1900)
    color = mul(material, color, "", factor, "", -1200, -300)

    flat = node(material, unreal.MaterialExpressionConstant3Vector, -1800, 300, constant=unreal.LinearColor(0.0, 0.0, 1.0, 1.0))
    n = lerp(material, layers["Grass"][1], "RGB", layers["Rock"][1], "RGB", w_rock, "", -1600, 200)
    n = lerp(material, n, "", layers["Conifer"][1], "RGB", w_forest, "", -1450, 250)
    n = lerp(material, n, "", flat, "", w_snow, "", -1300, 300)
    strength = scalar(material, "NormalStrength", 0.7, -1300, 400)
    to_property(lerp(material, flat, "", n, "", strength, "", -1150, 320), "", unreal.MaterialProperty.MP_NORMAL)

    orm = lerp(material, layers["Grass"][2], "RGB", layers["Rock"][2], "RGB", w_rock, "", -1600, 700)
    orm = lerp(material, orm, "", layers["Conifer"][2], "RGB", w_forest, "", -1450, 750)
    rough = mask(material, orm, "", "g", -1300, 800)
    snow_roughness = scalar(material, "SnowRoughness", 0.6, -1300, 880)
    rough = lerp(material, rough, "", snow_roughness, "", w_snow, "", -1150, 820)
    # Wetness and weather snow from MPC_SG_World.
    sources = {"Base": (color, ""), "Rough": (rough, ""), "SnowWeight": (w_snow, ""), "SnowColor": (snow_color, ""),
               "SnowRoughness": (snow_roughness, ""), "WorldPos": (world, ""),
               "VertexNormal": (node(material, unreal.MaterialExpressionVertexNormalWS, -1300, 1200), "")}
    weather = custom_layers(material, material_layers.LANDFORM_CODE, material_layers.LANDFORM_INPUTS, sources, mpc,
                            "float4", -900, 0, "LandformWeather")
    to_property(mask(material, weather, "", "rgb", -600, -100), "", unreal.MaterialProperty.MP_BASE_COLOR)
    to_property(mask(material, weather, "", "a", -600, 0), "", unreal.MaterialProperty.MP_ROUGHNESS)
    ao = mul(material, mask(material, orm, "", "r", -1300, 1000), "", vc, "R", -1150, 1000)
    to_property(ao, "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    to_property(constant(material, 0.0, -1150, 1100), "", unreal.MaterialProperty.MP_METALLIC)
    finish_material(material)
    log("built M_SG_Landform")
    return material


def load_texture_set(name, defaults):
    """T_<name>_BC/_N/_ORM, or None when missing or when its ORM needs another sampler type than
    the materials were built with (mid-way through a texture format change)."""
    if not name:
        return None
    maps = {}
    for kind in ("BC", "N", "ORM"):
        texture = EAL.load_asset(f"{TEX_DIR}/T_{name}_{kind}") if EAL.does_asset_exist(f"{TEX_DIR}/T_{name}_{kind}") else None
        if not texture:
            return None
        maps[kind] = texture
    if orm_sampler(maps["ORM"]) != ORM_SAMPLER[0]:
        warn(f"T_{name}_ORM needs another sampler type than T_Default_ORM; texture set {name} not used")
        return None
    return maps


_TEXTURE_MANIFEST = {}


def texture_entry(name):
    """The texture set's entry in Source/Textures/manifest.json (tileCm, category, family), or {}."""
    if not _TEXTURE_MANIFEST:
        manifest = os.path.join(ROOT, "Source", "Textures", "manifest.json")
        try:
            with open(manifest, "r", encoding="utf-8") as handle:
                _TEXTURE_MANIFEST.update({e.get("name"): e for e in json.load(handle).get("materials", [])})
        except (OSError, ValueError):
            _TEXTURE_MANIFEST[None] = {}
    return _TEXTURE_MANIFEST.get(name) or {}


def texture_tile_cm(name):
    return float(texture_entry(name).get("tileCm", 250.0))


def weather_settings(texture_set, tags=()):
    """MossAmount, Porosity and DustAmount for an instance on a texture set, by the set's category.
    Galeport's "bright" sets and families get a fifth of the moss, airship families (kept ships,
    and in the air) none, and flat-colour families none either."""
    entry = texture_entry(texture_set) if texture_set else {}
    moss, porosity, dust = WEATHER_BY_CATEGORY.get(entry.get("category", ""), (0.0, 0.5, 0.6))
    if entry.get("family") == "bright" or "galeport" in tags:
        moss *= 0.2
    if "airship" in tags:
        moss = 0.0
    return {"MossAmount": moss, "Porosity": porosity, "DustAmount": dust}


def metal_settings(metallic, metal_mean):
    """(MetallicScale, MetallicBias). A set whose own metal map is near the family's metallic (within
    0.15) is used as authored, so Copper_Verdigris keeps its bare copper crests and Metal_DarkSteel
    its steel worn through the oxide; a metal set is scaled to the family's value; otherwise the
    family's value is a constant."""
    if abs(metallic - metal_mean) <= 0.15:
        return 1.0, 0.0
    if metal_mean > 0.3:
        return metallic / metal_mean, 0.0
    return 0.0, metallic


SWITCH_PROBLEMS = []


def make_instance(name, parent, textures, scalars, vectors, switches=None):
    instance = get_or_create(MAT_DIR, name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, parent)
    for parameter, texture in textures.items():
        MEL.set_material_instance_texture_parameter_value(instance, parameter, texture)
    for parameter, value in scalars.items():
        MEL.set_material_instance_scalar_parameter_value(instance, parameter, float(value))
    for parameter, value in vectors.items():
        MEL.set_material_instance_vector_parameter_value(instance, parameter, unreal.LinearColor(*value))
    for parameter, value in (switches or {}).items():
        try:
            MEL.set_material_instance_static_switch_parameter_value(
                instance, parameter, bool(value), unreal.MaterialParameterAssociation.GLOBAL_PARAMETER, False)
        except Exception as error:
            if not SWITCH_PROBLEMS:
                warn(f"static switch {parameter} not set on {name} ({error}); macro, detail and height stay off")
            SWITCH_PROBLEMS.append(f"{name}.{parameter}")
    MEL.update_material_instance(instance)
    EAL.save_loaded_asset(instance, False)
    return instance


def shared_ready():
    return all(EAL.does_asset_exist(f"{TEX_DIR}/{name}") for name in SHARED_MAPS.values())


def kit_instance(family, hint, kit, defaults):
    """MI_SGDE_<family> from a blueprint hint (texture set, target colour, roughness, metallic,
    wear, grime, texture means) or the built-in table."""
    builtin = BUILTIN_FAMILIES.get(family)
    if hint:
        texture_set = hint.get("texture_set")
        maps = load_texture_set(texture_set, defaults)
        mean = hint.get("texture_mean") or {}
        target = hint.get("base_color") or [0.5, 0.5, 0.5]
        tint = kit_tint(target, mean["albedo"]) if maps and mean.get("albedo") else list(target)
        rough_mean = (mean.get("roughness") or 0.0) if maps else 0.0
        roughness_scale = hint.get("roughness", 0.8) / rough_mean if rough_mean > 0.05 else 1.0
        metal_mean = (mean.get("metallic") or 0.0) if maps else 0.0
        metal_scale, metal_bias = metal_settings(float(hint.get("metallic", 0.0)), metal_mean)
        tile = hint.get("tile_cm") or (texture_tile_cm(texture_set) if maps else 250.0)
        scalars = {"UVScale": 1.0 / tile, "RoughnessScale": roughness_scale, "MetallicScale": metal_scale,
                   "MetallicBias": metal_bias, "WearStrength": hint.get("edge_wear", 0.25),
                   "GrimeStrength": hint.get("grime", 0.3), "NormalStrength": 1.0 if maps else 0.0}
        vectors = {"Color": (tint[0], tint[1], tint[2], 1.0)}
        emissive = hint.get("emissive")
        if emissive:
            vectors["EmissiveColor"] = (emissive[0], emissive[1], emissive[2], 1.0)
        source = "blueprint"
    else:
        texture_set, tint, rough, (metal_scale, metal_bias), wear, grime, normal_strength = builtin or BUILTIN_FAMILIES["Default"]
        maps = load_texture_set(texture_set, defaults)
        tile = texture_tile_cm(texture_set) if maps else 250.0
        scalars = {"UVScale": 1.0 / tile, "RoughnessScale": rough, "MetallicScale": metal_scale, "MetallicBias": metal_bias,
                   "WearStrength": wear, "GrimeStrength": grime, "NormalStrength": normal_strength if maps else 0.0}
        vectors = {"Color": (tint[0], tint[1], tint[2], 1.0)}
        source = "built-in" if builtin else "default"
    textures = {"BaseColorTex": maps["BC"], "NormalTex": maps["N"], "ORMTex": maps["ORM"]} if maps else \
        {"BaseColorTex": defaults["BC"], "NormalTex": defaults["N"], "ORMTex": defaults["ORM"]}
    height = f"{TEX_DIR}/T_{texture_set}_H" if maps else None
    has_height = bool(height) and EAL.does_asset_exist(height)
    if has_height:
        textures["HeightTex"] = EAL.load_asset(height)
    scalars.update(weather_settings(texture_set if maps else None, tuple((hint or {}).get("tags") or ())))
    shared = bool(maps) and shared_ready()
    switches = {"UseMacro": shared, "UseDetail": shared, "UseHeight": has_height}
    instance = make_instance(f"MI_SGDE_{family}", kit, textures, scalars, vectors, switches)
    log(f"MI_SGDE_{family} ({source}, texture set {texture_set or 'none'}, tint {tint[0]:.2f} {tint[1]:.2f} {tint[2]:.2f})")
    return instance


def landform_instance(hints, landform, defaults, base_asl=350.0):
    textures, vectors = {}, {}
    scalars = {"BaseASL": float(base_asl)}
    for name, (texture_set, family, fallback) in LANDFORM_LAYERS.items():
        maps = load_texture_set(texture_set, defaults) or {"BC": defaults["BC"], "N": defaults["N"], "ORM": defaults["ORM"]}
        textures[f"{name}_BC"], textures[f"{name}_N"], textures[f"{name}_ORM"] = maps["BC"], maps["N"], maps["ORM"]
        hint = hints.get(family)
        tint = fallback
        if hint and hint.get("base_color") and (hint.get("texture_mean") or {}).get("albedo"):
            tint = kit_tint(hint["base_color"], hint["texture_mean"]["albedo"])
        vectors[f"{name}_Tint"] = (tint[0], tint[1], tint[2], 1.0)
    snow = hints.get("Snow")
    if snow and snow.get("base_color"):
        c = snow["base_color"]
        vectors["SnowColor"] = (c[0], c[1], c[2], 1.0)
    rock = load_texture_set("Stone_Rock", defaults)
    if rock:
        textures["MacroTex"] = rock["ORM"]
    return make_instance("MI_SGDE_Landform", landform, textures, scalars, vectors)


# --- meshes ----------------------------------------------------------------------------------

def try_set(obj, name, value, required=False):
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception as error:
        if required:
            fail(f"{type(obj).__name__}.{name}: {error}")
        warn(f"{type(obj).__name__}.{name} not set ({error})")
        return False


def make_pipeline(entry):
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    try_set(pipeline, "use_source_name_for_asset", False)
    try_set(pipeline, "asset_name", entry["asset"])
    mesh = pipeline.get_editor_property("mesh_pipeline")
    try_set(mesh, "import_static_meshes", True, required=True)
    try_set(mesh, "import_skeletal_meshes", False)
    try_set(mesh, "build_nanite", bool(entry.get("nanite")), required=True)
    try_set(mesh, "collision", False)  # collision is set explicitly afterwards
    try_set(mesh, "import_collision_according_to_mesh_name", False)
    try_set(mesh, "generate_lightmap_u_vs", False)
    try_set(mesh, "generate_distance_field_as_if_two_sided", bool(entry.get("two_sided_distance_field")))
    try_set(mesh, "distance_field_resolution_scale", 1.0)
    common = pipeline.get_editor_property("common_meshes_properties")
    try_set(common, "vertex_color_import_option", unreal.InterchangeVertexColorImportOption.IVCIO_REPLACE, required=True)
    try_set(common, "recompute_normals", False, required=True)
    try_set(common, "recompute_tangents", True)
    try_set(common, "use_mikk_t_space", True)
    try_set(common, "use_full_precision_u_vs", bool(entry.get("full_precision_uvs")))
    try_set(common, "import_lods", False)
    try_set(common, "bake_meshes", True)
    materials = pipeline.get_editor_property("material_pipeline")
    try_set(materials, "import_materials", False)
    try:
        textures = materials.get_editor_property("texture_pipeline")
        try_set(textures, "import_textures", False)
    except Exception:
        pass
    return pipeline


def asset_file(package_path):
    relative = package_path[len(MOUNT) + 1:]
    return os.path.join(PLUGIN_CONTENT, relative + ".uasset")


def import_glb(glb, entry, destination):
    pipeline = make_pipeline(entry)
    params = unreal.ImportAssetParameters()
    params.set_editor_property("is_automated", True)
    params.set_editor_property("replace_existing", True)
    params.set_editor_property("override_pipelines", [unreal.SoftObjectPath(pipeline.get_path_name())])
    source = unreal.InterchangeManager.create_source_data(glb)
    manager = unreal.InterchangeManager.get_interchange_manager_scripted()
    if not manager.import_asset(destination, source, params):
        fail(f"Interchange import failed: {glb}")
    target = f"{destination}/{entry['asset']}"
    if not EAL.does_asset_exist(target):
        # Interchange named it differently: find the newest static mesh for this asset and rename it.
        candidates = [p for p in EAL.list_assets(destination, False, False)
                      if entry["asset"] in p or entry["name"] in p]
        meshes = [p for p in candidates if isinstance(EAL.load_asset(p.split(".")[0]), unreal.StaticMesh)]
        if not meshes:
            fail(f"imported {glb} but found no static mesh for {entry['asset']} in {destination}")
        if not EAL.rename_asset(meshes[0].split(".")[0], target):
            fail(f"could not rename {meshes[0]} to {target}")
    mesh = EAL.load_asset(target)
    if not isinstance(mesh, unreal.StaticMesh):
        fail(f"{target} is not a static mesh")
    return mesh


def resolve_material(slot, entry, instances):
    if slot in instances:
        return instances[slot]
    for candidate in (f"{MAT_DIR}/MI_SGDE_{slot}", f"{MAT_DIR}/{(entry.get('slot_materials') or {}).get(slot, '')}"):
        if candidate.endswith("/"):
            continue
        if EAL.does_asset_exist(candidate):
            return EAL.load_asset(candidate)
    warn(f"{entry['asset']}: no material for slot {slot}; using MI_SGDE_Default")
    return instances["Default"]


def mesh_tools():
    """StaticMeshEditorSubsystem. The pythonscript commandlet doesn't load the StaticMeshEditor
    module, so its subsystem is missing until the module is loaded (checked with a probe)."""
    subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if subsystem is None:
        unreal.load_module("StaticMeshEditor")
        subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if subsystem is None:
        fail("StaticMeshEditorSubsystem unavailable")
    return subsystem


def set_collision(mesh, kind):
    subsystem = mesh_tools()
    subsystem.remove_collisions(mesh)
    body = mesh.get_editor_property("body_setup")
    if kind == "simple":
        subsystem.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.NDOP26)
        flag = unreal.CollisionTraceFlag.CTF_USE_DEFAULT
    elif kind == "convex":
        subsystem.set_convex_decomposition_collisions(mesh, 6, 16, 100000)
        flag = unreal.CollisionTraceFlag.CTF_USE_DEFAULT
    elif kind == "complex":
        flag = unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE
    else:
        flag = unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX  # no simple shapes: no collision at all
    if body:
        body.set_editor_property("collision_trace_flag", flag)


def set_sockets(mesh, sockets):
    """Replace the mesh's sockets with the manifest's (name, position_cm, rotation_deg as pitch,
    yaw, roll, scale, tag)."""
    # StaticMesh.Sockets is protected from Python: SGDE remembers the names it created.
    previous = [n for n in (EAL.get_metadata_tag(mesh, "SGDESockets") or "").split(",") if n]
    for name in set(previous) | {data["name"] for data in sockets}:
        existing = mesh.find_socket(name)
        if existing:
            mesh.remove_socket(existing)
    for data in sockets:
        socket = unreal.StaticMeshSocket(outer=mesh)
        socket.set_editor_property("socket_name", data["name"])
        socket.set_editor_property("relative_location", unreal.Vector(*data["position_cm"]))
        pitch, yaw, roll = data.get("rotation_deg", (0.0, 0.0, 0.0))
        socket.set_editor_property("relative_rotation", unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw))
        socket.set_editor_property("relative_scale", unreal.Vector(*data.get("scale", (1.0, 1.0, 1.0))))
        if data.get("tag"):
            socket.set_editor_property("tag", data["tag"])
        mesh.add_socket(socket)
    if sockets or previous:
        EAL.set_metadata_tag(mesh, "SGDESockets", ",".join(data["name"] for data in sockets))


def fallback_error(entry):
    """The Nanite fallback's relative error: tight where it is also the complex collision."""
    return COLLISION_FALLBACK_ERROR if entry.get("collision") == "complex" else FALLBACK_RELATIVE_ERROR


def finish_mesh(mesh, entry, instances):
    materials = list(mesh.get_editor_property("static_materials"))
    for index, static_material in enumerate(materials):
        slot = str(static_material.get_editor_property("material_slot_name"))
        mesh.set_material(index, resolve_material(slot, entry, instances))
    nanite = mesh.get_editor_property("nanite_settings")
    nanite.set_editor_property("enabled", bool(entry.get("nanite")))
    if entry.get("nanite"):
        nanite.set_editor_property("fallback_target", unreal.NaniteFallbackTarget.RELATIVE_ERROR)
        nanite.set_editor_property("fallback_relative_error", fallback_error(entry))
    mesh.set_editor_property("nanite_settings", nanite)
    set_collision(mesh, entry.get("collision", "simple"))
    set_sockets(mesh, entry.get("sockets") or [])
    EAL.set_metadata_tag(mesh, "SGDEHash", entry["hash"])
    if FORCE_RUN:
        EAL.set_metadata_tag(mesh, "SGDEForceRun", FORCE_RUN)
    EAL.set_metadata_tag(mesh, "SGDESpec", f"{entry.get('kind')}:{entry.get('spec')}:{entry.get('seed')}")
    EAL.save_loaded_asset(mesh, False)


def import_meshes():
    manifest_path = os.path.join(DESIGN, "manifest.json")
    if not os.path.exists(manifest_path):
        warn(f"no SGDE manifest at {manifest_path}; meshes skipped (run `sgde build`)")
        return
    with open(manifest_path, "r", encoding="utf-8") as handle:
        manifest = json.load(handle)
    assets = manifest.get("assets", [])
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    registry.scan_paths_synchronous([MOUNT], True)

    defaults = {}
    for kind in ("BC", "N", "ORM"):
        texture = EAL.load_asset(f"{TEX_DIR}/T_Default_{kind}")
        if not texture:
            fail(f"{TEX_DIR}/T_Default_{kind} missing: run the textures step once first")
        defaults[kind] = texture
    if EAL.does_asset_exist(f"{TEX_DIR}/T_Default_H"):
        defaults["H"] = EAL.load_asset(f"{TEX_DIR}/T_Default_H")
    ORM_SAMPLER[0] = orm_sampler(defaults["ORM"])
    kit = build_kit_material(defaults)
    landform = build_landform_material(defaults)

    hints = {}
    families = set(BUILTIN_FAMILIES)
    for entry in assets:
        families.update(entry.get("slots", []))
        for family, hint in (entry.get("materials") or {}).items():
            hints[family] = hint
    instances = {}
    for family in sorted(families):
        if family == "Landform":
            bases = [e.get("extras", {}).get("base_asl_m") for e in assets if "Landform" in e.get("slots", [])]
            base = next((b for b in bases if b is not None), 350.0)
            instances[family] = landform_instance(hints, landform, defaults, base)
            log("MI_SGDE_Landform")
            continue
        instances[family] = kit_instance(family, hints.get(family), kit, defaults)

    imported = skipped = 0
    for entry in assets:
        glb = os.path.join(DESIGN, entry["glb"])
        if not os.path.exists(glb):
            warn(f"{entry['asset']}: {glb} missing; skipped")
            continue
        destination = f"{MESH_ROOT}/{entry['kit']}"
        target = f"{destination}/{entry['asset']}"
        if EAL.does_asset_exist(target):
            existing = EAL.load_asset(target)
            same = existing and EAL.get_metadata_tag(existing, "SGDEHash") == entry["hash"]
            done_this_run = FORCE_RUN and same and EAL.get_metadata_tag(existing, "SGDEForceRun") == FORCE_RUN
            existing = None
            if (SKIP_UNCHANGED and same) or done_this_run:
                skipped += 1
                continue
        mesh = import_glb(glb, entry, destination)
        finish_mesh(mesh, entry, instances)
        mesh = None
        imported += 1
        if imported % GC_EVERY == 0:
            unreal.SystemLibrary.collect_garbage()
        log(f"imported {target} ({entry.get('triangles', 0):,} tris, nanite {entry.get('nanite')}, collision {entry.get('collision')})")
    if SWITCH_PROBLEMS:
        warn(f"{len(SWITCH_PROBLEMS)} static switch overrides failed (macro, detail and height layers off)")
    log(f"meshes: {imported} imported, {skipped} unchanged, {len(instances)} material instances")


def main():
    import_meshes()


if __name__ != "sgde_import_meshes":
    main()
