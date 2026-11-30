"""The v2 materials, offline: the kit tint (hue-preserving clamp), the metallic rule, the manifest
hint refresh, the shared maps, and the layer HLSL (compiled with dxc when the Windows SDK has it).

ue/import_meshes.py runs inside Unreal; here it is loaded with a stand-in `unreal` module, which is
enough for its pure helpers (nothing touches an asset)."""
import colorsys
import glob
import importlib.util
import json
import os
import runpy
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from sgde import color

ENGINE = Path(__file__).resolve().parents[1]
ART_TOOLS = ENGINE.parent / "art"


def load_import_meshes():
    """ue/import_meshes.py as module "sgde_import_meshes" (so its main() does not run)."""
    spec = importlib.util.spec_from_file_location("sgde_import_meshes", ENGINE / "ue" / "import_meshes.py")
    module = importlib.util.module_from_spec(spec)
    with mock.patch.dict(sys.modules, {"unreal": mock.MagicMock()}):
        spec.loader.exec_module(module)
    return module


def hue(linear_rgb):
    r, g, b = color.linear_to_srgb(linear_rgb)
    return colorsys.rgb_to_hsv(float(r), float(g), float(b))[0]


def per_channel_clamp(target, mean, limit=6.0):
    """The v1 tint: each channel clamped on its own."""
    return [max(0.0, min(limit, t / max(m, 1e-3))) for t, m in zip(target, mean)]


# Mean linear albedo of the texture sets (64 px means, as sgde.specs.texture_mean measures them):
# Metal_DarkSteel is what the metal families used before; Metal_Brass is the recalibrated set.
DARK_STEEL = (0.0618, 0.0636, 0.0716)
BRASS_SET = (0.6702, 0.4890, 0.1971)
CASES = {  # family: (target, what the per-channel clamp showed)
    "Metal_Brass": ("#cfae6a", "#a4a66a"),
    "Metal_Gilt": ("#e5c060", "#a4a660"),
    "Metal_Copper": ("#c98a62", "#a48a62"),
}


class KitTintTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.kit = load_import_meshes()

    def tinted(self, target_hex, mean, tint_fn):
        target = color.hex_to_linear(target_hex)
        tint = tint_fn(target, mean)
        return target, [t * m for t, m in zip(tint, mean)], tint

    def test_reproduces_the_per_channel_clamp(self):
        for family, (target_hex, measured) in CASES.items():
            _, result, _ = self.tinted(target_hex, DARK_STEEL, per_channel_clamp)
            self.assertEqual(color.linear_to_hex(result).lower(), measured, family)

    def test_clamp_keeps_the_hue(self):
        for family, (target_hex, measured) in CASES.items():
            target, result, tint = self.tinted(target_hex, DARK_STEEL, self.kit.kit_tint)
            self.assertLessEqual(max(tint), self.kit.TINT_LIMIT + 1e-9, family)
            self.assertAlmostEqual(hue(result), hue(target), delta=0.004, msg=family)
            # The per-channel clamp moved the hue by far more (towards yellow-green).
            self.assertGreater(abs(hue(color.hex_to_linear(measured)) - hue(target)), 0.03, family)
            # Only the value drops, by the same factor in every channel.
            ratios = [r / t for r, t in zip(result, target)]
            self.assertAlmostEqual(min(ratios), max(ratios), places=6, msg=family)

    def test_brass_set_reaches_the_targets(self):
        for family, (target_hex, _) in CASES.items():
            target, result, tint = self.tinted(target_hex, BRASS_SET, self.kit.kit_tint)
            self.assertLess(max(tint), self.kit.TINT_LIMIT, family)
            self.assertEqual(color.linear_to_hex(result).lower(), target_hex, family)

    def test_unclamped_tint_is_the_plain_ratio(self):
        self.assertEqual(self.kit.kit_tint([0.5, 0.25, 0.1], [0.5, 0.5, 0.5]), [1.0, 0.5, 0.2])

    def test_fallback_error(self):
        # The fallback is the ray-tracing proxy, except where it is also the complex collision.
        self.assertEqual(self.kit.fallback_error({"nanite": True, "collision": "none"}), self.kit.FALLBACK_RELATIVE_ERROR)
        self.assertEqual(self.kit.fallback_error({"nanite": True, "collision": "complex"}), self.kit.COLLISION_FALLBACK_ERROR)
        self.assertLessEqual(self.kit.COLLISION_FALLBACK_ERROR, 0.05)
        self.assertTrue(0.5 <= self.kit.FALLBACK_RELATIVE_ERROR <= 1.0)

    def test_metal_settings(self):
        metal = self.kit.metal_settings
        self.assertEqual(metal(0.0, 0.01), (1.0, 0.0))     # Copper_Verdigris: bare copper crests kept
        self.assertEqual(metal(0.0, 0.13), (1.0, 0.0))     # blackened steel: worn-through steel kept
        self.assertEqual(metal(1.0, 1.0), (1.0, 0.0))      # brass on the brass set
        self.assertEqual(metal(0.5, 1.0), (0.5, 0.0))      # a metal set scaled down
        self.assertEqual(metal(1.0, 0.0), (0.0, 1.0))      # a metal family on a dielectric set


class BlueprintMappingTests(unittest.TestCase):
    def test_families_use_the_new_sets(self):
        families = json.loads((ENGINE / "blueprint" / "families.json").read_text(encoding="utf-8"))["families"]
        expected = {
            "Cloth_Envelope": "Envelope_Fabric", "Cloth_EnvelopeAged": "Envelope_Fabric", "Cloth_SootCanvas": "Envelope_Fabric",
            "Cloth_Canvas": "Canvas_Sailcloth", "Wood_HullOak": "Wood_HullPlanks", "Wood_Tarred": "Wood_HullPlanks",
            "Plaster_Whitewash": "Plaster_Whitewash", "Copper_Verdigris": "Copper_Verdigris", "Rope_Hemp": "Rope_Hemp",
            "Metal_Brass": "Metal_Brass", "Metal_Gilt": "Metal_Brass", "Metal_Copper": "Metal_Brass",
            "Stone_Limestone": "Limestone_PaleAshlar", "Paint_NavyWale": "Wood_HullPlanks",
        }
        for family, texture_set in expected.items():
            self.assertEqual(families[family]["texture_set"], texture_set, family)
        self.assertLessEqual(families["Paint_NavyWale"]["edge_wear"], 0.1)
        liveries = json.loads((ENGINE / "blueprint" / "airships.json").read_text(encoding="utf-8"))["airships"]
        self.assertEqual(liveries["guild_ferry"]["slots"]["hull_wales"], "Paint_NavyWale")


class HintRefreshTests(unittest.TestCase):
    def test_refresh_rewrites_stale_hints_only(self):
        from sgde import specs
        with tempfile.TemporaryDirectory() as folder:
            stale = {"texture_set": "Metal_DarkSteel", "base_color": [0.6, 0.4, 0.1]}
            current = json.loads(json.dumps(specs.material_hints(["Stone_Rock"])))
            manifest = {"assets": [
                {"name": "A", "kit": "Props", "slots": ["Metal_Brass"], "materials": {"Metal_Brass": stale}},
                {"name": "B", "kit": "Props", "slots": ["Stone_Rock"], "materials": current},
            ]}
            (Path(folder) / "manifest.json").write_text(json.dumps(manifest), encoding="utf-8")
            _, changed = specs.refresh_hints(folder)
            self.assertEqual(changed, 1)
            assets = json.loads((Path(folder) / "manifest.json").read_text(encoding="utf-8"))["assets"]
            self.assertEqual(assets[0]["materials"]["Metal_Brass"]["texture_set"], "Metal_Brass")
            self.assertEqual(assets[1]["materials"], current)


class SharedMapTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.maps = runpy.run_path(str(ART_TOOLS / "shared_maps.py"), run_name="shared_maps")

    def test_noise_tiles_and_repeats(self):
        noise = self.maps["value_noise"]
        a = noise(32, 32, 4, 4, 5)
        self.assertEqual(a, noise(32, 32, 4, 4, 5))
        rows = [a[i * 32:(i + 1) * 32] for i in range(32)]
        # The last row leads smoothly back into the first (periodic lattice).
        wrap = sum(abs(x - y) for x, y in zip(rows[-1], rows[0])) / 32
        step = sum(abs(x - y) for x, y in zip(rows[1], rows[0])) / 32
        self.assertLess(wrap, step * 2.5 + 1e-3)

    def test_maps_are_written(self):
        with tempfile.TemporaryDirectory() as folder:
            with mock.patch.dict(self.maps["GENERATORS"], {
                    name: (lambda: (4, 4, bytearray(48))) for name in self.maps["MAPS"]}):
                paths = self.maps["ensure_maps"](folder, log=lambda message: None)
            self.assertEqual(sorted(paths), sorted(self.maps["MAPS"]))
            for path in paths.values():
                self.assertTrue(Path(path).read_bytes().startswith(b"\x89PNG"))


def find_dxc():
    if os.environ.get("SGDE_DXC"):
        return os.environ["SGDE_DXC"]
    found = sorted(glob.glob("/mnt/c/Program Files (x86)/Windows Kits/10/bin/*/x64/dxc.exe"))
    return found[-1] if found and shutil.which("wslpath") else None


HARNESS_HEAD = """
#define MaterialFloat float
#define MaterialFloat2 float2
#define MaterialFloat3 float3
#define MaterialFloat4 float4
struct FWSVector3 { float3 Tile; float3 Offset; };
struct FMaterialPixelParameters { half3x3 TangentToWorld; };
"""
LWC_INPUTS = {"WorldPos", "ObjectPos"}   # World Position and Object Position WS are LWC in UE 5.8


def custom_function(name, code, inputs, return_type, outputs=()):
    """The function UE's HLSL translator wraps a Custom node's code in (HLSLMaterialTranslator.cpp,
    CustomExpression), and a call to it."""
    params, args = ["FMaterialPixelParameters Parameters"], ["P"]
    for input_name, hlsl_type, *_ in inputs:
        if input_name in LWC_INPUTS:
            params += [f"float3 {input_name}", f"FWSVector3 LWC{input_name}"]
            args += ["a", "(FWSVector3)0"]
        else:
            params.append(f"Material{hlsl_type[0].upper()}{hlsl_type[1:]} {input_name}")
            args.append({"float": "b", "float2": "a.xy", "float3": "a"}[hlsl_type])
    for output_name, hlsl_type in outputs:
        params.append(f"inout Material{hlsl_type[0].upper()}{hlsl_type[1:]} {output_name}")
        args.append(output_name)
    body = f"Material{return_type[0].upper()}{return_type[1:]} {name}({', '.join(params)})\n{{\n{code}\n}}\n"
    return body, f"{name}({', '.join(args)})"


@unittest.skipUnless(find_dxc(), "dxc.exe (Windows SDK) not found")
class LayerHlslTests(unittest.TestCase):
    """The Custom nodes' code compiles as UE wraps it (pixel shader, SM 6.6, HLSL 2018 and 2021)."""

    @classmethod
    def setUpClass(cls):
        cls.layers = runpy.run_path(str(ART_TOOLS / "material_layers.py"), run_name="material_layers")

    def compile(self, functions, calls):
        body = HARNESS_HEAD + "".join(functions) + """
float4 main(float4 pos : SV_Position, float3 a : TEXCOORD0, float b : TEXCOORD1) : SV_Target
{
    FMaterialPixelParameters P;
    P.TangentToWorld = (half3x3)float3x3(normalize(a), normalize(a.yzx), normalize(a.zxy));
    float3 NormalOut = 0;
    float2 MetalAO = 0;
    float4 result = 0;
""" + "".join(f"    result{ {'float4': '', 'float3': '.xyz', 'float2': '.xy'}[kind] } += {call};\n"
              for call, kind in calls) + """
    return result + float4(NormalOut, 0) + MetalAO.xyxy;
}
"""
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / "layers.hlsl"
            source.write_text(body, encoding="utf-8")
            windows_path = subprocess.run(["wslpath", "-w", str(source)], capture_output=True, text=True, check=True).stdout.strip()
            for version in ("2018", "2021"):
                result = subprocess.run([find_dxc(), "-T", "ps_6_6", "-E", "main", "-HV", version, "-WX", windows_path],
                                        capture_output=True, text=True)
                self.assertEqual(result.returncode, 0, f"HLSL {version}:\n{result.stdout}{result.stderr}")

    def test_layer_code_compiles(self):
        layers = self.layers
        surface, surface_call = custom_function("SurfaceLayers", layers["SURFACE_CODE"], layers["SURFACE_INPUTS"], "float4", layers["LAYER_OUTPUTS"])
        kit, kit_call = custom_function("KitLayers", layers["KIT_CODE"], layers["KIT_INPUTS"], "float4", layers["LAYER_OUTPUTS"])
        emissive, emissive_call = custom_function("Emissive", layers["EMISSIVE_CODE"], layers["EMISSIVE_INPUTS"], "float3")
        landform, landform_call = custom_function("Landform", layers["LANDFORM_CODE"], layers["LANDFORM_INPUTS"], "float4")
        anti, anti_call = custom_function("AntiTileUV", layers["ANTI_TILE_UV"], [("UV", "float2")], "float2")
        self.compile([surface, kit, emissive, landform, anti],
                     [(surface_call, "float4"), (kit_call, "float4"), (emissive_call, "float3"),
                      (landform_call, "float4"), (anti_call, "float2")])

    def test_inputs_are_unique_and_typed(self):
        for table in ("SURFACE_INPUTS", "KIT_INPUTS", "EMISSIVE_INPUTS", "LANDFORM_INPUTS"):
            names = [entry[0] for entry in self.layers[table]]
            self.assertEqual(len(names), len(set(names)), table)
            for name, hlsl_type, kind, source, default in self.layers[table]:
                self.assertIn(hlsl_type, ("float", "float2", "float3"), name)
                self.assertIn(kind, ("sample", "geometry", "mpc", "param", "node"), name)
                if kind == "param":
                    self.assertEqual(isinstance(default, tuple), hlsl_type == "float3", name)


class LayerTableTests(unittest.TestCase):
    """Without dxc: the parameter names M_SG_Surface and M_SG_Kit must keep for existing instances."""

    def test_v1_parameter_names_survive(self):
        layers = runpy.run_path(str(ART_TOOLS / "material_layers.py"), run_name="material_layers")
        surface = set(layers["parameter_defaults"](layers["SURFACE_INPUTS"] + layers["EMISSIVE_INPUTS"]))
        kit = set(layers["parameter_defaults"](layers["KIT_INPUTS"] + layers["EMISSIVE_INPUTS"]))
        # v1 M_SG_Surface plus what the "world" step added; UVScale and the textures are graph nodes.
        self.assertLessEqual({"Color", "NormalStrength", "RoughnessScale", "MetallicScale", "EmissiveColor",
                              "Porosity", "WetRoughness", "EmissiveDay", "EmissiveNight", "DyeAmount"}, surface)
        self.assertLessEqual({"Color", "VariationStrength", "GrimeStrength", "GrimeColor", "DirtStrength", "DirtColor",
                              "WearStrength", "WearThreshold", "WearContrast", "WearBrightness", "WearRoughness",
                              "NormalStrength", "AOStrength", "RoughnessScale", "MetallicScale", "MetallicBias",
                              "EmissiveColor"}, kit)
        self.assertEqual(layers["mpc_names"](layers["SURFACE_INPUTS"] + layers["EMISSIVE_INPUTS"]),
                         ["Dust", "NightFactor", "Puddles", "Snow", "SnowLineZ", "Wetness"])


if __name__ == "__main__":
    unittest.main()
