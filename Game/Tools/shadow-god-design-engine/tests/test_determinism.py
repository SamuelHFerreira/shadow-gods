"""Same seed, same mesh; different seed, different mesh."""
import unittest

import numpy as np

from sgde import terrain as T
from sgde.generators import deep_merge, get
from sgde.specs import Spec


def build(kind, seed, params):
    gen = get(kind)
    return gen.fn(Spec(kind, "T", "Test", seed, params), deep_merge(gen.defaults, params))[0].mesh


class DeterminismTests(unittest.TestCase):
    def test_rock(self):
        params = {"target_triangles": 15000, "shape": "boulder"}
        a, b, c = build("rock", 5, params), build("rock", 5, params), build("rock", 6, params)
        np.testing.assert_array_equal(a.positions, b.positions)
        np.testing.assert_array_equal(a.colors, b.colors)
        self.assertFalse(a.n_vertices == c.n_vertices and np.allclose(a.positions, c.positions))

    def test_props(self):
        for kind in ("barrel", "crate", "lathe_prop"):
            with self.subTest(kind):
                a, b = build(kind, 3, {}), build(kind, 3, {})
                np.testing.assert_array_equal(a.positions, b.positions)
                np.testing.assert_array_equal(a.faces, b.faces)

    def test_terrain_noise_and_erosion(self):
        def run(seed):
            x, y = T.grid_coords((48, 48), 40.0)
            h = 400.0 * T.ridged(x, y, seed, 1200.0, 5)
            return T.stream_power(T.fill_depressions(h, jitter=0.5, seed=seed), 40.0, 0.01, 5, rng=np.random.default_rng(seed))
        np.testing.assert_array_equal(run(9), run(9))
        self.assertFalse(np.allclose(run(9), run(10)))


if __name__ == "__main__":
    unittest.main()
