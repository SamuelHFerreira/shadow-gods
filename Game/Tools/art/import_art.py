"""
Imports the generated art into the ShadowGodsArt content plugin (Unreal editor Python).

Run by build_art.bat, which mounts the plugin and starts:
    UnrealEditor-Cmd.exe ShadowGods.uproject -run=pythonscript -script="<this file>"

Environment:
    SHADOWGODS_ART_ROOT   art root (default J:/ShadowGodsArt). Source textures are read from
                          <root>/Source/Textures (generate_textures.py output, with manifest.json).
    SHADOWGODS_ART_STEPS  optional comma list of the steps to run (default: all):
                          mannequin, guard, audio, sky, textures ("textures" also builds the
                          materials), world, meshes (SGDE meshes:
                          Game/Tools/shadow-god-design-engine/ue/import_meshes.py, found via
                          SHADOWGODS_SGDE_IMPORT or next to this folder). "guard", "audio" and
                          "sky" only add or update their own assets, so they are safe while an
                          editor with the plugin mounted is open; "world" changes M_SG_Surface,
                          M_SG_Terrain and the glow instances, which an open editor that has
                          loaded them keeps locked.
    The plugin must be mounted (UE_ADDITIONAL_PLUGIN_PATHS=<root>/Plugins) so /ShadowGodsArt/ exists.

What it builds under /ShadowGodsArt/:
    Textures/T_<Name>_BC|_N|_ORM|_H     imported with the right compression (sRGB colour, BC5 normal,
                                        BC7 linear ORM so AO, roughness and metallic do not bleed into
                                        each other, uncompressed linear greyscale height capped at 1024 px);
                                        re-imported only when the PNG is newer, re-saved when only the
                                        settings changed.
    Textures/T_SG_Macro|_Grunge|_DetailNormal
                                        shared tiling maps for the v2 masters (shared_maps.py, written to
                                        <root>/Source/Shared when missing).
    Materials/M_SG_Surface              master surface, v2 (material_layers.py): BaseColorTex/NormalTex/
                                        ORMTex/HeightTex, UVScale, Color tint, RoughnessScale, MetallicScale,
                                        NormalStrength, EmissiveColor as in v1, plus a value-preserving dye
                                        (DyeColor, DyeAmount, DyeValueMatch, ValueScale), macro variation and
                                        anti-tiling (switch UseMacro), a detail normal (UseDetail), vertex-mask
                                        edge wear and cavity dirt, moss, dust and snow on up-facing parts,
                                        wetness and puddles (MPC_SG_World; height-placed with UseHeight) and
                                        emissive by NightFactor (EmissiveDay, EmissiveNight).
    Materials/M_SG_Terrain              five texture layers blended by vertex colour (base, R, G, B, A),
                                        height-sharpened, with macro variation against tiling.
    Materials/MI_<Name>                 world surfaces; UVs in centimetres, UVScale = 1 / tileCm.
    Materials/MI_Char_<Name>            the same surfaces for the mannequin's 0..1 UVs.
    Materials/MI_Glow_<Name>            emissive accents (shrine, cult fire, embers, candles, corona).
    Materials/MI_Terrain_Vale           the Vale's ground layers.
    Characters/Mannequins/...           the UE5 mannequin, meshes and animations, moved here from
                                        /Game/Characters/Mannequins (build_art.bat copies it there from
                                        the engine's template resources) with references fixed up.
    Audio/<Folder>/<Name>[_NN]          the generated sounds (Game/Tools/audio/generate_audio.py, read from
                                        <root>/Source/Audio/<Folder>/*.wav); loops (manifest.json) loop.
                                        Re-imported only when the WAV is newer.
    Materials/MPC_SG_World              the time and weather the materials read (NightFactor, Wetness,
                                        Puddles, RainIntensity, Lightning, WindStrength...), set by
                                        AShadowGodsSkyDirector; "world" wires it into M_SG_Surface (wet
                                        surfaces, emissive by day and night) and M_SG_Terrain.
    Materials/M_SG_SkyDome              the IsSky dome: atmosphere, sun and moon discs, stars and the
                                        galaxy band (Textures/T_SG_Starfield, T_SG_SkyBand, generated
                                        into <root>/Source/Sky), the eclipse and its corona.
    Materials/M_SG_Rain                 the camera-following rain's streaks.
    Characters/Mannequins/Anims/Guard/MM_Guard_Additive
                                        a raised-guard pose for the arms only (an additive layer over
                                        MM_Idle), taken from a frame of MM_ChargedAttack: both fists up
                                        in front of the chest, the back of the left hand - where the
                                        shield is mounted - facing forward. Played over locomotion, so
                                        the legs keep walking while the guard is up.
The game loads all of this by path and falls back to its blockout look when the plugin is missing.
"""

import json
import os
import re
import runpy
import struct
import types
import zlib

import unreal

ROOT = os.environ.get("SHADOWGODS_ART_ROOT", "J:/ShadowGodsArt").replace("\\", "/")
TEX_SRC = os.path.join(ROOT, "Source", "Textures")
AUDIO_SRC = os.path.join(ROOT, "Source", "Audio")
PLUGIN_CONTENT = os.path.join(ROOT, "Plugins", "ShadowGodsArt", "Content")
MOUNT = "/ShadowGodsArt"
TEX_DIR = MOUNT + "/Textures"
MAT_DIR = MOUNT + "/Materials"
MANNEQUIN_SRC = "/Game/Characters/Mannequins"
MANNEQUIN_DST = MOUNT + "/Characters/Mannequins"

# Used when manifest.json lacks a material (centimetres of world per texture repeat).
DEFAULT_TILE_CM = 250.0
CHARACTER_UV_SCALE = 4.0

TERRAIN_LAYERS = ["Ground_AutumnGrass", "Ground_Mud", "Ground_Cobble", "Ground_Scorched", "Ground_ForestFloor"]
# Per-layer base-colour multipliers in MI_Terrain_Vale. Neutral since the 2026-11 recalibration put the
# ground sets on their albedo targets (materials review 4.3: drop the tints, keep the parameters at 1);
# set explicitly so an existing instance loses the old darkening (L0 was 0.62).
TERRAIN_TINTS = {f"L{index}_Tint": (1.0, 1.0, 1.0, 1.0) for index in range(len(TERRAIN_LAYERS))}

# Per texture category (manifest.json): how the v2 surface instances weather.
# (MossAmount, Porosity, DustAmount); "bright" (Galeport) sets get a fifth of the moss.
WEATHER_BY_CATEGORY = {
    "stone": (0.35, 0.5, 1.0),
    "wall": (0.15, 0.6, 1.0),
    "roof": (0.3, 0.4, 1.0),
    "wood": (0.25, 0.7, 1.0),
    "ground": (0.2, 0.7, 1.0),
    "metal": (0.0, 0.0, 0.6),
    "fabric": (0.0, 0.9, 0.6),
    "organic": (0.0, 0.6, 0.3),
    "foliage": (0.0, 0.6, 0.3),
    "glass": (0.0, 0.0, 0.3),
}
SHARED_MAPS = {"Macro": ("T_SG_Macro", "ORM"), "Grunge": ("T_SG_Grunge", "ORM"), "Detail": ("T_SG_DetailNormal", "N")}

# (instance name, base surface, emissive linear colour)
GLOW_MATERIALS = [
    ("Shrine", "Stone_Masonry", (6.0, 4.2, 1.6)),
    ("CultFire", "Stone_Rock", (1.2, 6.0, 1.4)),
    ("Ember", "Stone_Rock", (14.0, 4.5, 0.9)),
    ("Candle", "Bone_Aged", (5.0, 3.0, 1.2)),
    ("Corona", "Bone_Aged", (40.0, 30.0, 18.0)),
    ("Rune", "Stone_Masonry", (0.22, 0.07, 0.8)),
]

ANIM_DIR = MANNEQUIN_DST + "/Anims"
GUARD_SOURCE = ANIM_DIR + "/Unarmed/Attack/MM_ChargedAttack"
GUARD_SOURCE_SECONDS = 1.55
GUARD_BASE = ANIM_DIR + "/Unarmed/MM_Idle"
GUARD_ASSET = ANIM_DIR + "/Guard/MM_Guard_Additive"
GUARD_BONE_PREFIXES = ("clavicle_", "upperarm_", "lowerarm_", "hand_", "weapon_", "thumb_", "index_", "middle_", "ring_", "pinky_")

STEPS = {step.strip() for step in os.environ.get("SHADOWGODS_ART_STEPS", "").split(",") if step.strip()}


def wants(step):
    return not STEPS or step in STEPS


AT = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary


def log(message):
    unreal.log("[ShadowGodsArt] " + message)


def fail(message):
    unreal.log_error("[ShadowGodsArt] " + message)
    raise RuntimeError(message)


# --- helpers ---------------------------------------------------------------------------------

def write_png(path, width, height, rgb):
    """A tiny solid-colour PNG without PIL (the editor's Python has no third-party packages)."""
    row = b"\x00" + bytes(rgb) * width
    raw = row * height

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    with open(path, "wb") as handle:
        handle.write(b"\x89PNG\r\n\x1a\n")
        handle.write(chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)))
        handle.write(chunk(b"IDAT", zlib.compress(raw)))
        handle.write(chunk(b"IEND", b""))


def asset_file(package_path):
    """On-disk .uasset for a /ShadowGodsArt/... package."""
    relative = package_path[len(MOUNT) + 1:]
    return os.path.join(PLUGIN_CONTENT, relative + ".uasset")


# Per map kind: (compression, sRGB, LOD group or None). Anything else is base colour.
# ORM is BC7: BC1 (TC_MASKS) fits one colour line per 4x4 block, so AO, roughness and metallic bled
# into each other. A linear BC7 texture is a Linear Color sampler to the material (ORM_SAMPLER).
# The height (T_<Name>_H, 16-bit) is a linear greyscale mask kept uncompressed (G16): BC1 would band
# a height blend, and TC_ALPHA (BC4) reads the alpha channel, which a greyscale PNG does not have.
TEXTURE_SETTINGS = {
    "N": (unreal.TextureCompressionSettings.TC_NORMALMAP, False, unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP),
    "ORM": (unreal.TextureCompressionSettings.TC_BC7, False, None),
    "H": (unreal.TextureCompressionSettings.TC_GRAYSCALE, False, None),
}
# The height only places weather layers (M_SG_Surface's UseHeight): 1024 px is plenty, and an
# uncompressed 16-bit 2048 px map would cost 8 MB per set.
MAX_TEXTURE_SIZE = {"H": 1024}
ORM_SAMPLER = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
HEIGHT_SAMPLER = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE


def apply_texture_settings(texture, kind):
    """Set the kind's compression, sRGB and LOD group; True when something changed."""
    compression, srgb, lod_group = TEXTURE_SETTINGS.get(kind, (unreal.TextureCompressionSettings.TC_DEFAULT, True, None))
    wanted = {"compression_settings": compression, "srgb": srgb}
    if lod_group is not None:
        wanted["lod_group"] = lod_group
    if kind in MAX_TEXTURE_SIZE:
        wanted["max_texture_size"] = MAX_TEXTURE_SIZE[kind]
    changed = False
    for key, value in wanted.items():
        if texture.get_editor_property(key) != value:
            texture.set_editor_property(key, value)
            changed = True
    return changed


def import_texture(png_path, name, kind):
    package = f"{TEX_DIR}/{name}"
    target = asset_file(package)
    if os.path.exists(target) and os.path.getmtime(target) >= os.path.getmtime(png_path):
        texture = EAL.load_asset(package)
        if texture:
            if apply_texture_settings(texture, kind):
                EAL.save_loaded_asset(texture, False)
                log(f"updated the settings of {name}")
            return texture

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", png_path)
    task.set_editor_property("destination_path", TEX_DIR)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    AT.import_asset_tasks([task])

    texture = EAL.load_asset(package)
    if not texture:
        fail(f"import failed: {png_path}")
    apply_texture_settings(texture, kind)
    EAL.save_loaded_asset(texture, False)
    log(f"imported {name}")
    return texture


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


def constant(material, value, x, y):
    return node(material, unreal.MaterialExpressionConstant, x, y, r=value)


def lerp(material, a, a_out, b, b_out, alpha, alpha_out, x, y):
    expression = node(material, unreal.MaterialExpressionLinearInterpolate, x, y)
    link(a, a_out, expression, "A")
    link(b, b_out, expression, "B")
    link(alpha, alpha_out, expression, "Alpha")
    return expression


def constant3(material, value, x, y):
    return node(material, unreal.MaterialExpressionConstant3Vector, x, y, constant=unreal.LinearColor(value[0], value[1], value[2], 1.0))


def mask(material, source, source_output, channels, x, y):
    expression = node(material, unreal.MaterialExpressionComponentMask, x, y,
                      r="r" in channels, g="g" in channels, b="b" in channels, a="a" in channels)
    link(source, source_output, expression, "")
    return expression


def static_switch(material, name, true_node, true_out, false_node, false_out, x, y):
    """A static switch parameter, off in the master (instances opt in)."""
    expression = node(material, unreal.MaterialExpressionStaticSwitchParameter, x, y, parameter_name=name, default_value=False)
    link(true_node, true_out, expression, "True")
    link(false_node, false_out, expression, "False")
    return expression


def finish_material(material, check=False):
    """Recompile and save. With check (the v2 masters), compile errors stop the build before the
    master is saved, so the plugin keeps its previous master and instances (see art-pipeline.md)."""
    errors = MEL.recompile_material(material) or []
    if check and errors:
        for error in errors:
            unreal.log_error(f"[ShadowGodsArt] {material.get_name()}: {error}")
        fail(f"{material.get_name()} failed to compile ({len(errors)} error(s)); not saved")
    EAL.save_loaded_asset(material, False)


def tool_module(file_name):
    """A plain-Python helper next to this script (material_layers.py, shared_maps.py)."""
    here = os.path.dirname(os.path.abspath(globals().get("__file__", "")))
    path = os.path.join(here, file_name)
    if not os.path.exists(path):
        fail(f"{file_name} missing next to import_art.py ({path}); stage the whole Tools/art folder")
    return types.SimpleNamespace(**runpy.run_path(path, run_name=file_name[:-3]))


# --- materials -------------------------------------------------------------------------------

def custom_layers(material, code, inputs, sources, mpc, output_type, x, y, description, outputs=()):
    """A Custom node fed from a material_layers.py input table: samples and geometry come from
    `sources` ({key: (node, pin)}); parameters and MPC_SG_World reads are made here."""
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


def build_surface_material(defaults, shared):
    """M_SG_Surface v2: the v1 parameters (UVScale, BaseColorTex, NormalTex, ORMTex, Color,
    NormalStrength, RoughnessScale, MetallicScale, EmissiveColor) and the "world" step's (Porosity,
    WetRoughness, EmissiveDay, EmissiveNight) keep their names and meaning; the layer stack is
    material_layers.py's SURFACE_CODE. MPC_SG_World is read directly, so "world" leaves it alone."""
    layers = tool_module("material_layers.py")
    material = get_or_create(MAT_DIR, "M_SG_Surface", unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(material)
    material.set_editor_property("used_with_skeletal_mesh", True)
    mpc = ensure_world_parameters()
    color_sampler = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
    normal_sampler = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL

    coords = node(material, unreal.MaterialExpressionTextureCoordinate, -3200, 0)
    uv_scale = scalar(material, "UVScale", 1.0, -3200, 120)
    uv = binary(material, unreal.MaterialExpressionMultiply, coords, "", uv_scale, "", -3000, 40)
    tiles = {name: scalar(material, name, value, -3200, 300 + index * 80) for index, (name, value) in enumerate(layers.TILING_PARAMS)}

    def tiled(key, y):
        return binary(material, unreal.MaterialExpressionDivide, coords, "", tiles[key], "", -3000, y)

    base = texture_param(material, "BaseColorTex", defaults["BC"], color_sampler, -2600, -900)
    normal = texture_param(material, "NormalTex", defaults["N"], normal_sampler, -2600, -600)
    masks = texture_param(material, "ORMTex", defaults["ORM"], ORM_SAMPLER, -2600, -300)
    height = texture_param(material, "HeightTex", defaults["H"], HEIGHT_SAMPLER, -2600, 0)
    for sampler in (base, normal, masks, height):
        link(uv, "", sampler, "UVs")
    # The texture's mean colour (its 1x1 mip) for the dye's value match.
    base_mean = node(material, unreal.MaterialExpressionTextureSampleParameter2D, -2600, -1200,
                     parameter_name="BaseColorTex", texture=defaults["BC"], sampler_type=color_sampler,
                     sampler_source=unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS,
                     mip_value_mode=unreal.TextureMipValueMode.TMVM_MIP_LEVEL, const_mip_value=14)
    height_on = static_switch(material, "UseHeight", height, "R", constant(material, 0.5, -2400, 80), "", -2200, 0)

    macro = texture_param(material, "MacroTex", shared["Macro"], ORM_SAMPLER, -2600, 300)
    link(tiled("MacroTileCm", 300), "", macro, "UVs")
    anti_uv = custom(material, layers.ANTI_TILE_UV, ["UV"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, -2900, 600, "AntiTileUV")
    link(uv, "", anti_uv, "UV")
    base2 = texture_param(material, "BaseColorTex", defaults["BC"], color_sampler, -2600, 600)
    masks2 = texture_param(material, "ORMTex", defaults["ORM"], ORM_SAMPLER, -2600, 900)
    for sampler in (base2, masks2):
        link(anti_uv, "", sampler, "UVs")
    macro_on = static_switch(material, "UseMacro", macro, "RGB", constant3(material, (0.5, 0.5, 0.5), -2400, 380), "", -2200, 300)
    base2_on = static_switch(material, "UseMacro", base2, "RGB", base, "RGB", -2200, 600)
    masks2_on = static_switch(material, "UseMacro", masks2, "RGB", masks, "RGB", -2200, 900)

    grunge = texture_param(material, "GrungeTex", shared["Grunge"], ORM_SAMPLER, -2600, 1200)
    link(tiled("GrungeTileCm", 1200), "", grunge, "UVs")
    grunge_on = static_switch(material, "UseMacro", grunge, "RGB", constant3(material, (0.5, 0.5, 0.5), -2400, 1280), "", -2200, 1200)
    detail = texture_param(material, "DetailNormalTex", shared["Detail"], normal_sampler, -2600, 1500)
    link(tiled("DetailTileCm", 1500), "", detail, "UVs")
    detail_on = static_switch(material, "UseDetail", detail, "RGB", constant3(material, (0.0, 0.0, 1.0), -2400, 1580), "", -2200, 1500)

    vertex_color = node(material, unreal.MaterialExpressionVertexColor, -2600, 1800)
    sources = {
        "BC": (base, "RGB"), "BCMean": (base_mean, "RGB"), "ORM": (masks, "RGB"), "N": (normal, "RGB"),
        "H": (height_on, ""), "Macro": (macro_on, ""), "BC2": (base2_on, ""), "ORM2": (masks2_on, ""),
        "Grunge": (grunge_on, ""), "Detail": (detail_on, ""),
        "VertexRGB": (vertex_color, ""),
        "WorldPos": (node(material, unreal.MaterialExpressionWorldPosition, -2600, 1900), ""),
        "VertexNormal": (node(material, unreal.MaterialExpressionVertexNormalWS, -2600, 2000), ""),
        "PixelDepth": (node(material, unreal.MaterialExpressionPixelDepth, -2600, 2100), ""),
        "ObjectPos": (node(material, unreal.MaterialExpressionObjectPositionWS, -2600, 2200), ""),
        "ObjectSize": (node(material, unreal.MaterialExpressionObjectBounds, -2600, 2300), ""),
        "Time": (node(material, unreal.MaterialExpressionTime, -2600, 2400), ""),
    }
    outputs = [(name, CUSTOM_OUTPUT_TYPES[kind]) for name, kind in layers.LAYER_OUTPUTS]
    stack = custom_layers(material, layers.SURFACE_CODE, layers.SURFACE_INPUTS, sources, mpc,
                          unreal.CustomMaterialOutputType.CMOT_FLOAT4, -1200, 0, "SurfaceLayers", outputs)
    to_property(mask(material, stack, "", "rgb", -700, -100), "", unreal.MaterialProperty.MP_BASE_COLOR)
    to_property(mask(material, stack, "", "a", -700, 0), "", unreal.MaterialProperty.MP_ROUGHNESS)
    to_property(stack, "NormalOut", unreal.MaterialProperty.MP_NORMAL)
    to_property(mask(material, stack, "MetalAO", "r", -700, 100), "", unreal.MaterialProperty.MP_METALLIC)
    to_property(mask(material, stack, "MetalAO", "g", -700, 200), "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)

    emissive = custom_layers(material, layers.EMISSIVE_CODE, layers.EMISSIVE_INPUTS, sources, mpc,
                             unreal.CustomMaterialOutputType.CMOT_FLOAT3, -1200, 2600, "SurfaceEmissive")
    to_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    finish_material(material, check=True)
    log("built M_SG_Surface (v2)")
    return material


def build_terrain_material(defaults):
    """Base layer plus four layers weighted by vertex colour R, G, B, A, sharpened by each layer's
    ambient occlusion (a height proxy), with a large-scale brightness variation against tiling."""
    material = get_or_create(MAT_DIR, "M_SG_Terrain", unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(material)

    coords = node(material, unreal.MaterialExpressionTextureCoordinate, -3200, 0)
    vertex_color = node(material, unreal.MaterialExpressionVertexColor, -3200, -900)
    contrast = scalar(material, "BlendContrast", 4.0, -3200, -700)
    noise = scalar(material, "BlendNoise", 0.5, -3200, -600)
    half = constant(material, 0.5, -3200, -500)

    layers = []
    for index in range(len(TERRAIN_LAYERS)):
        y = index * 700 - 1400
        uv_scale = scalar(material, f"L{index}_UVScale", 1.0 / DEFAULT_TILE_CM, -3000, y + 300)
        uv = binary(material, unreal.MaterialExpressionMultiply, coords, "", uv_scale, "", -2800, y + 300)
        base = texture_param(material, f"L{index}_BC", defaults["BC"], unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -2500, y)
        normal = texture_param(material, f"L{index}_N", defaults["N"], unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, -2500, y + 220)
        masks = texture_param(material, f"L{index}_ORM", defaults["ORM"], ORM_SAMPLER, -2500, y + 440)
        for sampler in (base, normal, masks):
            link(uv, "", sampler, "UVs")
        tint = vector(material, f"L{index}_Tint", (1.0, 1.0, 1.0, 1.0), -2300, y - 120)
        tinted_base = binary(material, unreal.MaterialExpressionMultiply, base, "RGB", tint, "", -2200, y)
        layers.append((tinted_base, normal, masks))

    color, normal_out, masks_out = layers[0][0], layers[0][1], layers[0][2]
    color_pin, normal_pin, masks_pin = "", "RGB", "RGB"
    for index, channel in enumerate(["R", "G", "B", "A"], start=1):
        base, normal, masks = layers[index]
        x = -2000 + index * 300
        y = index * 700 - 1400
        # w' = saturate(((w - 0.5) + (height - 0.5) * BlendNoise) * BlendContrast + 0.5)
        height = binary(material, unreal.MaterialExpressionSubtract, masks, "R", half, "", x, y - 200)
        height = binary(material, unreal.MaterialExpressionMultiply, height, "", noise, "", x, y - 140)
        weight = binary(material, unreal.MaterialExpressionSubtract, vertex_color, channel, half, "", x, y - 80)
        weight = binary(material, unreal.MaterialExpressionAdd, weight, "", height, "", x, y - 20)
        weight = binary(material, unreal.MaterialExpressionMultiply, weight, "", contrast, "", x, y + 40)
        weight = binary(material, unreal.MaterialExpressionAdd, weight, "", half, "", x, y + 100)
        clamped = node(material, unreal.MaterialExpressionSaturate, x, y + 160)
        link(weight, "", clamped, "")
        color = lerp(material, color, color_pin, base, "", clamped, "", x + 150, y)
        normal_out = lerp(material, normal_out, normal_pin, normal, "RGB", clamped, "", x + 150, y + 220)
        masks_out = lerp(material, masks_out, masks_pin, masks, "RGB", clamped, "", x + 150, y + 440)
        color_pin = normal_pin = masks_pin = ""

    # Macro variation: a very low-frequency sample of the mud layer's AO brightens/darkens the ground.
    macro_scale = scalar(material, "MacroScale", 1.0 / 3500.0, -900, 900)
    macro_uv = binary(material, unreal.MaterialExpressionMultiply, coords, "", macro_scale, "", -700, 900)
    macro = texture_param(material, "L1_ORM", defaults["ORM"], ORM_SAMPLER, -500, 900)
    link(macro_uv, "", macro, "UVs")
    macro_strength = scalar(material, "MacroStrength", 0.35, -500, 1100)
    low = binary(material, unreal.MaterialExpressionSubtract, constant(material, 1.0, -350, 1150), "", macro_strength, "", -250, 1150)
    high = binary(material, unreal.MaterialExpressionAdd, constant(material, 1.0, -350, 1250), "", macro_strength, "", -250, 1250)
    factor = lerp(material, low, "", high, "", macro, "R", -100, 1000)
    tinted = binary(material, unreal.MaterialExpressionMultiply, color, "", factor, "", 0, 0)

    to_property(tinted, "", unreal.MaterialProperty.MP_BASE_COLOR)
    to_property(normal_out, "", unreal.MaterialProperty.MP_NORMAL)
    mask_split = node(material, unreal.MaterialExpressionComponentMask, 100, 400, r=True, g=False, b=False, a=False)
    link(masks_out, "", mask_split, "")
    rough_split = node(material, unreal.MaterialExpressionComponentMask, 100, 500, r=False, g=True, b=False, a=False)
    link(masks_out, "", rough_split, "")
    metal_split = node(material, unreal.MaterialExpressionComponentMask, 100, 600, r=False, g=False, b=True, a=False)
    link(masks_out, "", metal_split, "")
    to_property(mask_split, "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    to_property(rough_split, "", unreal.MaterialProperty.MP_ROUGHNESS)
    to_property(metal_split, "", unreal.MaterialProperty.MP_METALLIC)

    finish_material(material)
    log("built M_SG_Terrain")
    return material


SWITCH_PROBLEMS = []


def set_static_switch(instance, name, value):
    """A static switch override on an instance; a failure is reported once and leaves the master's
    default (off), so the instance renders without that feature rather than not at all."""
    try:
        MEL.set_material_instance_static_switch_parameter_value(
            instance, name, bool(value), unreal.MaterialParameterAssociation.GLOBAL_PARAMETER, False)
    except Exception as error:
        if not SWITCH_PROBLEMS:
            unreal.log_warning(f"[ShadowGodsArt] static switch {name} not set on {instance.get_name()} ({error}); features stay off")
        SWITCH_PROBLEMS.append(f"{instance.get_name()}.{name}")


def make_instance(name, parent, textures, scalars=None, vectors=None, switches=None):
    instance = get_or_create(MAT_DIR, name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, parent)
    for parameter, texture in textures.items():
        MEL.set_material_instance_texture_parameter_value(instance, parameter, texture)
    for parameter, value in (scalars or {}).items():
        MEL.set_material_instance_scalar_parameter_value(instance, parameter, value)
    for parameter, value in (vectors or {}).items():
        MEL.set_material_instance_vector_parameter_value(instance, parameter, unreal.LinearColor(*value))
    for parameter, value in (switches or {}).items():
        set_static_switch(instance, parameter, value)
    MEL.update_material_instance(instance)
    EAL.save_loaded_asset(instance, False)
    return instance


def surface_settings(entry):
    """Weather scalars for a world instance of a texture set, from its manifest entry."""
    moss, porosity, dust = WEATHER_BY_CATEGORY.get(entry.get("category", ""), (0.0, 0.5, 0.6))
    if entry.get("family") == "bright":
        moss *= 0.2
    return {"MossAmount": moss, "Porosity": porosity, "DustAmount": dust}


# Characters and glows: no vertex masks (the mannequin's colours are not SGDE masks), no ground
# dirt, moss or dust, and none of the switched features (their UVs are 0..1, not centimetres).
CHARACTER_SCALARS = {"VertexMaskAmount": 0.0, "FootDirtAmount": 0.0, "MossAmount": 0.0, "DustAmount": 0.0}
NO_SWITCHES = {"UseMacro": False, "UseDetail": False, "UseHeight": False}


# --- mannequin -------------------------------------------------------------------------------

def move_mannequin():
    if EAL.does_asset_exist(MANNEQUIN_DST + "/Meshes/SKM_Manny_Simple"):
        log("mannequin already in the plugin")
        return
    if not EAL.does_directory_exist(MANNEQUIN_SRC) or not EAL.list_assets(MANNEQUIN_SRC, True, False):
        unreal.log_warning("[ShadowGodsArt] mannequin source /Game/Characters/Mannequins not found; skipped (build_art.bat copies it from the engine templates)")
        return
    if not EAL.rename_directory(MANNEQUIN_SRC, MANNEQUIN_DST):
        fail("moving the mannequin into the plugin failed")
    log("moved the mannequin into " + MANNEQUIN_DST)


# --- guard pose ------------------------------------------------------------------------------

def build_guard_pose():
    """MM_Guard_Additive: MM_Idle with the arm tracks replaced by the guard frame, made additive
    against MM_Idle itself (frame by frame), so every bone but the arms adds nothing."""
    version = f"{GUARD_SOURCE}@{GUARD_SOURCE_SECONDS}"
    if not EAL.does_asset_exist(GUARD_SOURCE) or not EAL.does_asset_exist(GUARD_BASE):
        unreal.log_warning("[ShadowGodsArt] mannequin animations missing; guard pose skipped")
        return
    if EAL.does_asset_exist(GUARD_ASSET):
        if EAL.get_metadata_tag(unreal.load_asset(GUARD_ASSET), "SGGuardSource") == version:
            log("guard pose up to date")
            return
        EAL.delete_asset(GUARD_ASSET)
    if not EAL.duplicate_asset(GUARD_BASE, GUARD_ASSET):
        fail("duplicating MM_Idle for the guard pose failed")

    library = unreal.AnimationLibrary
    source = unreal.load_asset(GUARD_SOURCE)
    base = unreal.load_asset(GUARD_BASE)
    guard = unreal.load_asset(GUARD_ASSET)
    keys = library.get_num_keys(guard)
    bones = [str(name) for name in library.get_animation_track_names(guard) if str(name).startswith(GUARD_BONE_PREFIXES)]
    controller = guard.controller
    controller.open_bracket("Guard pose", False)
    for bone in bones:
        pose = library.get_bone_pose_for_time(source, bone, GUARD_SOURCE_SECONDS, False)
        controller.set_bone_track_keys(bone, [pose.translation] * keys, [pose.rotation] * keys, [pose.scale3d] * keys, False)
    controller.close_bracket(False)
    library.set_additive_animation_type(guard, unreal.AdditiveAnimationType.AAT_LOCAL_SPACE_BASE)
    library.set_additive_base_pose_type(guard, unreal.AdditiveBasePoseType.ABPT_ANIM_SCALED)
    guard.set_editor_property("ref_pose_seq", base)
    EAL.set_metadata_tag(guard, "SGGuardSource", version)
    EAL.save_loaded_asset(guard, False)
    log(f"built the guard pose ({len(bones)} arm bones, {keys} keys)")


# --- audio -----------------------------------------------------------------------------------

def import_audio():
    if not os.path.isdir(AUDIO_SRC):
        unreal.log_warning(f"[ShadowGodsArt] no sounds in {AUDIO_SRC}; audio skipped (run generate_audio.py)")
        return
    loops = set()
    manifest_path = os.path.join(AUDIO_SRC, "manifest.json")
    if os.path.exists(manifest_path):
        with open(manifest_path, "r", encoding="utf-8") as handle:
            manifest = json.load(handle)
        entries = manifest if isinstance(manifest, list) else manifest.get("sounds", [])
        loops = {entry["name"] for entry in entries if entry.get("loop")}

    pending = []
    for folder in sorted(os.listdir(AUDIO_SRC)):
        folder_path = os.path.join(AUDIO_SRC, folder)
        if folder.startswith("_") or not os.path.isdir(folder_path):
            continue
        for file_name in sorted(os.listdir(folder_path)):
            if not file_name.lower().endswith(".wav"):
                continue
            stem = file_name[:-4]
            wav = os.path.join(folder_path, file_name)
            package = f"{MOUNT}/Audio/{folder}/{stem}"
            uasset = asset_file(package)
            if os.path.exists(uasset) and os.path.getmtime(uasset) >= os.path.getmtime(wav):
                continue
            task = unreal.AssetImportTask()
            task.filename = wav
            task.destination_path = f"{MOUNT}/Audio/{folder}"
            task.destination_name = stem
            task.replace_existing = True
            task.automated = True
            task.save = False
            pending.append((task, package, stem))
    if pending:
        AT.import_asset_tasks([task for task, _, _ in pending])
    for _, package, stem in pending:
        sound = unreal.load_asset(package)
        if not sound:
            fail(f"importing {package} failed")
        sound.set_editor_property("looping", re.sub(r"_\d\d$", "", stem) in loops)
        EAL.save_loaded_asset(sound, False)
    log(f"imported {len(pending)} sounds ({len(loops)} looping sounds in the manifest)")


# --- SGDE meshes -----------------------------------------------------------------------------

def import_sgde_meshes():
    """The "meshes" step: SGDE's own importer builds its materials and Meshes/<Kit>/SM_<Name>."""
    if not wants("meshes"):
        return
    here = os.path.dirname(os.path.abspath(globals().get("__file__", "")))
    script = os.environ.get("SHADOWGODS_SGDE_IMPORT") or os.path.join(here, "..", "shadow-god-design-engine", "ue", "import_meshes.py")
    if not os.path.exists(script):
        unreal.log_warning(f"[ShadowGodsArt] SGDE importer not found ({script}); meshes skipped")
        return
    runpy.run_path(script, run_name="sgde_import_meshes")["main"]()

# --- sky and weather -------------------------------------------------------------------------
# The time-of-day and weather assets AShadowGodsSkyDirector drives (Game/Docs/art-pipeline.md,
# "Lighting, sky and weather"). Step "sky" builds them; step "world" wires MPC_SG_World into the
# existing M_SG_Surface and M_SG_Terrain without rebuilding them (it leaves a graph alone if it
# already reads the collection), so it is safe on top of any version of the masters.

SKY_TEX_SRC = os.path.join(ROOT, "Source", "Sky")
WORLD_MPC = "MPC_SG_World"
# Every parameter the plugin's materials may read. Missing ones are added, existing ones (and the
# ids materials reference them by) are kept.
WORLD_SCALARS = [
    ("NightFactor", 0.0),     # 0 by day, 1 at deep night
    ("Wetness", 0.0),         # rain-soaked surfaces
    ("Puddles", 0.0),         # standing water on level ground
    ("RainIntensity", 0.0),
    ("Lightning", 0.0),       # a strike's flash, 0..1
    ("WindStrength", 0.3),
    ("Snow", 0.0),
    ("SnowLineZ", 150000.0),
    ("Dust", 0.2),
]
WORLD_VECTORS = [("WindDir", (1.0, 0.3, 0.0, 0.0))]
# Glow instances: at night each one's brightest channel is scaled to about GLOW_NIGHT_PEAK (cd/m2,
# 2-3 EV above the night exposure's mid-grey, so windows glow without clipping); by day they drop
# to GLOW_DAY_SHARE of that (the day exposure makes them vanish anyway).
GLOW_NIGHT_PEAK = 0.9
GLOW_DAY_SHARE = 0.35


def write_png_rgb(path, width, height, pixels):
    """An RGB8 PNG from a flat bytearray (row-major, 3 bytes per pixel)."""
    stride = width * 3
    raw = bytearray()
    for row in range(height):
        raw.append(0)
        raw.extend(pixels[row * stride:(row + 1) * stride])

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    with open(path, "wb") as handle:
        handle.write(b"\x89PNG\r\n\x1a\n")
        handle.write(chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)))
        handle.write(chunk(b"IDAT", zlib.compress(bytes(raw), 6)))
        handle.write(chunk(b"IEND", b""))


def generate_starfield(path, width=4096, height=2048, count=9000, seed=1717):
    """Equirectangular star map in the celestial frame (v = 0 at the celestial north pole). Stars
    are round on the sky: their footprint widens towards the poles as the map stretches there."""
    import math
    import random
    rng = random.Random(seed)
    pixels = bytearray(width * height * 3)
    tints = [(0.72, 0.84, 1.0), (1.0, 1.0, 1.0), (1.0, 0.94, 0.82), (1.0, 0.8, 0.62)]
    for _ in range(count):
        z = rng.uniform(-1.0, 1.0)
        lon = rng.uniform(0.0, 2.0 * math.pi)
        lat = math.asin(z)
        bright = rng.random() ** 7.0
        value = 0.1 + 0.9 * bright
        radius = 0.55 + 1.5 * bright
        roll = rng.random()
        tint = tints[0] if roll < 0.15 else tints[1] if roll < 0.68 else tints[2] if roll < 0.92 else tints[3]
        cx = lon / (2.0 * math.pi) * width
        cy = (0.5 - lat / math.pi) * height
        rx = radius / max(math.cos(lat), 0.04)
        ry = radius
        for py in range(int(cy - ry - 1.5), int(cy + ry + 2.5)):
            if py < 0 or py >= height:
                continue
            dy = (py + 0.5 - cy) / ry
            for px in range(int(cx - rx - 1.5), int(cx + rx + 2.5)):
                dx = (px + 0.5 - cx) / rx
                weight = math.exp(-(dx * dx + dy * dy) * 2.2)
                if weight < 0.02:
                    continue
                index = ((py * width) + (px % width)) * 3
                for channel in range(3):
                    add = int(255.0 * value * weight * tint[channel])
                    pixels[index + channel] = min(255, pixels[index + channel] + add)
    write_png_rgb(path, width, height, pixels)


def generate_sky_band(path, width=512, height=256, seed=23):
    """The galaxy's faint band: a tilted great circle in the same celestial frame as the stars,
    broken up by value noise and darker dust lanes."""
    import math
    import random
    rng = random.Random(seed)
    lattice_size = 24
    lattice = [rng.random() for _ in range(lattice_size ** 3)]

    def lattice_at(x, y, z):
        return lattice[((x % lattice_size) * lattice_size + (y % lattice_size)) * lattice_size + (z % lattice_size)]

    def value_noise(x, y, z):
        ix, iy, iz = int(math.floor(x)), int(math.floor(y)), int(math.floor(z))
        fx, fy, fz = x - ix, y - iy, z - iz
        fx, fy, fz = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy), fz * fz * (3 - 2 * fz)
        result = 0.0
        for dz in (0, 1):
            for dy in (0, 1):
                for dx in (0, 1):
                    w = (fx if dx else 1 - fx) * (fy if dy else 1 - fy) * (fz if dz else 1 - fz)
                    result += w * lattice_at(ix + dx, iy + dy, iz + dz)
        return result

    tilt = math.radians(62.0)
    pole = (math.sin(tilt), 0.0, math.cos(tilt))
    pixels = bytearray(width * height * 3)
    for py in range(height):
        lat = (0.5 - (py + 0.5) / height) * math.pi
        for px in range(width):
            lon = (px + 0.5) / width * 2.0 * math.pi
            d = (math.cos(lat) * math.cos(lon), math.cos(lat) * math.sin(lon), math.sin(lat))
            s = d[0] * pole[0] + d[1] * pole[1] + d[2] * pole[2]
            band = math.exp(-(s / 0.2) ** 2)
            if band < 0.01:
                continue
            p = (d[0] + 2.0, d[1] + 2.0, d[2] + 2.0)
            n = 0.55 * value_noise(p[0] * 3, p[1] * 3, p[2] * 3) + 0.3 * value_noise(p[0] * 7, p[1] * 7, p[2] * 7) + 0.15 * value_noise(p[0] * 17, p[1] * 17, p[2] * 17)
            lanes = 1.0 - 0.65 * max(0.0, min(1.0, (value_noise(p[0] * 9 + 5, p[1] * 9, p[2] * 9) - 0.45) * 4.0)) * math.exp(-(s / 0.06) ** 2)
            value = band * (0.35 + 0.65 * n) * lanes
            byte = max(0, min(255, int(255.0 * value)))
            index = (py * width + px) * 3
            pixels[index] = pixels[index + 1] = pixels[index + 2] = byte
    write_png_rgb(path, width, height, pixels)


def import_sky_texture(png_path, name):
    """Sky maps: sRGB colour, full resolution always (the sky dome samples mip 0 only)."""
    package = f"{TEX_DIR}/{name}"
    target = asset_file(package)
    if os.path.exists(target) and os.path.getmtime(target) >= os.path.getmtime(png_path):
        texture = EAL.load_asset(package)
        if texture:
            return texture
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", png_path)
    task.set_editor_property("destination_path", TEX_DIR)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    AT.import_asset_tasks([task])
    texture = EAL.load_asset(package)
    if not texture:
        fail(f"import failed: {png_path}")
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    texture.set_editor_property("srgb", True)
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_SKYBOX)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property("never_stream", True)
    EAL.save_loaded_asset(texture, False)
    log(f"imported {name}")
    return texture


def ensure_world_parameters():
    """MPC_SG_World with every parameter in WORLD_SCALARS/WORLD_VECTORS (missing ones appended)."""
    mpc = get_or_create(MAT_DIR, WORLD_MPC, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    scalars = list(mpc.get_editor_property("scalar_parameters"))
    vectors = list(mpc.get_editor_property("vector_parameters"))
    have_scalars = {str(p.get_editor_property("parameter_name")) for p in scalars}
    have_vectors = {str(p.get_editor_property("parameter_name")) for p in vectors}
    changed = False
    for name, default in WORLD_SCALARS:
        if name not in have_scalars:
            parameter = unreal.CollectionScalarParameter()
            parameter.set_editor_property("parameter_name", name)
            parameter.set_editor_property("default_value", default)
            scalars.append(parameter)
            changed = True
    for name, default in WORLD_VECTORS:
        if name not in have_vectors:
            parameter = unreal.CollectionVectorParameter()
            parameter.set_editor_property("parameter_name", name)
            parameter.set_editor_property("default_value", unreal.LinearColor(*default))
            vectors.append(parameter)
            changed = True
    if changed:
        mpc.set_editor_property("scalar_parameters", scalars)
        mpc.set_editor_property("vector_parameters", vectors)
        EAL.save_loaded_asset(mpc, False)
        log(f"MPC_SG_World: {len(scalars)} scalars, {len(vectors)} vectors")
    return mpc


def custom(material, code, inputs, output_type, x, y, description="", outputs=()):
    """A Custom node; outputs adds named extra outputs [(name, CustomMaterialOutputType)], which
    the code writes as inout parameters and links reach by name (the return value stays pin "")."""
    expression = node(material, unreal.MaterialExpressionCustom, x, y)
    expression.set_editor_property("code", code)
    expression.set_editor_property("output_type", output_type)
    expression.set_editor_property("description", description)
    custom_inputs = []
    for name in inputs:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        custom_inputs.append(entry)
    expression.set_editor_property("inputs", custom_inputs)
    if outputs:
        extra = []
        for name, kind in outputs:
            entry = unreal.CustomOutput()
            entry.set_editor_property("output_name", name)
            entry.set_editor_property("output_type", kind)
            extra.append(entry)
        expression.set_editor_property("additional_outputs", extra)
    return expression


CUSTOM_OUTPUT_TYPES = {
    "float": unreal.CustomMaterialOutputType.CMOT_FLOAT1,
    "float2": unreal.CustomMaterialOutputType.CMOT_FLOAT2,
    "float3": unreal.CustomMaterialOutputType.CMOT_FLOAT3,
    "float4": unreal.CustomMaterialOutputType.CMOT_FLOAT4,
}


def link_first(source, source_output, target, target_inputs):
    """Connects to the first of several possible input names (pin names vary between versions)."""
    for name in target_inputs:
        if MEL.connect_material_expressions(source, source_output, target, name):
            return
    fail(f"could not connect {source.get_name()}.{source_output} -> {target.get_name()}.{target_inputs}")


def collection(material, mpc, name, x, y):
    return node(material, unreal.MaterialExpressionCollectionParameter, x, y, collection=mpc, parameter_name=name)


def eye_adaptation_inverse(material, value, value_output, x, y):
    """Light values in display terms: a constant apparent brightness whatever the exposure."""
    expression = node(material, unreal.MaterialExpressionEyeAdaptationInverse, x, y)
    link_first(value, value_output, expression, ["LightValue", "Light Value", ""])
    return expression


SKY_STAR_UV = """
// Celestial frame: the pole is due north, LatitudeDeg above the horizon; the sky turns about it.
float lat = radians(LatitudeDeg);
float3 P = float3(cos(lat), 0, sin(lat));
float3 A = normalize(cross(float3(0, 1, 0), P));
float3 B = cross(P, A);
float3 d = normalize(Dir);
float lon = atan2(dot(d, B), dot(d, A)) + Rotation;
float decl = asin(clamp(dot(d, P), -1.0, 1.0));
return float2(frac(lon / 6.2831853 + 0.5), 0.5 - decl / 3.1415927);
"""

SKY_COMPOSE = """
float3 d = normalize(Dir);
float horizon = saturate(d.z * 5.0 + 0.04);
float3 night = (Stars + Band * float3(0.55, 0.62, 0.8) * BandStrength) * StarBrightness * horizon;
float3 e = normalize(EclipseDir);
float ang = acos(clamp(dot(d, e), -1.0, 1.0));
float disc = 1.0 - smoothstep(EclipseRadius * 0.992, EclipseRadius * 1.004, ang);
return (Atmosphere + night) * (1.0 - disc * EclipseDarkness) + SunDisk + MoonDisk * (1.0 - disc);
"""

SKY_CORONA = """
float3 d = normalize(Dir);
float3 e = normalize(EclipseDir);
float ang = acos(clamp(dot(d, e), -1.0, 1.0));
float edge = max(ang - EclipseRadius, 0.0) / EclipseRadius;
float3 up = abs(e.z) < 0.98 ? float3(0, 0, 1) : float3(1, 0, 0);
float3 ex = normalize(cross(up, e));
float3 ey = cross(e, ex);
float th = atan2(dot(d, ey), dot(d, ex));
float streamers = 0.45 + 0.55 * saturate(0.5 + 0.5 * sin(th * 5.0 + 1.3) * sin(th * 3.0 + 0.4 + Time * 0.05) + 0.25 * sin(th * 13.0 + 2.1));
float inside = step(EclipseRadius, ang);
return inside * (exp(-edge * 30.0) + 0.45 * streamers * exp(-edge * 4.0) + 0.08 * exp(-edge * 1.2));
"""


def build_sky_dome_material(stars, band):
    """M_SG_SkyDome: an IsSky dome that draws the sky atmosphere (with an IsSky mesh in the scene the
    atmosphere no longer draws sky pixels itself), the sun and moon discs, the turning star field
    and the galaxy band at night, and the eclipse - a dark disc behind the clouds with its corona."""
    material = get_or_create(MAT_DIR, "M_SG_SkyDome", unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(material)
    material.set_editor_property("is_sky", True)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)

    camera = node(material, unreal.MaterialExpressionCameraVectorWS, -2200, 0)
    direction = binary(material, unreal.MaterialExpressionMultiply, camera, "", constant(material, -1.0, -2200, 100), "", -2000, 0)

    latitude = scalar(material, "LatitudeDeg", 52.0, -2000, 200)
    rotation = scalar(material, "StarRotation", 0.0, -2000, 300)
    star_uv = custom(material, SKY_STAR_UV, ["Dir", "LatitudeDeg", "Rotation"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1700, 200, "StarUV")
    link(direction, "", star_uv, "Dir")
    link(latitude, "", star_uv, "LatitudeDeg")
    link(rotation, "", star_uv, "Rotation")

    samples = []
    for index, (name, texture) in enumerate((("StarTex", stars), ("BandTex", band))):
        sample = node(material, unreal.MaterialExpressionTextureSampleParameter2D, -1400, 150 + index * 260,
                      parameter_name=name, texture=texture, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,
                      mip_value_mode=unreal.TextureMipValueMode.TMVM_MIP_LEVEL, const_mip_value=0)
        link(star_uv, "", sample, "UVs")
        samples.append(sample)

    atmosphere = node(material, unreal.MaterialExpressionSkyAtmosphereViewLuminance, -1400, -300)
    sun_disk = node(material, unreal.MaterialExpressionSkyAtmosphereLightDiskLuminance, -1400, -200, light_index=0)
    moon_disk = node(material, unreal.MaterialExpressionSkyAtmosphereLightDiskLuminance, -1400, -100, light_index=1)

    star_brightness = scalar(material, "StarBrightness", 0.0, -1100, 400)
    band_strength = scalar(material, "BandStrength", 0.35, -1100, 480)
    eclipse_dir = vector(material, "EclipseDirection", (0.88, -0.25, 0.47, 0.0), -1100, 560)
    eclipse_radius = scalar(material, "EclipseRadius", 0.0385, -1100, 680)
    eclipse_dark = scalar(material, "EclipseDarkness", 0.7, -1100, 760)

    compose = custom(material, SKY_COMPOSE,
                     ["Dir", "Atmosphere", "SunDisk", "MoonDisk", "Stars", "Band", "BandStrength", "StarBrightness", "EclipseDir", "EclipseRadius", "EclipseDarkness"],
                     unreal.CustomMaterialOutputType.CMOT_FLOAT3, -700, 0, "SkyCompose")
    link(direction, "", compose, "Dir")
    link(atmosphere, "", compose, "Atmosphere")
    link(sun_disk, "", compose, "SunDisk")
    link(moon_disk, "", compose, "MoonDisk")
    link(samples[0], "RGB", compose, "Stars")
    link(samples[1], "R", compose, "Band")
    link(band_strength, "", compose, "BandStrength")
    link(star_brightness, "", compose, "StarBrightness")
    link(eclipse_dir, "", compose, "EclipseDir")
    link(eclipse_radius, "", compose, "EclipseRadius")
    link(eclipse_dark, "", compose, "EclipseDarkness")

    time = node(material, unreal.MaterialExpressionTime, -1100, 860)
    corona = custom(material, SKY_CORONA, ["Dir", "EclipseDir", "EclipseRadius", "Time"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, -700, 400, "Corona")
    link(direction, "", corona, "Dir")
    link(eclipse_dir, "", corona, "EclipseDir")
    link(eclipse_radius, "", corona, "EclipseRadius")
    link(time, "", corona, "Time")
    corona_color = vector(material, "CoronaColor", (1.0, 0.86, 0.62, 1.0), -700, 560)
    corona_glow = scalar(material, "CoronaGlow", 1.2, -700, 660)
    glow = binary(material, unreal.MaterialExpressionMultiply, corona, "", corona_color, "", -500, 450)
    glow = binary(material, unreal.MaterialExpressionMultiply, glow, "", corona_glow, "", -400, 450)
    # The corona keeps the same apparent brightness by day and by night.
    glow = eye_adaptation_inverse(material, glow, "", -300, 450)
    total = binary(material, unreal.MaterialExpressionAdd, compose, "", glow, "", -150, 100)
    to_property(total, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish_material(material)
    log("built M_SG_SkyDome")
    return material


RAIN_OFFSET = """
// Streaks live in a box that wraps around the camera, anchored to the world so they fall past it
// instead of travelling with it; each quad (all four corners at its centre) opens towards the camera.
float3 rel = Center - Velocity * Time - CameraLocal;
rel = (frac(rel / Box + 0.5) - 0.5) * Box;
float3 axis = normalize(-Velocity);
float3 view = normalize(rel + float3(0.01, 0.01, 0.01));
float3 right = normalize(cross(axis, view));
float len = Size.y * (0.6 + 0.8 * Random);
float3 corner = (UV.x - 0.5) * Size.x * right + (UV.y - 0.5) * len * axis;
return CameraLocal + rel + corner - Center;
"""

RAIN_OPACITY = """
float across = 1.0 - abs(UV.x * 2.0 - 1.0);
float along = sin(saturate(UV.y) * 3.1415927);
float fade = saturate((Depth - 40.0) / 120.0) * saturate((FadeEnd - Depth) / 500.0);
return across * across * along * fade * Opacity * step(Random, Intensity);
"""


def build_rain_material():
    """M_SG_Rain: translucent streaks for the camera-following rain mesh (AShadowGodsSkyDirector),
    animated entirely in the vertex shader."""
    material = get_or_create(MAT_DIR, "M_SG_Rain", unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(material)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)

    local = node(material, unreal.MaterialExpressionLocalPosition, -1800, -200)
    camera = node(material, unreal.MaterialExpressionCameraPositionWS, -1800, -100)
    origin = node(material, unreal.MaterialExpressionObjectPositionWS, -1800, 0)
    camera_local = binary(material, unreal.MaterialExpressionSubtract, camera, "", origin, "", -1600, -50)
    uv0 = node(material, unreal.MaterialExpressionTextureCoordinate, -1800, 100, coordinate_index=0)
    uv1 = node(material, unreal.MaterialExpressionTextureCoordinate, -1800, 200, coordinate_index=1)
    random_mask = node(material, unreal.MaterialExpressionComponentMask, -1600, 200, r=True, g=False, b=False, a=False)
    link(uv1, "", random_mask, "")
    time = node(material, unreal.MaterialExpressionTime, -1800, 300)
    box = vector(material, "Box", (3000.0, 3000.0, 1800.0, 0.0), -1800, 400)
    velocity = vector(material, "Velocity", (60.0, 25.0, -1000.0, 0.0), -1800, 500)
    size = vector(material, "Size", (1.1, 65.0, 0.0, 0.0), -1800, 600)

    offset = custom(material, RAIN_OFFSET, ["Center", "CameraLocal", "UV", "Random", "Time", "Box", "Velocity", "Size"],
                    unreal.CustomMaterialOutputType.CMOT_FLOAT3, -1300, 0, "RainOffset")
    for pin, source in (("Center", local), ("CameraLocal", camera_local), ("UV", uv0), ("Random", random_mask), ("Time", time), ("Box", box), ("Velocity", velocity), ("Size", size)):
        link(source, "", offset, pin)
    to_property(offset, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)

    depth = node(material, unreal.MaterialExpressionPixelDepth, -1300, 300)
    intensity = scalar(material, "RainIntensity", 0.0, -1300, 400)
    opacity_scale = scalar(material, "Opacity", 0.35, -1300, 480)
    fade_end = scalar(material, "FadeEnd", 1400.0, -1300, 560)
    opacity = custom(material, RAIN_OPACITY, ["UV", "Random", "Depth", "Intensity", "Opacity", "FadeEnd"],
                     unreal.CustomMaterialOutputType.CMOT_FLOAT1, -1000, 300, "RainOpacity")
    for pin, source in (("UV", uv0), ("Random", random_mask), ("Depth", depth), ("Intensity", intensity), ("Opacity", opacity_scale), ("FadeEnd", fade_end)):
        link(source, "", opacity, pin)
    soft = node(material, unreal.MaterialExpressionDepthFade, -750, 300)
    link_first(opacity, "", soft, ["Opacity", "InOpacity", ""])
    to_property(soft, "", unreal.MaterialProperty.MP_OPACITY)

    color = vector(material, "RainColor", (0.62, 0.68, 0.75, 1.0), -1000, 600)
    brightness = scalar(material, "Brightness", 0.3, -1000, 700)
    lit = binary(material, unreal.MaterialExpressionMultiply, color, "", brightness, "", -800, 650)
    # Streaks keep the same apparent brightness whatever the exposure; the director scales it by mood.
    lit = eye_adaptation_inverse(material, lit, "", -600, 650)
    to_property(lit, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish_material(material)
    log("built M_SG_Rain")
    return material


def build_sky():
    os.makedirs(SKY_TEX_SRC, exist_ok=True)
    ensure_world_parameters()
    star_png = os.path.join(SKY_TEX_SRC, "T_SG_Starfield.png")
    band_png = os.path.join(SKY_TEX_SRC, "T_SG_SkyBand.png")
    if not os.path.exists(star_png):
        generate_starfield(star_png)
        log("generated the star field")
    if not os.path.exists(band_png):
        generate_sky_band(band_png)
        log("generated the galaxy band")
    stars = import_sky_texture(star_png, "T_SG_Starfield")
    band = import_sky_texture(band_png, "T_SG_SkyBand")
    build_sky_dome_material(stars, band)
    build_rain_material()


def reads_world_parameters(material):
    for expression in MEL.get_material_expressions(material) or []:
        if isinstance(expression, unreal.MaterialExpressionCollectionParameter):
            mpc = expression.get_editor_property("collection")
            if mpc and mpc.get_name() == WORLD_MPC:
                return True
    return False


def property_source(material, material_property):
    source = MEL.get_material_property_input_node(material, material_property)
    return (source, MEL.get_material_property_input_node_output_name(material, material_property) or "") if source else (None, "")


def wire_world_response(material, with_emissive, wet_roughness=0.1):
    """Wet surfaces turn darker and glossier with MPC_SG_World.Wetness (less on walls than on level
    ground); with_emissive scales the emissive between EmissiveDay and EmissiveNight by NightFactor
    (both 1 by default, so characters' and effects' glows are untouched; glow instances set them)."""
    if reads_world_parameters(material):
        log(f"{material.get_name()} already reads {WORLD_MPC}")
        return False
    mpc = ensure_world_parameters()
    x = 400
    wet = collection(material, mpc, "Wetness", x, 900)
    normal_ws = node(material, unreal.MaterialExpressionVertexNormalWS, x, 1000)
    mask_up = node(material, unreal.MaterialExpressionComponentMask, x + 150, 1080, r=False, g=False, b=True, a=False)
    link(normal_ws, "", mask_up, "")
    up_sat = node(material, unreal.MaterialExpressionSaturate, x + 300, 1080)
    link(mask_up, "", up_sat, "")
    wall_share = lerp(material, constant(material, 0.55, x + 300, 1160), "", constant(material, 1.0, x + 300, 1220), "", up_sat, "", x + 450, 1100)
    wetness = binary(material, unreal.MaterialExpressionMultiply, wet, "", wall_share, "", x + 600, 950)
    porosity = scalar(material, "Porosity", 0.5, x + 600, 1050)

    base, base_out = property_source(material, unreal.MaterialProperty.MP_BASE_COLOR)
    if base:
        darkest = lerp(material, constant(material, 1.0, x + 750, 1100), "", constant(material, 0.55, x + 750, 1160), "", porosity, "", x + 900, 1100)
        darken = lerp(material, constant(material, 1.0, x + 900, 1200), "", darkest, "", wetness, "", x + 1050, 1100)
        wet_base = binary(material, unreal.MaterialExpressionMultiply, base, base_out, darken, "", x + 1200, 900)
        to_property(wet_base, "", unreal.MaterialProperty.MP_BASE_COLOR)

    rough, rough_out = property_source(material, unreal.MaterialProperty.MP_ROUGHNESS)
    if rough:
        keep = binary(material, unreal.MaterialExpressionMultiply, porosity, "", constant(material, 0.4, x + 750, 1300), "", x + 900, 1300)
        keep = binary(material, unreal.MaterialExpressionSubtract, constant(material, 1.0, x + 900, 1380), "", keep, "", x + 1050, 1300)
        amount = binary(material, unreal.MaterialExpressionMultiply, wetness, "", keep, "", x + 1200, 1300)
        wet_rough = lerp(material, rough, rough_out, scalar(material, "WetRoughness", wet_roughness, x + 1200, 1400), "", amount, "", x + 1350, 1300)
        to_property(wet_rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    if with_emissive:
        emissive, emissive_out = property_source(material, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        if emissive:
            night = collection(material, mpc, "NightFactor", x, 1500)
            day_scale = scalar(material, "EmissiveDay", 1.0, x, 1580)
            night_scale = scalar(material, "EmissiveNight", 1.0, x, 1660)
            scale = lerp(material, day_scale, "", night_scale, "", night, "", x + 200, 1580)
            scaled = binary(material, unreal.MaterialExpressionMultiply, emissive, emissive_out, scale, "", x + 400, 1500)
            to_property(scaled, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish_material(material)
    log(f"wired {WORLD_MPC} into {material.get_name()}")
    return True


def tune_glow_instances():
    """Glow instances fade by day; characters' and effects' emissives keep the master's defaults."""
    tuned = 0
    for asset_path in EAL.list_assets(MAT_DIR, False, False):
        name = asset_path.split("/")[-1].split(".")[0]
        if not name.startswith("MI_Glow_"):
            continue
        instance = EAL.load_asset(asset_path)
        if not instance:
            continue
        emissive = MEL.get_material_instance_vector_parameter_value(instance, "EmissiveColor")
        peak = max(emissive.r, emissive.g, emissive.b, 1e-3)
        night = min(1.0, max(0.02, GLOW_NIGHT_PEAK / peak))
        MEL.set_material_instance_scalar_parameter_value(instance, "EmissiveDay", night * GLOW_DAY_SHARE)
        MEL.set_material_instance_scalar_parameter_value(instance, "EmissiveNight", night)
        MEL.update_material_instance(instance)
        EAL.save_loaded_asset(instance, False)
        tuned += 1
    log(f"tuned {tuned} glow instances")


def wire_world():
    # Wet ground stays a little rougher than wet stone and slate: glossy terrain reads as snow from afar.
    for name, with_emissive, wet_roughness in (("M_SG_Surface", True, 0.1), ("M_SG_Terrain", False, 0.3)):
        material = EAL.load_asset(f"{MAT_DIR}/{name}") if EAL.does_asset_exist(f"{MAT_DIR}/{name}") else None
        if material:
            wire_world_response(material, with_emissive, wet_roughness)
        else:
            unreal.log_warning(f"[ShadowGodsArt] {name} missing; world response not wired")
    tune_glow_instances()


# --- main ------------------------------------------------------------------------------------

def main():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    registry.scan_paths_synchronous(["/Game/Characters", MOUNT], True)

    if not os.path.isdir(PLUGIN_CONTENT):
        fail(f"plugin content folder missing: {PLUGIN_CONTENT} (is UE_ADDITIONAL_PLUGIN_PATHS set to <root>/Plugins?)")

    if wants("mannequin"):
        move_mannequin()
    if wants("guard"):
        build_guard_pose()
    if wants("audio"):
        import_audio()
    if wants("sky"):
        build_sky()
    if not wants("textures"):
        import_sgde_meshes()

        if wants("world"):
            wire_world()
        log("done")
        return

    # Defaults the material parameters compile against.
    defaults_dir = os.path.join(ROOT, "Source", "Defaults")
    os.makedirs(defaults_dir, exist_ok=True)
    default_files = {"BC": (255, 255, 255), "N": (128, 128, 255), "ORM": (255, 204, 0), "H": (128, 128, 128)}
    defaults = {}
    for kind, rgb in default_files.items():
        path = os.path.join(defaults_dir, f"T_Default_{kind}.png")
        if not os.path.exists(path):
            write_png(path, 4, 4, rgb)
        defaults[kind] = import_texture(path, f"T_Default_{kind}", kind)

    # Shared tiling maps for the v2 masters (M_SG_Surface here, M_SG_Kit in the "meshes" step).
    shared_paths = tool_module("shared_maps.py").ensure_maps(os.path.join(ROOT, "Source", "Shared"), log)
    shared = {key: import_texture(shared_paths[name], name, kind) for key, (name, kind) in SHARED_MAPS.items()}

    manifest = {}
    manifest_path = os.path.join(TEX_SRC, "manifest.json")
    if os.path.exists(manifest_path):
        with open(manifest_path, "r", encoding="utf-8") as handle:
            manifest = {entry["name"]: entry for entry in json.load(handle).get("materials", [])}

    names = sorted({f[2:-7] for f in os.listdir(TEX_SRC) if f.startswith("T_") and f.endswith("_BC.png")}) if os.path.isdir(TEX_SRC) else []
    if not names:
        unreal.log_warning(f"[ShadowGodsArt] no textures in {TEX_SRC}; only the materials are built")

    surfaces = {}
    for name in names:
        maps = {}
        for kind in ("BC", "N", "ORM"):
            png = os.path.join(TEX_SRC, f"T_{name}_{kind}.png")
            if not os.path.exists(png):
                fail(f"missing {png}")
            maps[kind] = import_texture(png, f"T_{name}_{kind}", kind)
        height = os.path.join(TEX_SRC, f"T_{name}_H.png")    # optional: places the weather layers (UseHeight)
        if os.path.exists(height):
            maps["H"] = import_texture(height, f"T_{name}_H", "H")
        surfaces[name] = maps

    surface_material = build_surface_material(defaults, shared)
    terrain_material = build_terrain_material(defaults)

    for name, maps in surfaces.items():
        tile_cm = float(manifest.get(name, {}).get("tileCm", DEFAULT_TILE_CM))
        textures = {"BaseColorTex": maps["BC"], "NormalTex": maps["N"], "ORMTex": maps["ORM"], "HeightTex": maps.get("H", defaults["H"])}
        make_instance(f"MI_{name}", surface_material, textures, {"UVScale": 1.0 / tile_cm, **surface_settings(manifest.get(name, {}))},
                      switches={"UseMacro": True, "UseDetail": True, "UseHeight": "H" in maps})
        make_instance(f"MI_Char_{name}", surface_material, textures, {"UVScale": CHARACTER_UV_SCALE, **CHARACTER_SCALARS},
                      switches=NO_SWITCHES)
    log(f"built {len(surfaces) * 2} surface instances")
    if SWITCH_PROBLEMS:
        unreal.log_warning(f"[ShadowGodsArt] {len(SWITCH_PROBLEMS)} static switch overrides failed: macro, detail and height layers are off")

    for glow_name, base_name, emissive in GLOW_MATERIALS:
        maps = surfaces.get(base_name)
        textures = {"BaseColorTex": maps["BC"], "NormalTex": maps["N"], "ORMTex": maps["ORM"]} if maps else {}
        make_instance(f"MI_Glow_{glow_name}", surface_material, textures,
                      {"UVScale": 1.0 / float(manifest.get(base_name, {}).get("tileCm", DEFAULT_TILE_CM)), **CHARACTER_SCALARS},
                      {"EmissiveColor": (emissive[0], emissive[1], emissive[2], 1.0), "Color": (0.35, 0.35, 0.35, 1.0)},
                      NO_SWITCHES)

    if all(layer in surfaces for layer in TERRAIN_LAYERS):
        textures, scalars = {}, {}
        for index, layer in enumerate(TERRAIN_LAYERS):
            textures[f"L{index}_BC"] = surfaces[layer]["BC"]
            textures[f"L{index}_N"] = surfaces[layer]["N"]
            textures[f"L{index}_ORM"] = surfaces[layer]["ORM"]
            scalars[f"L{index}_UVScale"] = 1.0 / float(manifest.get(layer, {}).get("tileCm", DEFAULT_TILE_CM))
        scalars["MacroStrength"] = 0.45
        make_instance("MI_Terrain_Vale", terrain_material, textures, scalars, TERRAIN_TINTS)
        log("built MI_Terrain_Vale")
    else:
        unreal.log_warning("[ShadowGodsArt] terrain layers incomplete; MI_Terrain_Vale not built")

    import_sgde_meshes()

    # The masters were just rebuilt: wire the time and weather back in.
    if wants("world"):
        wire_world()
    log("done")


main()
