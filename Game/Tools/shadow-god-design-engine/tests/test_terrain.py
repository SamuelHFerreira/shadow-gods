"""Terrain: erosion conserves material, flow routing, meshing with skirts."""
import unittest

import numpy as np

from sgde import terrain as T


def hills(n=96, cell=30.0, seed=3):
    x, y = T.grid_coords((n, n), cell)
    return 300.0 * T.ridged(x, y, seed, 1500.0, 5) + 80.0 * T.fbm(x, y, seed + 1, 600.0, 4), cell


class TerrainTests(unittest.TestCase):
    def test_thermal_conserves_material(self):
        h, cell = hills()
        out = T.thermal(h, cell, talus_deg=30.0, iterations=60)
        self.assertAlmostEqual(out.sum() / h.sum(), 1.0, delta=1e-12)
        self.assertLess(T.slope_deg(out, cell).max(), T.slope_deg(h, cell).max())

    def test_hydraulic_conserves_material(self):
        h, cell = hills(64)
        out = T.hydraulic(h, cell, iterations=120, closed=True)
        self.assertGreater(np.abs(out - h).max(), 0.01)  # something moved
        self.assertAlmostEqual((out.sum() - h.sum()) / np.abs(h).sum(), 0.0, delta=1e-9)

    def test_diffusion_conserves_material(self):
        h, _ = hills(64)
        out = T.diffuse(h, 0.2, 30)
        self.assertAlmostEqual(out.sum() / h.sum(), 1.0, delta=1e-12)

    def test_flow_accumulation_counts_every_cell(self):
        h, cell = hills(64)
        h = T.fill_depressions(h)
        rec, _ = T.receivers(h, cell)
        area = T.drainage_area(rec, cell * cell)
        roots = rec == np.arange(len(rec))
        # Every cell drains to exactly one root: the roots hold the whole grid's area.
        self.assertAlmostEqual(area[roots].sum(), h.size * cell * cell, delta=1e-6)
        # Pointer jumping agrees with a direct sequential accumulation.
        order = np.argsort(-h.reshape(-1), kind="stable")
        direct = np.full(h.size, cell * cell)
        for i in order:
            if rec[i] != i:
                direct[rec[i]] += direct[i]
        np.testing.assert_allclose(area, direct)

    def test_fill_leaves_no_pits(self):
        h, cell = hills(64)
        filled = T.fill_depressions(h, epsilon=1e-3)
        self.assertTrue((filled >= h - 1e-9).all())
        rec, _ = T.receivers(filled, cell)
        rows, cols = h.shape
        r, c = np.divmod(np.nonzero(rec == np.arange(h.size))[0], cols)
        on_border = (r == 0) | (r == rows - 1) | (c == 0) | (c == cols - 1)
        self.assertTrue(on_border.all())

    def test_stream_power_only_lowers_and_carves(self):
        h, cell = hills(64)
        h = T.fill_depressions(h)
        out = T.stream_power(h, cell, 0.01, 10, rng=np.random.default_rng(2))
        self.assertTrue((out <= h + 1e-9).all())
        area = T.flow_accumulation(h, cell)
        big = area > np.percentile(area, 98)
        self.assertGreater((h - out)[big].mean(), (h - out)[~big].mean())

    def test_heightfield_mesh_with_skirts(self):
        h, cell = hills(32)
        m = T.heightfield_mesh(h, cell, skirt=20.0)
        self.assertEqual(m.validate(), [])
        top = m.positions[:, 2] > h.min() * 100.0 - 1.0
        self.assertTrue((m.normals[top][:, 2] > 0).all())
        lo, _ = m.bounds()
        border = np.concatenate([h[0], h[-1], h[:, 0], h[:, -1]])
        self.assertAlmostEqual(lo[2], (min(border.min(), h.min() + 20.0) - 20.0) * 100.0, delta=1e-6)


if __name__ == "__main__":
    unittest.main()
