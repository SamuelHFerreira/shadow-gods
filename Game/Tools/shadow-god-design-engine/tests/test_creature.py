"""The sdf_creature generator at a coarse voxel: Arkhmuth's head, neck and forelimbs are valid,
deterministic, the right size, cut below the given depth and split into their slots."""
import unittest

import numpy as np

from sgde import specs
from sgde.generators import deep_merge, get, kinds


def build(seed=7, **params):
    gen = get("sdf_creature")
    params = dict({"voxel_cm": 55.0}, **params)
    spec = specs.Spec("sdf_creature", "Arkhmuth_T", "Test", seed, params)
    return gen.fn(spec, deep_merge(gen.defaults, params))[0]


class CreatureTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.a = build()

    def test_registered(self):
        self.assertIn("sdf_creature", kinds())

    def test_valid_and_sized(self):
        hard, _ = specs._check(self.a)
        self.assertEqual(hard, [])
        lo, hi = self.a.mesh.bounds()
        self.assertGreaterEqual(lo[2], -1500.0 - 50.0)                       # cut below the lip
        head = next(s for s in self.a.sockets if s["name"] == "Head")["position_cm"]
        # The head (14 m long) lies forward of the lip on +X; the snout reaches about 7 m past its centre.
        self.assertGreater(hi[0] - head[0], 600.0)
        self.assertLess(hi[0] - head[0], 900.0)
        self.assertGreater(hi[1] - lo[1], 2000.0)                            # the forelimbs spread wide

    def test_slots(self):
        m = self.a.mesh
        for name in ("Scale_BurnedIvory", "Horn_Pale", "Bone_Aged", "Glow_Wound", "Metal_Gilt"):
            self.assertIn(name, m.slot_names)
        counts = np.bincount(m.face_slots, minlength=len(m.slot_names))
        self.assertTrue(np.all(counts > 0))
        self.assertGreater(counts[m.slot_names.index("Scale_BurnedIvory")], counts.sum() * 0.6)

    def test_deterministic(self):
        b = build()
        np.testing.assert_array_equal(self.a.mesh.positions, b.mesh.positions)
        np.testing.assert_array_equal(self.a.mesh.colors, b.mesh.colors)


if __name__ == "__main__":
    unittest.main()
