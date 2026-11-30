"""Generators produce valid meshes within budget; the build writes glb files and a manifest."""
import json
import tempfile
import unittest
from pathlib import Path

import numpy as np

from sgde import specs
from sgde.generators import deep_merge, get, kinds


class GeneratorTests(unittest.TestCase):
    def test_registry_has_the_kinds(self):
        for kind in ("rock", "mountain_panorama", "lathe_prop", "crate", "barrel"):
            self.assertIn(kind, kinds())

    def test_props_valid_and_light(self):
        for kind in ("barrel", "crate", "lathe_prop"):
            with self.subTest(kind):
                gen = get(kind)
                assets = gen.fn(specs.Spec(kind, "T", "Test", 1, {}), deep_merge(gen.defaults, {}))
                for asset in assets:
                    hard, _ = specs._check(asset)
                    self.assertEqual(hard, [])
                    self.assertLess(asset.mesh.n_faces, 50000)  # movable props stay light
                    self.assertGreaterEqual(asset.mesh.positions[:, 2].min(), -1e-6)  # pivot at the base

    def test_rock_channels(self):
        gen = get("rock")
        asset = gen.fn(specs.Spec("rock", "R", "Test", 2, {}), deep_merge(gen.defaults, {"target_triangles": 20000}))[0]
        c = asset.mesh.colors
        self.assertGreater(np.ptp(c[:, 0]), 0.3)  # AO varies
        self.assertGreater(c[:, 1].max(), 0.5)    # worn edges exist
        self.assertLess(np.median(c[:, 1]), 0.5)  # but not everywhere

    def test_build_writes_glb_and_manifest(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            spec = specs.Spec("crate", "Crate_Test", "Props", 4, {})
            entries = specs.build_spec(spec, out, preview=False, log=lambda *_: None)
            manifest = specs.update_manifest(out, entries)
            data = json.loads(manifest.read_text())
            entry = data["assets"][0]
            for key in ("name", "kit", "glb", "slots", "nanite", "collision", "triangles", "bounds_cm", "pivot", "hash"):
                self.assertIn(key, entry)
            self.assertTrue((out / entry["glb"]).exists())
            self.assertEqual(entry["ue_path"], "/ShadowGodsArt/Meshes/Props/SM_Crate_Test")
            # Rebuilding another spec keeps this entry.
            other = specs.build_spec(specs.Spec("barrel", "Barrel_Test", "Props", 1, {}), out, log=lambda *_: None)
            data = json.loads(specs.update_manifest(out, other).read_text())
            self.assertEqual({a["name"] for a in data["assets"]}, {"Crate_Test", "Barrel_Test"})

    def test_sockets_and_palette_roles_reach_the_manifest(self):
        from sgde.generators import Asset, REGISTRY, generator
        from sgde import parametric as pm

        @generator("_test_socketed", {"size": 10.0})
        def build(spec, params):
            mesh = pm.bevel_box((params["size"],) * 3, 1, 2, slot=spec.palette_roles.get("primary", "Default"))
            return [Asset(spec.name, mesh, nanite=False, sockets=[{"name": "Top", "position_cm": [0, 0, 5], "rotation_deg": [0, 90, 0]}])]
        try:
            data = {"kind": "_test_socketed", "name": "Socketed", "params": {"_measured": {"x": 1}},
                    "palette_roles": {"primary": "Metal_IronCast"}}
            spec = specs.Spec.from_dict(data)
            with tempfile.TemporaryDirectory() as tmp:
                entry = specs.build_spec(spec, Path(tmp), log=lambda *_: None)[0]
            self.assertEqual(entry["slots"], ["Metal_IronCast"])
            self.assertEqual(entry["sockets"], [{"name": "Top", "position_cm": [0.0, 0.0, 5.0], "rotation_deg": [0.0, 90.0, 0.0],
                                                 "scale": [1.0, 1.0, 1.0], "tag": ""}])
        finally:
            REGISTRY.pop("_test_socketed", None)

    def test_example_specs_parse(self):
        for path in specs.find_specs(Path(__file__).resolve().parent.parent / "specs"):
            with self.subTest(path.name):
                spec = specs.load_spec(path)
                self.assertIn(spec.kind, kinds())


if __name__ == "__main__":
    unittest.main()
