"""The panorama's sea block: land-only panoramas build exactly as before; the sea, islands and the
shore slot behave."""
import hashlib
import unittest

import numpy as np

from sgde import specs
from sgde.generators import deep_merge, get
from sgde.generators import panorama as P

TINY = {
    "inner": {"radius_km": 1.5, "height_asl_m": 430.0, "rise_km": 1.0, "pin_km": 0.25},
    "bands": [
        {"name": "Near", "r0_km": 1.5, "r1_km": 4.0, "relief_asl_m": [480, 900], "character": "rounded",
         "wavelength_km": 2.0, "sectors": 2, "quad_deg": 3.0, "detail_m": 6.0},
        {"name": "Far", "r0_km": 4.0, "r1_km": 10.0, "relief_asl_m": [800, 2000], "character": "alpine",
         "wavelength_km": 4.0, "sectors": 2, "quad_deg": 4.0, "detail_m": 20.0},
    ],
    "valley_gaps": [{"name": "G", "bearing_deg": 10, "width_km": 1.0, "r0_km": 1.5, "r1_km": 6.0,
                     "floor_asl_m": [430, 600], "shape": "terraced"}],
    "features": [{"type": "peak", "name": "P", "bearing_deg": 90, "distance_km": 6.0, "height_asl_m": 2200, "radius_km": 1.5},
                 {"type": "escarpment", "name": "E", "points": [[200, 2.0], [230, 3.0]], "top_asl_m": [700, 650],
                  "height_m": [150, 100]}],
    "levels": [{"radius_km": 12.0, "cell_m": 400.0, "iterations": 8}, {"radius_km": 5.0, "cell_m": 160.0, "iterations": 6}],
}
# The same tiny panorama built by the code before the sea extension (positions rounded to 0.01 cm,
# colours to 1e-4): a land-only panorama must not change by a single vertex.
PRE_SEA_DIGEST = "a8ae0bd71ad78e1ce8e5d0f9ff4392e1dc79d5c8"

SEA = {
    "base_asl_m": 0.0,
    "inner": {"radius_km": 1.5, "height_asl_m": 20.0, "rise_km": 0.5, "pin_km": 0.25},
    "bands": [dict(TINY["bands"][0], relief_asl_m=[10, 120]), dict(TINY["bands"][1], relief_asl_m=[20, 300])],
    "valley_gaps": [],
    "features": [{"type": "island", "name": "I", "bearing_deg": 90, "distance_km": 7.0, "radius_km": 1.2,
                  "height_asl_m": 250, "shape": "peak"}],
    "sea": {"sea_level_asl_m": 0.0, "seabed_asl_m": -40.0,
            "open": [{"from_deg": 30, "to_deg": 300, "shore_km": 3.5, "shelf_km": 1.0}]},
    "levels": TINY["levels"],
    "snow_line_asl_m": 9000.0, "permanent_snow_asl_m": 9500.0,
}


def _build(params, seed=11):
    gen = get("mountain_panorama")
    return gen.fn(specs.Spec("mountain_panorama", "Tiny", "Test", seed, params), deep_merge(gen.defaults, params),
                  log=lambda *_: None)


def _digest(assets, rounded=True):
    h = hashlib.sha1()
    for a in assets:
        m = a.mesh
        if rounded:
            h.update(np.round(m.positions, 2).tobytes())
            h.update(m.faces.astype(np.int64).tobytes())
            h.update(np.round(m.colors, 4).tobytes())
        else:
            for arr in (m.positions, m.faces, m.normals, m.uvs, m.colors, m.face_slots):
                h.update(np.ascontiguousarray(arr).tobytes())
    return h.hexdigest()


class LandOnlyUnchanged(unittest.TestCase):
    def test_matches_the_pre_sea_build(self):
        self.assertEqual(_digest(_build(TINY)), PRE_SEA_DIGEST)

    def test_absent_empty_and_null_sea_are_bit_identical(self):
        base = _build(TINY)
        for sea in ({}, None):
            with self.subTest(sea=sea):
                other = _build(dict(TINY, sea=sea))
                self.assertEqual(_digest(base, rounded=False), _digest(other, rounded=False))
                self.assertEqual([a.extras for a in base], [a.extras for a in other])


class SeaTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.assets = _build(SEA)

    def test_valid_and_split_into_land_and_shore(self):
        slots = set()
        for asset in self.assets:
            hard, _ = specs._check(asset)
            self.assertEqual(hard, [], asset.name)
            slots.update(asset.mesh.slot_names)
            self.assertEqual(asset.extras["sea_level_asl_m"], 0.0)
        self.assertEqual(slots, {"Landform", "Landform_Shore"})

    def test_open_sea_and_island(self):
        from sgde.mesh import merge
        mesh = merge([a.mesh for a in self.assets])
        p = mesh.positions / 100.0
        r = np.hypot(p[:, 0], p[:, 1])
        bearing = np.degrees(np.arctan2(p[:, 1], p[:, 0])) % 360.0
        drop = r * r / (2.0 * 6371000.0)
        asl = p[:, 2] + drop
        # Out at sea in the open wedge (away from the island) the ground is under the water.
        open_sea = (r > 5500.0) & (bearing > 150.0) & (bearing < 280.0)
        self.assertTrue(np.all(asl[open_sea] < 0.0))
        # Outside the wedge the range still stands.
        land = (r > 2500.0) & (r < 3500.0) & ((bearing < 15.0) | (bearing > 320.0))
        self.assertGreater(np.median(asl[land]), 20.0)
        # The island rises from the sea near its centre.
        c = P._polar_to_xy(90.0, 7.0)
        near = np.hypot(p[:, 0] - c[0], p[:, 1] - c[1]) < 800.0   # the test mesh's quads are ~0.5 km out there
        self.assertGreater(asl[near].max(), 40.0)   # a 250 m peak on 400 m erosion cells, sampled coarsely

    def test_shore_masks(self):
        for asset in self.assets:
            m = asset.mesh
            if "Landform_Shore" not in m.slot_names:
                continue
            idx = m.slot_names.index("Landform_Shore")
            verts = np.unique(m.faces[m.face_slots == idx])
            c = m.colors[verts]
            self.assertTrue(np.all((c >= 0.0) & (c <= 1.0)))
            self.assertGreater(c[:, 2].max(), 0.99)          # wet below the sea


class FeatureTests(unittest.TestCase):
    def test_island_coast_sits_at_sea_level(self):
        f = {"type": "island", "bearing_deg": 0.0, "distance_km": 10.0, "radius_km": 1.0, "height_asl_m": 200.0,
             "wobble": 0.0, "sea_level_asl_m": 0.0, "seabed_asl_m": -40.0}
        x = np.array([10000.0, 10000.0 + 999.0, 10000.0 + 1001.0, 10000.0 + 1600.0])
        y = np.zeros(4)
        h = P.apply_feature(f, x, y, np.full(4, -40.0), 1, 0.0)
        self.assertGreater(h[0], 150.0)
        self.assertAlmostEqual(h[1], 0.0, delta=0.5)
        self.assertLess(h[2], 0.0)
        self.assertLess(h[3], -20.0)

    def test_apply_sea_wedge(self):
        sea = {"sea_level_asl_m": 0.0, "seabed_asl_m": -40.0,
               "open": [{"from_deg": 300, "to_deg": 60, "shore_km": 2.0, "shelf_km": 1.0, "wobble_km": 0.0, "blend_deg": 4}]}
        r = np.array([1.0, 5.0, 5.0])
        bearing = np.array([0.0, 0.0, 180.0])
        b = np.radians(bearing)
        x, y = np.cos(b) * r * 1000.0, np.sin(b) * r * 1000.0
        h = P.apply_sea(sea, x, y, r, bearing, np.full(3, 300.0), 1)
        self.assertAlmostEqual(h[0], 300.0)          # inland of the taper: untouched
        self.assertLess(h[1], -30.0)                 # out at sea in the wedge (wrapping through north)
        self.assertAlmostEqual(h[2], 300.0)          # outside the wedge: untouched


if __name__ == "__main__":
    unittest.main()
