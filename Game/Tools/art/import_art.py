"""
Imports the generated art into the ShadowGodsArt content plugin (Unreal editor Python).

Run by build_art.bat, which mounts the plugin and starts:
    UnrealEditor-Cmd.exe ShadowGods.uproject -run=pythonscript -script="<this file>"

Environment:
    SHADOWGODS_ART_ROOT   art root (default J:/ShadowGodsArt). Source textures are read from
                          <root>/Source/Textures (generate_textures.py output, with manifest.json).
    SHADOWGODS_ART_STEPS  optional comma list of the steps to run (default: all):
                          mannequin, guard, audio, textures ("textures" also builds the materials),
                          meshes (SGDE meshes: Game/Tools/shadow-god-design-engine/ue/import_meshes.py,
                          found via SHADOWGODS_SGDE_IMPORT or next to this folder).
                          "guard" and "audio" only add or update their own assets, so they are safe
                          while an editor with the plugin mounted is open.
    The plugin must be mounted (UE_ADDITIONAL_PLUGIN_PATHS=<root>/Plugins) so /ShadowGodsArt/ exists.

What it builds under /ShadowGodsArt/:
    Textures/T_<Name>_BC|_N|_ORM|_H     imported with the right compression (sRGB colour, BC5 normal,
                                        BC7 linear ORM so AO, roughness and metallic do not bleed into
                                        each other, uncompressed linear greyscale height); re-imported
                                        only when the PNG is newer, re-saved when only the settings changed.
    Materials/M_SG_Surface              master surface: BaseColorTex/NormalTex/ORMTex, UVScale, Color
                                        tint, RoughnessScale, MetallicScale, NormalStrength, EmissiveColor.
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
# Per-layer base-colour multipliers in MI_Terrain_Vale (the grass reads as an orange carpet at a distance otherwise).
TERRAIN_TINTS = {
    "L0_Tint": (0.62, 0.6, 0.62, 1.0),
    "L1_Tint": (0.85, 0.85, 0.88, 1.0),
    "L2_Tint": (0.9, 0.9, 0.92, 1.0),
    "L3_Tint": (0.85, 0.85, 0.85, 1.0),
    "L4_Tint": (0.8, 0.85, 0.8, 1.0),
}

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
ORM_SAMPLER = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR


def apply_texture_settings(texture, kind):
    """Set the kind's compression, sRGB and LOD group; True when something changed."""
    compression, srgb, lod_group = TEXTURE_SETTINGS.get(kind, (unreal.TextureCompressionSettings.TC_DEFAULT, True, None))
    wanted = {"compression_settings": compression, "srgb": srgb}
    if lod_group is not None:
        wanted["lod_group"] = lod_group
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


def finish_material(material):
    MEL.recompile_material(material)
    EAL.save_loaded_asset(material, False)


# --- materials -------------------------------------------------------------------------------

def build_surface_material(defaults):
    material = get_or_create(MAT_DIR, "M_SG_Surface", unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(material)
    material.set_editor_property("used_with_skeletal_mesh", True)

    coords = node(material, unreal.MaterialExpressionTextureCoordinate, -1800, 0)
    uv_scale = scalar(material, "UVScale", 1.0, -1800, 120)
    uv = binary(material, unreal.MaterialExpressionMultiply, coords, "", uv_scale, "", -1600, 40)

    base = texture_param(material, "BaseColorTex", defaults["BC"], unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -1300, -400)
    normal = texture_param(material, "NormalTex", defaults["N"], unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, -1300, 0)
    masks = texture_param(material, "ORMTex", defaults["ORM"], ORM_SAMPLER, -1300, 400)
    for sampler in (base, normal, masks):
        link(uv, "", sampler, "UVs")

    tint = vector(material, "Color", (1.0, 1.0, 1.0, 1.0), -1000, -560)
    base_color = binary(material, unreal.MaterialExpressionMultiply, base, "RGB", tint, "", -800, -400)
    to_property(base_color, "", unreal.MaterialProperty.MP_BASE_COLOR)

    flat = node(material, unreal.MaterialExpressionConstant3Vector, -1000, -80, constant=unreal.LinearColor(0.0, 0.0, 1.0, 1.0))
    strength = scalar(material, "NormalStrength", 1.0, -1000, 80)
    final_normal = lerp(material, flat, "", normal, "RGB", strength, "", -800, 0)
    to_property(final_normal, "", unreal.MaterialProperty.MP_NORMAL)

    roughness_scale = scalar(material, "RoughnessScale", 1.0, -1000, 520)
    metallic_scale = scalar(material, "MetallicScale", 1.0, -1000, 640)
    roughness = binary(material, unreal.MaterialExpressionMultiply, masks, "G", roughness_scale, "", -800, 400)
    metallic = binary(material, unreal.MaterialExpressionMultiply, masks, "B", metallic_scale, "", -800, 540)
    to_property(masks, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    to_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
    to_property(metallic, "", unreal.MaterialProperty.MP_METALLIC)

    emissive = vector(material, "EmissiveColor", (0.0, 0.0, 0.0, 1.0), -800, 700)
    to_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    finish_material(material)
    log("built M_SG_Surface")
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


def make_instance(name, parent, textures, scalars=None, vectors=None):
    instance = get_or_create(MAT_DIR, name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, parent)
    for parameter, texture in textures.items():
        MEL.set_material_instance_texture_parameter_value(instance, parameter, texture)
    for parameter, value in (scalars or {}).items():
        MEL.set_material_instance_scalar_parameter_value(instance, parameter, value)
    for parameter, value in (vectors or {}).items():
        MEL.set_material_instance_vector_parameter_value(instance, parameter, unreal.LinearColor(*value))
    MEL.update_material_instance(instance)
    EAL.save_loaded_asset(instance, False)
    return instance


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
    if not wants("textures"):
        import_sgde_meshes()
        log("done")
        return

    # Defaults the material parameters compile against.
    defaults_dir = os.path.join(ROOT, "Source", "Defaults")
    os.makedirs(defaults_dir, exist_ok=True)
    default_files = {"BC": (255, 255, 255), "N": (128, 128, 255), "ORM": (255, 204, 0)}
    defaults = {}
    for kind, rgb in default_files.items():
        path = os.path.join(defaults_dir, f"T_Default_{kind}.png")
        if not os.path.exists(path):
            write_png(path, 4, 4, rgb)
        defaults[kind] = import_texture(path, f"T_Default_{kind}", kind)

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
        height = os.path.join(TEX_SRC, f"T_{name}_H.png")    # optional: for height blending (not sampled yet)
        if os.path.exists(height):
            maps["H"] = import_texture(height, f"T_{name}_H", "H")
        surfaces[name] = maps

    surface_material = build_surface_material(defaults)
    terrain_material = build_terrain_material(defaults)

    for name, maps in surfaces.items():
        tile_cm = float(manifest.get(name, {}).get("tileCm", DEFAULT_TILE_CM))
        textures = {"BaseColorTex": maps["BC"], "NormalTex": maps["N"], "ORMTex": maps["ORM"]}
        make_instance(f"MI_{name}", surface_material, textures, {"UVScale": 1.0 / tile_cm})
        make_instance(f"MI_Char_{name}", surface_material, textures, {"UVScale": CHARACTER_UV_SCALE})
    log(f"built {len(surfaces) * 2} surface instances")

    for glow_name, base_name, emissive in GLOW_MATERIALS:
        maps = surfaces.get(base_name)
        textures = {"BaseColorTex": maps["BC"], "NormalTex": maps["N"], "ORMTex": maps["ORM"]} if maps else {}
        make_instance(f"MI_Glow_{glow_name}", surface_material, textures,
                      {"UVScale": 1.0 / float(manifest.get(base_name, {}).get("tileCm", DEFAULT_TILE_CM))},
                      {"EmissiveColor": (emissive[0], emissive[1], emissive[2], 1.0), "Color": (0.35, 0.35, 0.35, 1.0)})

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
    log("done")


main()
