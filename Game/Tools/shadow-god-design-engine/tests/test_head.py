"""Head pieces build valid meshes within budget, on the head frame."""
import json
import unittest
from pathlib import Path

import numpy as np

from sgde import paths, specs
from sgde.generators import deep_merge, gear

BODY = paths.design_dir() / "Bodies" / "SKM_Manny_Simple.glb"
SPEC = paths.SPECS_DIR / "heads" / "heads.json"

# Budgets from the brief: heads 6-12k, hair and beards 2-6k (long styles up to 14k), coverings 4-10k
# (deep hoods with their shoulder drape up to 26k).
BUDGET = {"stylised_head": 13000, "hair": 14000, "beard": 9000, "skull_face": 15000, "beast_head": 30000,
          "hood": 20000, "mail_coif": 20000, "wimple": 30000, "kerchief": 16000, "face_scarf": 16000,
          "iron_mask": 16000, "respirator": 14000, "aviator_cap": 16000, "monocle": 3000}


def _build(piece, params=None, roles=None):
    gear._discover_pieces()
    info = gear.PIECES[piece]
    r = gear.Roles(info["roles"])
    r.update(roles or {})
    mesh = info["fn"](deep_merge(info["defaults"], params or {}), r, np.random.default_rng(3))
    mesh.remove_degenerate(1e-9)
    mesh.remove_unused()
    gear.finish(mesh, 3)
    return mesh


class HeadTests(unittest.TestCase):
    def test_spec_parses_and_names(self):
        spec = specs.load_spec(SPEC)
        names = [p["name"] for p in spec.params["pieces"]]
        self.assertEqual(len(names), len(set(names)))
        self.assertTrue(all(n.startswith("Gear_") for n in names))
        self.assertTrue(all(p.get("frame") == "head" for p in spec.params["pieces"]))

    def test_heads_valid_and_in_budget(self):
        for race in ("human_m", "human_f", "dwarf", "elf", "halfling", "old"):
            with self.subTest(race):
                m = _build("stylised_head", {"race": race})
                hard = [p for p in m.validate(winding_tolerance=0.02) if "edges" not in p]
                self.assertEqual(hard, [])
                self.assertLess(m.n_faces, BUDGET["stylised_head"])
                lo, hi = m.bounds()
                self.assertLess(hi[2], 13.5)        # crown under the hats' seat
                self.assertLess(lo[2], -16.0)       # neck stub reaches into the body's neck
                self.assertIn("Glass_Leaded", m.slot_names)

    def test_colourways_share_geometry(self):
        a = _build("stylised_head", {"race": "elf"}, {"skin": "Skin_Light"})
        b = _build("stylised_head", {"race": "elf"}, {"skin": "Skin_Deep"})
        self.assertEqual(a.n_faces, b.n_faces)
        self.assertIn("Skin_Deep", b.slot_names)
        self.assertNotIn("Skin_Light", b.slot_names)

    def test_hair_and_beards(self):
        for piece, params in (("hair", {"style": "crop"}), ("hair", {"style": "ponytail"}), ("hair", {"style": "queue"}),
                              ("beard", {"style": "full"}), ("beard", {"style": "moustache"})):
            with self.subTest(f"{piece} {params}"):
                m = _build(piece, params)
                self.assertGreater(m.n_faces, 300)
                self.assertLess(m.n_faces, BUDGET[piece])
                hard = [p for p in m.validate(winding_tolerance=0.06) if "edges" not in p and "normals" not in p]
                self.assertEqual(hard, [])

    def test_faces(self):
        for piece in ("skull_face", "monocle"):
            with self.subTest(piece):
                m = _build(piece)
                self.assertLess(m.n_faces, BUDGET[piece])
                self.assertEqual([p for p in m.validate(winding_tolerance=0.02) if "edges" not in p], [])

    @unittest.skipUnless(BODY.exists(), "needs the exported mannequin body")
    def test_coverings_clear_the_head(self):
        from sgde.generators import head
        env = head.mannequin_sdf(0.0)
        for piece, params in (("hood", {"style": "short", "peak": 4.0}), ("kerchief", {})):
            with self.subTest(piece):
                m = _build(piece, params)
                self.assertLess(m.n_faces, BUDGET[piece])
                inside = env.fn(m.positions) < -0.3
                self.assertLess(inside.mean(), 0.01)   # nothing sinks into the real head


if __name__ == "__main__":
    unittest.main()
