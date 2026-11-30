"""The character gear kit: pieces build valid meshes within budget, attach frames are sane for both
bodies, and every look references pieces the specs define."""
import json
import unittest

import numpy as np

from sgde import paths, specs
from sgde.generators import deep_merge, get, gear, gear_body


def _spec_pieces():
    out = {}
    for path in specs.find_specs(paths.SPECS_DIR / "gear") + specs.find_specs(paths.SPECS_DIR / "heads"):
        spec = specs.load_spec(path)
        for entry in spec.params["pieces"]:
            out[entry["name"]] = entry
            for variant in entry.get("variants", []):
                out[entry["name"] + variant["suffix"]] = entry
    return out


class GearTests(unittest.TestCase):
    def test_every_piece_builds_valid_and_light(self):
        gear._discover_pieces()
        skip = {"stylised_head", "hair", "beard", "skull_face", "beast_head", "face_scarf", "iron_mask", "respirator",
                "aviator_cap", "monocle", "hood", "mail_coif", "wimple", "kerchief"}  # test_head.py covers these
        for name, info in sorted(gear.PIECES.items()):
            if name in skip:
                continue
            with self.subTest(name):
                mesh = info["fn"](deep_merge(info["defaults"], {}), gear.Roles(info["roles"]), np.random.default_rng(3))
                mesh.remove_degenerate(1e-9)
                gear.finish(mesh, 3)
                hard = [p for p in mesh.validate(winding_tolerance=0.02) if "edges" not in p]
                self.assertEqual(hard, [])
                self.assertGreater(mesh.n_faces, 50)
                self.assertLess(mesh.n_faces, 45000)
                lo, hi = mesh.bounds()
                self.assertLess(float(np.max(hi - lo)), 260.0)          # nothing larger than a polearm
                self.assertNotIn("Default", mesh.slot_names)            # every role maps to a family

    def test_attach_frames(self):
        for frame in gear_body.frame_names():
            with self.subTest(frame):
                attach = gear_body.attach_for(frame)
                for body in gear_body.BODIES:
                    (entry,) = attach[body]
                    q = np.asarray(entry["q"])
                    self.assertAlmostEqual(float(np.linalg.norm(q)), 1.0, places=4)
                    self.assertLess(float(np.linalg.norm(entry["t"])), 60.0)
                    self.assertTrue(all(0.8 <= abs(s) <= 1.2 for s in entry["s"]))

    def test_left_side_mirrors(self):
        attach = gear_body.attach_for("shoulder", ["r", "l"])
        right, left = attach["Manny"]
        self.assertEqual(right["bone"], "upperarm_r")
        self.assertEqual(left["bone"], "upperarm_l")
        self.assertLess(left["s"][1], 0.0)
        self.assertGreater(right["s"][1], 0.0)
        grips = gear_body.attach_for("grip_r", ["", "l"], mirror_left=False)["Manny"]
        self.assertEqual([g["bone"] for g in grips], ["hand_r", "hand_l"])
        self.assertTrue(all(s > 0 for g in grips for s in g["s"]))

    def test_weapon_rests_blade_down_and_forward(self):
        # In the idle pose the grip frame's +Z (toward the tip) points down and somewhat forward.
        data = gear_body.load()
        m, _, _, _ = gear_body.frame_cs("Manny", "grip_r")
        tip = gear_body.BODY_TO_CS.T @ m[:3, 2]
        self.assertLess(tip[2], -0.8)
        self.assertGreater(tip[0], 0.2)

    def test_looks_reference_defined_pieces(self):
        pieces = _spec_pieces()
        doc = json.loads((paths.SPECS_DIR / "gear" / "_looks.json").read_text())
        for race in doc["race_heads"].values():
            for body in race.values():
                for name in body["gear"]:
                    self.assertIn(name, pieces)
        for arch, look in doc["looks"].items():
            with self.subTest(arch):
                self.assertIn(look["body"], gear_body.BODIES)
                for item in look["gear"]:
                    name = item if isinstance(item, str) else item["piece"]
                    self.assertIn(name, pieces)
                for g in look.get("garments", []):
                    self.assertIn(g["name"], ("Tunic", "Trousers", "Boots"))

    def test_kind_registered_and_builds_a_spec(self):
        gen = get("gear")
        spec = specs.Spec("gear", "T", "Gear", 1, {"pieces": [{"name": "Gear_T", "piece": "sword", "frame": "grip_r",
                                                               "variants": [{"suffix": "_Rust", "roles": {"blade": "Metal_Rust"}}]}]})
        assets = gen.fn(spec, deep_merge(gen.defaults, spec.params))
        self.assertEqual([a.name for a in assets], ["Gear_T", "Gear_T_Rust"])
        self.assertIn("Metal_Rust", assets[1].mesh.slot_names)
        attach = assets[0].extras["gear"]["attach"]
        self.assertEqual(attach["Manny"][0]["bone"], "hand_r")
        self.assertEqual(attach["Quinn"][0]["bone"], "hand_r")


if __name__ == "__main__":
    unittest.main()
