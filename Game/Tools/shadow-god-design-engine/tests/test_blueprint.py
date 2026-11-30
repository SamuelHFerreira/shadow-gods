"""The style blueprint: the interface, validation and the C++ emitter."""
import json
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from sgde import blueprint, paths
from sgde.blueprint import load_blueprint


def errors_of(bp):
    return [str(issue) for issue in blueprint.validate(bp) if issue.level == "error"]


class InterfaceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.bp = load_blueprint()

    def test_seed_blueprint_is_valid(self):
        self.assertEqual(errors_of(self.bp), [])
        for section in ("regions", "families", "characters", "lighting_moods", "airships"):
            self.assertTrue(self.bp.sections[section], section)
        # The main files' regions; the continents' fragments add theirs (regions.d/<continent>.json).
        main_regions = {name for name, source in self.bp.sources["regions"].items() if "/" not in source}
        self.assertEqual(main_regions, {"millhaven", "vale_wilds", "barrow", "galeport", "citadel", "cult", "undead"})
        for mood in ("dawn", "morning", "noon", "afternoon", "dusk", "night", "overcast", "rain", "storm", "fog"):
            self.assertIn(mood, self.bp.lighting_moods)

    def test_family_interface(self):
        self.assertIsInstance(self.bp.families, dict)
        fam = self.bp.family("Stone_Limestone")
        self.assertEqual(fam.name, "Stone_Limestone")
        self.assertEqual(len(fam.base_color), 3)
        self.assertTrue(all(0.0 <= c <= 1.0 for c in fam.base_color))
        self.assertRegex(fam.base_color_hex, r"^#[0-9a-f]{6}$")
        self.assertEqual(fam.ue_material, "MI_SGDE_Stone_Limestone")
        self.assertTrue(0.0 <= fam.roughness <= 1.0 and 0.0 <= fam.metallic <= 1.0)
        self.assertIsInstance(fam.texture_set, str)
        self.assertGreater(fam.uv_scale, 0.0)
        self.assertIsNone(fam.emissive)
        glow = self.bp.family("Glow_Aether")
        self.assertEqual(len(glow.emissive), 3)
        self.assertGreater(max(glow.emissive), 1.0)
        self.assertIsNone(self.bp.family("Snow").texture_set)
        with self.assertRaises(KeyError):
            self.bp.family("No_Such_Family")

    def test_linear_matches_hex(self):
        fam = self.bp.family("Cloth_Crimson")
        self.assertAlmostEqual(fam.base_color[0], ((0x7A / 255 + 0.055) / 1.055) ** 2.4, places=5)

    def test_regions_reference_known_families(self):
        for name, region in self.bp.regions.items():
            for family in region["families"]:
                self.assertIn(family, self.bp.families, name)

    def test_airship_classes_link_liveries(self):
        classes = [n for n, d in self.bp.airships.items() if d["kind"] == "class"]
        self.assertEqual(set(classes), {"petrel", "tern", "kittiwake", "cormorant", "skua", "albatross"})
        for name in classes:
            self.assertEqual(self.bp.airships[self.bp.airships[name]["livery"]]["kind"], "livery")

    def test_albedo_rule_for_metals_uses_the_brightest_channel(self):
        self.assertAlmostEqual(blueprint.albedo_check_value("#b8913f", True), 184.0)
        self.assertLess(blueprint.albedo_check_value("#b8913f", False), 180.0)


class ValidationTests(unittest.TestCase):
    def setUp(self):
        self.folder = Path(tempfile.mkdtemp())
        for path in paths.BLUEPRINT_DIR.glob("*.json"):
            shutil.copy(path, self.folder / path.name)

    def tearDown(self):
        shutil.rmtree(self.folder)

    def edit(self, file, change):
        path = self.folder / file
        data = json.loads(path.read_text(encoding="utf-8"))
        change(data)
        path.write_text(json.dumps(data), encoding="utf-8")

    def check(self, manifest=None):
        return errors_of(load_blueprint(self.folder, manifest_path=manifest or self.folder / "no-manifest.json"))

    def test_catches_bad_entries(self):
        def break_families(data):
            fams = data["families"]
            fams["Stone_Limestone"]["base_color"] = "#zzzzzz"
            fams["Metal_Brass"]["base_color"] = "#4b4c50"           # a metal far too dark
            fams["Fur_Coarse"]["base_color"] = "#0c0c0c"            # charcoal-black non-metal
            fams["Plaster_Whitewash"]["base_color"] = "#fdfdfd"     # whiter than snow
            fams["Cloth_Navy"]["roughness"] = 1.4
            fams["Cloth_Teal"]["metallic"] = -0.1
        self.edit("families.json", break_families)
        self.edit("regions.json", lambda d: d["regions"]["galeport"]["families"].append("Stone_Marble"))
        self.edit("regions.json", lambda d: d["regions"]["cult"]["palette"].update(glow="green"))
        errors = "\n".join(self.check())
        for expected in ("Stone_Limestone.base_color: not a hex", "Metal_Brass.base_color", "Fur_Coarse.base_color",
                         "Plaster_Whitewash.base_color", "Cloth_Navy.roughness", "Cloth_Teal.metallic",
                         "unknown family 'Stone_Marble'", "cult.palette.glow"):
            self.assertIn(expected, errors)

    def test_duplicate_names_across_files(self):
        extra = {"families": {"Bone_Aged": {"description": "again", "base_color": "#c4b89a", "roughness": 0.6, "metallic": 0.0}}}
        (self.folder / "zz_extra.json").write_text(json.dumps(extra), encoding="utf-8")
        self.assertTrue(any("Bone_Aged" in e and "defined in both" in e for e in self.check()))

    def test_texture_sets_against_the_manifest(self):
        manifest = self.folder / "manifest.json"
        manifest.write_text(json.dumps({"materials": [{"name": "Stone_Masonry", "tileCm": 300}]}), encoding="utf-8")
        errors = self.check(manifest)
        self.assertTrue(any("Wood_Planks" in e and "not in the texture manifest" in e for e in errors))
        self.assertFalse(any("'Stone_Masonry' is not" in e for e in errors))
        bp = load_blueprint(self.folder, manifest_path=manifest)
        self.assertEqual(bp.family("Brick_Red").tile_cm, 150.0)      # 300 cm tile at uv_scale 2

    def test_airship_class_outside_the_brief(self):
        self.edit("airships.json", lambda d: d["airships"]["tern"]["envelope"].update(gap_cm=200))
        self.assertTrue(any("tern" in e and "gap/envelope diameter" in e for e in self.check()))


FAMILY = {"description": "Settled ash.", "base_color": "#a9a49b", "roughness": 0.9, "metallic": 0.0}


class FragmentTests(unittest.TestCase):
    """blueprint/{regions,families,lighting}.d/<continent>.json: merged after the main files."""

    def setUp(self):
        self.folder = Path(tempfile.mkdtemp())
        for path in paths.BLUEPRINT_DIR.glob("*.json"):
            shutil.copy(path, self.folder / path.name)
        self.main = load_blueprint(self.folder, manifest_path=self.folder / "no-manifest.json")

    def tearDown(self):
        shutil.rmtree(self.folder)

    def fragment(self, folder, name, data):
        (self.folder / folder).mkdir(exist_ok=True)
        (self.folder / folder / name).write_text(json.dumps(data), encoding="utf-8")

    def load(self):
        return load_blueprint(self.folder, manifest_path=self.folder / "no-manifest.json")

    def test_fragments_merge_after_the_main_files(self):
        region = dict(self.main.regions["galeport"], display_name="Ballast")
        mood = dict(self.main.lighting_moods["night"], description="Ember light from below.")
        self.fragment("families.d", "ashveil.json", {"_comment": "x", "families": {"Ground_AshFall": FAMILY}})
        self.fragment("regions.d", "ashveil.json", {"regions": {"ballast": region}, "_proposed_regions": {"draft": {}}})
        self.fragment("lighting.d", "ashveil.json", {"lighting_moods": {"forge": mood}})
        bp = self.load()
        self.assertEqual(errors_of(bp), [])
        self.assertEqual([blueprint.file_label(f) for f in bp.files[-3:]],
                         ["regions.d/ashveil.json", "families.d/ashveil.json", "lighting.d/ashveil.json"])
        self.assertEqual(bp.files[:len(self.main.files)], self.main.files)
        self.assertEqual(list(bp.regions)[-1], "ballast")                 # after every main region
        self.assertNotIn("draft", bp.regions)                             # "_" keys stay ignored
        self.assertEqual(bp.family("Ground_AshFall").source, "families.d/ashveil.json")
        self.assertEqual(bp.sources["lighting_moods"]["forge"], "lighting.d/ashveil.json")
        self.assertEqual(bp.sources["families"]["Bone_Aged"], "families.json")
        self.assertIn("Ground_AshFall", blueprint.emit_cpp(bp))

    def test_fragment_entries_are_validated_like_the_main_files(self):
        self.fragment("families.d", "tidemarch.json", {"families": {"Ground_WetSand": dict(FAMILY, roughness=1.4)}})
        self.fragment("regions.d", "tidemarch.json", {"regions": {"moonhythe": {"display_name": "Moonhythe"}}})
        errors = "\n".join(errors_of(self.load()))
        self.assertIn("Ground_WetSand.roughness", errors)
        self.assertIn("regions.moonhythe: missing 'palette'", errors)

    def test_a_name_defined_twice_is_an_error(self):
        self.fragment("families.d", "ashveil.json", {"families": {"Bone_Aged": FAMILY, "Ground_AshFall": FAMILY}})
        self.fragment("families.d", "tidemarch.json", {"families": {"Ground_AshFall": FAMILY}})
        errors = errors_of(self.load())
        self.assertTrue(any("Bone_Aged" in e and "families.json and families.d/ashveil.json" in e for e in errors), errors)
        self.assertTrue(any("Ground_AshFall" in e and "families.d/ashveil.json and families.d/tidemarch.json" in e
                            for e in errors), errors)
        self.assertEqual(self.load().family("Bone_Aged").source, "families.json")    # the first one is kept

    def test_a_fragment_holds_its_own_section_only(self):
        self.fragment("regions.d", "sunwound.json", {"regions": {}, "families": {"Ground_AshFall": FAMILY}})
        bp = self.load()
        self.assertTrue(any("regions.d/sunwound.json" in e and "only hold the 'regions' section" in e for e in errors_of(bp)))
        self.assertNotIn("Ground_AshFall", bp.families)

    def test_an_unknown_fragment_folder_is_reported(self):
        self.fragment("characters.d", "ashveil.json", {"characters": {}})
        self.assertTrue(any("characters.d/" in e and "not a fragment folder" in e for e in errors_of(self.load())))

    def test_every_continent_has_its_fragment_files(self):
        for folder, section in blueprint.FRAGMENT_DIRS.items():
            for continent in ("ashveil", "thistlewind", "tidemarch", "sunwound"):
                path = paths.BLUEPRINT_DIR / folder / f"{continent}.json"
                data = json.loads(path.read_text(encoding="utf-8"))
                self.assertIsInstance(data.get(section), dict, path)
                self.assertEqual({k for k in data if not k.startswith("_")}, {section}, path)


class EmitterTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.bp = load_blueprint()
        cls.text = blueprint.emit_cpp(cls.bp)

    def test_balanced_and_terminated(self):
        code = re.sub(r'"(\\.|[^"\\])*"', '""', self.text)
        code = re.sub(r"//[^\n]*|/\*.*?\*/", "", code, flags=re.S)
        for opening, closing in ("{}", "()", "[]"):
            self.assertEqual(code.count(opening), code.count(closing), opening)
        for line in code.splitlines():
            if line.strip().startswith("inline const") and not line.rstrip().endswith("="):
                self.assertTrue(line.rstrip().endswith(";"), line)
        self.assertIn("namespace ShadowGodsStyle", self.text)
        self.assertIn("#pragma once", self.text)

    def test_identifiers(self):
        declared = re.findall(r"inline const (?:FLinearColor|FMaterialFamily) (\w+)", self.text)
        self.assertEqual(len(declared), len(set(declared)))
        for name in declared:
            self.assertRegex(name, r"^[A-Za-z_][A-Za-z0-9_]*$")
            self.assertNotIn("__", name)
        self.assertIn("Millhaven_Primary", declared)
        self.assertIn("ValeWilds_Glow", declared)
        self.assertIn("Stone_Limestone", declared)
        self.assertEqual(sorted(blueprint.cpp_identifiers(self.bp)), sorted(declared))

    @unittest.skipUnless(shutil.which("g++"), "g++ not installed")
    def test_compiles_against_stub_types(self):
        with tempfile.TemporaryDirectory() as folder:
            folder = Path(folder)
            (folder / "ShadowGodsStyle.h").write_text(self.text, encoding="utf-8")
            (folder / "CoreMinimal.h").write_text(
                "#pragma once\n#include <cstdint>\ntypedef wchar_t TCHAR;\ntypedef int32_t int32;\n#define TEXT(x) L##x\n"
                "struct FLinearColor { float R, G, B, A; FLinearColor(float r, float g, float b, float a = 1.f)"
                " : R(r), G(g), B(b), A(a) {} };\n", encoding="utf-8")
            (folder / "main.cpp").write_text(
                '#include "ShadowGodsStyle.h"\nint main() { return ShadowGodsStyle::NumFamilies == '
                "int32(sizeof(ShadowGodsStyle::AllFamilies) / sizeof(ShadowGodsStyle::AllFamilies[0])) ? 0 : 1; }\n",
                encoding="utf-8")
            build = subprocess.run(["g++", "-std=c++20", "-Wall", "-Werror", "-I", str(folder), str(folder / "main.cpp"),
                                    "-o", str(folder / "a.out")], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            self.assertEqual(subprocess.run([str(folder / "a.out")]).returncode, 0)


if __name__ == "__main__":
    unittest.main()
