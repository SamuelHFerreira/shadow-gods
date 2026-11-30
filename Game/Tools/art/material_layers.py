"""
The layer stack shared by the v2 surface masters, as HLSL for one Custom node per master plus the
tables that say what feeds each of its inputs. Plain Python (no `unreal`), so it loads in the editor
and in offline tests alike:

    import_art.py                          M_SG_Surface (builder meshes, characters, glows)
    shadow-god-design-engine/ue/import_meshes.py
                                           M_SG_Kit (SGDE meshes; loads this file by path)
    the HLSL check (tests)                 compiles SURFACE_CODE and KIT_CODE with dxc

The Custom node returns float4(base colour, roughness) and writes two extra outputs, NormalOut
(tangent space) and MetalAO (metallic, ambient occlusion). Its stages, in order:

  1. anti-tiling   a rotated, rescaled second sample of BC and ORM blended in by the macro mask;
  2. dye           (surface only) the texture's value structure in a dye's hue (DyeAmount,
                   DyeColor, DyeValueMatch, ValueScale), then the old multiply tint (Color);
  3. macro         brightness, hue and roughness drift over metres (T_SG_Macro; 0.5 is neutral);
  4. normal        NormalStrength, then a detail normal (reoriented normal mapping) faded by 20 m;
  5. masks         surface: SGDE-style vertex masks (R occlusion, G edges; builder meshes write
                   (1, 0, 0, 0) = none; VertexMaskAmount, 0 by default) and ground-contact dirt
                   on walls; kit: R occlusion and cavity grime,
                   G edge wear, B per-part variation, A ground dirt (the kit's v1 parameters);
  6. weather       moss, dust and snow on up-facing parts, wetness and puddles (MPC_SG_World),
                   placed with the height map (T_<Name>_H) where an instance has one.

Inputs whose kind is "param" are material parameters (scalar or vector by default value type);
"mpc" reads MPC_SG_World; "sample", "geometry" and "node" are wired by the builder from its own nodes.
"""

# (input name, HLSL type, kind, source, default)
#   kind "sample":   source is the builder's sample key (see SAMPLE_KEYS)
#   kind "geometry": source is the builder's geometry key (see GEOMETRY_KEYS)
#   kind "node":     source is a key of the builder's own nodes (M_SG_Landform)
#   kind "mpc":      source is the MPC_SG_World parameter name
#   kind "param":    source is the material parameter name; default is a float or an RGB tuple
SAMPLE_KEYS = ("BC", "BCMean", "ORM", "N", "H", "Macro", "BC2", "ORM2", "Grunge", "Detail")
GEOMETRY_KEYS = ("VertexRGB", "VertexA", "WorldPos", "VertexNormal", "PixelDepth", "ObjectPos", "ObjectSize", "Time")

_SHARED_SAMPLES = [
    ("BaseRGB", "float3", "sample", "BC", None),
    ("OrmRGB", "float3", "sample", "ORM", None),
    ("NormalTS", "float3", "sample", "N", None),
    ("HeightV", "float", "sample", "H", None),
    ("MacroRGB", "float3", "sample", "Macro", None),
    ("Base2RGB", "float3", "sample", "BC2", None),
    ("Orm2RGB", "float3", "sample", "ORM2", None),
    ("GrungeRGB", "float3", "sample", "Grunge", None),
    ("DetailTS", "float3", "sample", "Detail", None),
]

_SHARED_WORLD = [
    ("VertexRGB", "float3", "geometry", "VertexRGB", None),
    ("WorldPos", "float3", "geometry", "WorldPos", None),
    ("VertexUp", "float3", "geometry", "VertexNormal", None),
    ("PixelDepthV", "float", "geometry", "PixelDepth", None),
    ("WetnessV", "float", "mpc", "Wetness", None),
    ("PuddlesV", "float", "mpc", "Puddles", None),
    ("SnowV", "float", "mpc", "Snow", None),
    ("SnowLine", "float", "mpc", "SnowLineZ", None),
    ("DustV", "float", "mpc", "Dust", None),
]

# Linear colours: dirt #3b3229, moss #55603a, dust #8f8170, snow #dde3ea (materials review 3.1, 4.2).
_SHARED_PARAMS = [
    ("NormalStrength", "float", "param", "NormalStrength", 1.0),
    ("RoughnessScale", "float", "param", "RoughnessScale", 1.0),
    ("MetallicScale", "float", "param", "MetallicScale", 1.0),
    ("MacroStrength", "float", "param", "MacroStrength", 0.12),
    ("MacroHue", "float3", "param", "MacroHue", (1.04, 1.0, 0.94)),
    ("AntiTileAmount", "float", "param", "AntiTileAmount", 0.35),
    ("DetailStrength", "float", "param", "DetailStrength", 0.5),
    ("MossAmount", "float", "param", "MossAmount", 0.0),
    ("MossColor", "float3", "param", "MossColor", (0.0908, 0.117, 0.0423)),
    ("MossThreshold", "float", "param", "MossThreshold", 0.55),
    ("DustAmount", "float", "param", "DustAmount", 1.0),
    ("DustColor", "float3", "param", "DustColor", (0.275, 0.219, 0.162)),
    ("SnowAmount", "float", "param", "SnowAmount", 1.0),
    ("SnowColor", "float3", "param", "SnowColor", (0.723, 0.768, 0.823)),
    ("Porosity", "float", "param", "Porosity", 0.5),
    ("WetRoughness", "float", "param", "WetRoughness", 0.1),
    ("PuddleAmount", "float", "param", "PuddleAmount", 0.6),
    ("HeightBlend", "float", "param", "HeightBlend", 0.6),
]

SURFACE_INPUTS = _SHARED_SAMPLES + [
    ("BaseMeanRGB", "float3", "sample", "BCMean", None),
] + _SHARED_WORLD + [
    ("ObjectPos", "float3", "geometry", "ObjectPos", None),
    ("ObjectSize", "float3", "geometry", "ObjectSize", None),
    ("TintRGB", "float3", "param", "Color", (1.0, 1.0, 1.0)),
    ("ValueScale", "float", "param", "ValueScale", 1.0),
    ("DyeColor", "float3", "param", "DyeColor", (0.5, 0.5, 0.5)),
    ("DyeAmount", "float", "param", "DyeAmount", 0.0),
    ("DyeValueMatch", "float", "param", "DyeValueMatch", 1.0),
    # Off by default: builder meshes carry no masks, and a game binary older than the builder's
    # (255, 0, 0, 0) default still writes white, which would read as full edge wear everywhere.
    # Set 1 on an instance whose meshes carry SGDE masks.
    ("VertexMaskAmount", "float", "param", "VertexMaskAmount", 0.0),
    ("EdgeThreshold", "float", "param", "EdgeThreshold", 0.55),
    ("EdgeSharpness", "float", "param", "EdgeSharpness", 6.0),
    ("EdgeBrightness", "float", "param", "EdgeBrightness", 1.3),
    ("EdgeRoughness", "float", "param", "EdgeRoughness", 0.6),
    ("DirtAmount", "float", "param", "DirtAmount", 0.5),
    ("DirtColor", "float3", "param", "DirtColor", (0.0437, 0.0331, 0.0222)),
    ("VertexAOWeight", "float", "param", "VertexAOWeight", 1.0),
    ("FootDirtAmount", "float", "param", "FootDirtAmount", 0.3),
    ("FootDirtHeight", "float", "param", "FootDirtHeight", 60.0),
] + _SHARED_PARAMS

KIT_INPUTS = _SHARED_SAMPLES + [
    ("VertexA", "float", "geometry", "VertexA", None),
] + _SHARED_WORLD + [
    ("TintRGB", "float3", "param", "Color", (1.0, 1.0, 1.0)),
    ("VariationStrength", "float", "param", "VariationStrength", 0.12),
    ("GrimeStrength", "float", "param", "GrimeStrength", 0.35),
    ("GrimeColor", "float3", "param", "GrimeColor", (0.35, 0.3, 0.25)),
    ("DirtStrength", "float", "param", "DirtStrength", 0.45),
    ("DirtColor", "float3", "param", "DirtColor", (0.09, 0.075, 0.055)),
    ("WearStrength", "float", "param", "WearStrength", 0.3),
    ("WearThreshold", "float", "param", "WearThreshold", 0.25),
    ("WearContrast", "float", "param", "WearContrast", 2.5),
    ("WearBrightness", "float", "param", "WearBrightness", 1.6),
    ("WearRoughness", "float", "param", "WearRoughness", 0.65),
    ("WearBreakup", "float", "param", "WearBreakup", 0.3),
    ("AOStrength", "float", "param", "AOStrength", 1.0),
    ("MetallicBias", "float", "param", "MetallicBias", 0.0),
] + _SHARED_PARAMS

EMISSIVE_INPUTS = [
    ("EmissiveRGB", "float3", "param", "EmissiveColor", (0.0, 0.0, 0.0)),
    ("NightV", "float", "mpc", "NightFactor", None),
    ("EmissiveDay", "float", "param", "EmissiveDay", 1.0),
    ("EmissiveNight", "float", "param", "EmissiveNight", 1.0),
    ("FlickerAmount", "float", "param", "FlickerAmount", 0.0),
    ("FlickerSpeed", "float", "param", "FlickerSpeed", 9.0),
    ("TimeV", "float", "geometry", "Time", None),
    ("ObjectPos", "float3", "geometry", "ObjectPos", None),
]

# Extra outputs of the layer node (the return value is float4(base colour, roughness)).
LAYER_OUTPUTS = (("NormalOut", "float3"), ("MetalAO", "float2"))

# Static switches, all off in the master (instances opt in; off, each feeds a neutral constant):
#   UseMacro   T_SG_Macro, the anti-tiling BC and ORM samples and T_SG_Grunge (4 samples);
#   UseDetail  T_SG_DetailNormal;
#   UseHeight  HeightTex (T_<Name>_H).
SWITCHES = ("UseMacro", "UseDetail", "UseHeight")

# UV tiling of the shared maps, in the mesh's UV units (centimetres on builder and SGDE meshes).
TILING_PARAMS = (("MacroTileCm", 1000.0), ("GrungeTileCm", 150.0), ("DetailTileCm", 25.0))

ANTI_TILE_UV = """
// The anti-tiling sample's UVs: scaled by 0.37 and turned 37 degrees, so it never lines up.
const float c = 0.79864;
const float s = 0.60182;
return float2(c * UV.x - s * UV.y, s * UV.x + c * UV.y) * 0.37 + float2(0.21, 0.67);
"""

_HEAD = """
const float3 LumaW = float3(0.2126, 0.7152, 0.0722);
const float3 Up = float3(0.0, 0.0, 1.0);

// 1. Anti-tiling: the second sample shows through where the macro blotches are high.
float anti = saturate((MacroRGB.g - 0.45) * 6.0) * AntiTileAmount;
float3 base = lerp(BaseRGB, Base2RGB, anti);
float3 orm = lerp(OrmRGB, Orm2RGB, anti);
"""

_DYE = """
// 2. Dye: the texture's value structure in the dye's hue. DyeValueMatch 1 puts the texture's mean
//    value on the dye colour's own value (a crimson dye gives crimson cloth on any base texture);
//    0 keeps the texture's value and only changes the hue. Then ValueScale and the old tint.
float luma = dot(base, LumaW);
float dyeLuma = max(dot(DyeColor, LumaW), 0.001);
float value = lerp(luma, luma / max(dot(BaseMeanRGB, LumaW), 0.01) * dyeLuma, saturate(DyeValueMatch));
base = lerp(base, DyeColor * (value / dyeLuma), saturate(DyeAmount)) * ValueScale * TintRGB;
"""

_KIT_TINT = """
// 2. Tint (the blueprint colour over the texture mean) and per-part variation (vertex B).
base *= TintRGB * lerp(1.0 - VariationStrength, 1.0 + VariationStrength, VertexRGB.b);
"""

_MACRO = """
// 3. Macro variation over metres (0.5 is neutral in every channel).
base *= lerp(1.0 - MacroStrength, 1.0 + MacroStrength, MacroRGB.r);
base *= lerp(float3(1.0, 1.0, 1.0), MacroHue, saturate(MacroRGB.g * 2.0 - 1.0) * 0.35);
float rough = orm.g * RoughnessScale + (MacroRGB.b - 0.5) * 0.08;
"""

_NORMAL = """
// 4. Normal: strength, then the detail normal (reoriented normal mapping), gone by 20 m.
float3 n = normalize(lerp(Up, NormalTS, NormalStrength));
float detail = saturate(1.0 - (PixelDepthV - 600.0) / 1400.0) * DetailStrength;
float3 dn = normalize(lerp(Up, DetailTS, detail));
float3 rt = n + Up;
float3 ru = dn * float3(-1.0, -1.0, 1.0);
n = normalize(rt * dot(rt, ru) / rt.z - ru);
"""

_SURFACE_MASKS = """
// 5. Vertex masks: R occlusion, G edges (SGDE); builder meshes write (1, 0, 0, 0), meaning none.
float metal = orm.b * MetallicScale;
float ao = orm.r;
float edge = saturate((VertexRGB.g - EdgeThreshold + (GrungeRGB.r - 0.5) * 0.5) * EdgeSharpness) * VertexMaskAmount;
float3 worn = lerp(base, dot(base, LumaW).xxx, 0.2) * EdgeBrightness;
base = lerp(base, worn, edge);
rough = lerp(rough, EdgeRoughness, edge);
float cavity = saturate((1.0 - VertexRGB.r) * VertexMaskAmount);
base = lerp(base, DirtColor, saturate(cavity * 2.0) * GrungeRGB.g * DirtAmount);
rough += cavity * 0.1;
ao *= lerp(1.0, VertexRGB.r, VertexAOWeight * VertexMaskAmount);
// Ground contact: dirt on the lowest FootDirtHeight cm of the walls of anything taller than about
// 2 m (not on its floors, and not on small props or gear).
float bottom = ObjectPos.z - ObjectSize.z * 0.5;
float foot = saturate(1.0 - (WorldPos.z - bottom) / max(FootDirtHeight, 1.0)) * saturate((ObjectSize.z - 150.0) / 150.0)
           * saturate((0.7 - abs(VertexUp.z)) * 3.0);
base = lerp(base, DirtColor, foot * (0.4 + 0.6 * GrungeRGB.g) * FootDirtAmount);
"""

_KIT_MASKS = """
// 5. Vertex masks: R occlusion and cavity grime, A ground dirt, G edge wear (broken up by grunge).
float metal = orm.b * MetallicScale + MetallicBias;
float ao = orm.r * lerp(1.0, VertexRGB.r, AOStrength);
float cavity = 1.0 - VertexRGB.r;
base = lerp(base, base * GrimeColor, saturate(cavity * GrimeStrength * (0.5 + GrungeRGB.g)));
base = lerp(base, DirtColor, saturate(VertexA * DirtStrength));
float edge = saturate((VertexRGB.g - WearThreshold + (GrungeRGB.r - 0.5) * WearBreakup) * WearContrast) * WearStrength;
float3 worn = lerp(base, dot(base, LumaW).xxx, 0.5) * WearBrightness;
base = lerp(base, worn, edge);
rough = lerp(rough, rough * WearRoughness, edge);
"""

_WEATHER = """
// 6. Weather. World-space normal of the shaded surface; the height map (0.5 without one) puts
//    snow on the high points first and moss, dust and water in the low ones.
float3 nw = normalize(mul(n, (float3x3)Parameters.TangentToWorld));
float vz = VertexUp.z;
float hTerm = (HeightV - 0.5) * HeightBlend;

float moss = saturate((0.6 * nw.z + 0.4 * vz - MossThreshold) * 5.0 - hTerm) * saturate(MacroRGB.g * 2.0 - 0.3)
           * (1.0 - edge) * lerp(1.0, saturate(cavity * 2.0), 0.5) * MossAmount;
base = lerp(base, MossColor * (0.8 + 0.4 * GrungeRGB.g), moss);
rough = lerp(rough, 0.85, moss);
metal *= 1.0 - moss;
n = normalize(lerp(n, Up, moss * 0.5));

float dust = saturate(saturate((nw.z - 0.7) * 4.0) * (0.5 + saturate(cavity * 2.0) - hTerm) * DustV * DustAmount);
base = lerp(base, DustColor, dust);
rough = lerp(rough, 0.92, dust);
metal *= 1.0 - dust;

float snowK = saturate(SnowV * SnowAmount);
float snow = saturate((0.5 * vz + 0.5 * nw.z - (1.0 - snowK)) * 6.0 + hTerm)
           * saturate((WorldPos.z - SnowLine) / 400.0) * saturate(snowK * 20.0);
base = lerp(base, SnowColor, snow);
rough = lerp(rough, 0.65, snow);
metal *= 1.0 - snow;
ao = lerp(ao, 1.0, snow);
n = normalize(lerp(n, Up, snow * 0.7));

// Wetness (what the "world" step used to add): darker and glossier, less on walls, none under snow.
float wet = WetnessV * lerp(0.55, 1.0, saturate(vz)) * (1.0 - snow);
base *= lerp(1.0, lerp(1.0, 0.55, Porosity), wet);
rough = lerp(rough, WetRoughness, wet * (1.0 - 0.4 * Porosity));
// Puddles: standing water on level ground, in the hollows of the height map and the dirt blotches.
float low = 0.5 * HeightV + 0.5 * GrungeRGB.g;
float puddle = saturate((PuddlesV * PuddleAmount - low) * 8.0) * saturate((vz - 0.97) * 30.0) * (1.0 - snow);
base *= lerp(1.0, 0.6, puddle);
rough = lerp(rough, 0.03, puddle);
n = normalize(lerp(n, Up, puddle));
"""

_TAIL = """
NormalOut = n;
MetalAO = float2(saturate(metal), saturate(ao));
return float4(max(base, 0.0), saturate(rough));
"""

SURFACE_CODE = _HEAD + _DYE + _MACRO + _NORMAL + _SURFACE_MASKS + _WEATHER + _TAIL
KIT_CODE = _HEAD + _KIT_TINT + _MACRO + _NORMAL + _KIT_MASKS + _WEATHER + _TAIL

EMISSIVE_CODE = """
// Emissive between EmissiveDay and EmissiveNight by MPC_SG_World.NightFactor (both 1 unless an
// instance sets them: the glows dim by day), with an optional per-object flicker.
float flicker = 1.0 + FlickerAmount * sin(TimeV * FlickerSpeed + dot(ObjectPos, float3(0.013, 0.013, 0.013)));
return EmissiveRGB * lerp(EmissiveDay, EmissiveNight, NightV) * flicker;
"""


# M_SG_Landform (SGDE far terrain) reads MPC_SG_World too: kind "node" inputs are its own nodes.
LANDFORM_INPUTS = [
    ("BaseRGB", "float3", "node", "Base", None),
    ("RoughV", "float", "node", "Rough", None),
    ("SnowW", "float", "node", "SnowWeight", None),
    ("SnowColor", "float3", "node", "SnowColor", None),
    ("SnowRoughness", "float", "node", "SnowRoughness", None),
    ("VertexUp", "float3", "geometry", "VertexNormal", None),
    ("WorldPos", "float3", "geometry", "WorldPos", None),
    ("WetnessV", "float", "mpc", "Wetness", None),
    ("SnowV", "float", "mpc", "Snow", None),
    ("SnowLine", "float", "mpc", "SnowLineZ", None),
    ("Porosity", "float", "param", "Porosity", 0.7),
    ("WetRoughness", "float", "param", "WetRoughness", 0.3),
]

LANDFORM_CODE = """
// MPC_SG_World on the far terrain: snow on level ground above the snow line (on top of the
// vertex-colour snow), then wetness - darker and glossier, less on steep ground, none under snow.
float vz = saturate(VertexUp.z);
float snowK = saturate(SnowV);
float snow = saturate((vz - (1.0 - snowK)) * 6.0) * saturate((WorldPos.z - SnowLine) / 400.0) * saturate(snowK * 20.0);
float3 base = lerp(BaseRGB, SnowColor, snow);
float rough = lerp(RoughV, SnowRoughness, snow);
float wet = WetnessV * lerp(0.55, 1.0, vz) * (1.0 - max(snow, SnowW));
base *= lerp(1.0, lerp(1.0, 0.55, Porosity), wet);
rough = lerp(rough, WetRoughness, wet * (1.0 - 0.4 * Porosity));
return float4(base, saturate(rough));
"""


def parameter_defaults(inputs):
    """{parameter name: default} for the inputs that are material parameters."""
    return {source: default for _, _, kind, source, default in inputs if kind == "param"}


def mpc_names(inputs):
    return sorted({source for _, _, kind, source, _ in inputs if kind == "mpc"})
