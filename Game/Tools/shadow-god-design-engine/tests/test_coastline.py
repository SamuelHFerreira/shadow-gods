"""The coastline kind: the pinned edge, sectors without gaps, masks, validity and determinism."""
import unittest

import numpy as np

from sgde import specs
from sgde.generators import deep_merge, get, kinds
from sgde.generators import coastline as C
from sgde.generators import coastline_profiles as CP


def _build(params, seed=7, name="CoastTest"):
    gen = get("coastline")
    merged = deep_merge(gen.defaults, params)
    return C.build_coastline(specs.Spec("coastline", name, "Test", seed, params), merged, log=lambda *_: None), merged


FAST = {"quad_m": 1.6, "sector_m": 40.0, "ao_m": 3.0, "width_m": 60.0}
CURVED = dict(FAST, polyline=[[0, -6000], [1500, -2000], [1000, 2500], [0, 6000]], edge_height_cm=[900, 1100, 350, 300],
              segments=[{"profile": "cliff"}, {"profile": "beach"}, {"profile": "beach", "sediment": "Ground_BlackSand"}])


class ProfileTests(unittest.TestCase):
    def test_every_profile_starts_at_the_edge_and_ends_on_the_seabed(self):
        shore = CP.Shore(edge=8.0, sea=0.0, tide=3.0, bed=-30.0, width=80.0)
        for kind in CP.PROFILE_KINDS:
            with self.subTest(kind):
                prof = CP.build(kind, CP.PROFILE_DEFAULTS[kind], shore)
                self.assertEqual((prof.t[0], prof.z[0]), (0.0, 8.0))
                self.assertAlmostEqual(prof.z[-1], -30.0, delta=1e-6)
                self.assertGreaterEqual(prof.t[-1], 80.0 - 1e-6)
                self.assertTrue(np.all(np.diff(prof.t) >= 0.0))
                t, z, attrs = CP.resample(prof, 50)
                self.assertEqual((t[0], z[0]), (0.0, 8.0))
                for values in attrs.values():
                    self.assertTrue(np.all((values >= 0.0) & (values <= 1.0)))


class CoastlineTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.assets, cls.params = _build(dict(CURVED, skirt_m=0.0))

    def test_registered(self):
        self.assertIn("coastline", kinds())

    def test_valid_meshes(self):
        for asset in self.assets:
            hard, _ = specs._check(asset)
            self.assertEqual(hard, [], asset.name)
            self.assertEqual(asset.pivot, "world")

    def test_landward_edge_is_pinned_exactly(self):
        edge = C.Edge(self.params)
        points = np.concatenate([a.mesh.positions for a in self.assets])
        lookup = {tuple(np.round(p, 6)) for p in points}
        for xy, z in zip(edge.xy, edge.edge_z):
            self.assertIn(tuple(np.round([xy[0] * 100.0, xy[1] * 100.0, z * 100.0], 6)), lookup)
        # The input polyline's own vertices are on the edge, at their own heights.
        for (x, y), h in zip(self.params["polyline"], self.params["edge_height_cm"]):
            self.assertIn(tuple(np.round([x, y, h], 6)), lookup)
        # Nothing lies on the land side of the edge.
        strip = C.Strip(self.params, 7, log=lambda *_: None)
        rows = strip._row_of(points / 100.0)
        offset = np.einsum("ij,ij->i", points[:, :2] / 100.0 - edge.xy[rows], edge.normal[rows])
        self.assertGreater(offset.min(), -0.05)

    def test_sectors_join_without_gaps(self):
        strip = C.Strip(self.params, 7, log=lambda *_: None)
        rows, cols = strip.t.shape
        from sgde.mesh import merge
        ground = merge([a.mesh for a in self.assets])
        report = ground.edge_report(tolerance=1e-3)
        # Only the strip's own outline is open: two long sides and two ends.
        self.assertEqual(report["boundary"], 2 * (rows - 1) + 2 * (cols - 1))
        self.assertGreater(len(self.assets), 2)

    def test_masks(self):
        from sgde.mesh import merge
        mesh = merge([a.mesh for a in self.assets])
        c, z = mesh.colors, mesh.positions[:, 2] / 100.0
        self.assertTrue(np.all((c >= 0.0) & (c <= 1.0)))
        self.assertGreater(c[np.abs(z) < 0.3, 1].mean(), 0.5)            # surf at the waterline
        self.assertLess(c[z > 6.0, 1].mean(), 0.05)                       # not up on the cliff top
        self.assertTrue(np.all(c[z < -2.0, 2] > 0.99))                    # wet below high water
        self.assertLess(c[z > 8.0, 2].mean(), 0.05)
        faces_z = mesh.positions[mesh.faces, 2].mean(axis=1) / 100.0
        rock_slot = mesh.slot_names.index("Stone_Rock")
        steep = np.abs(mesh.face_normals()[0][:, 2]) < 0.4
        self.assertGreater(np.mean(mesh.face_slots[steep & (faces_z > 2.0)] == rock_slot), 0.9)   # cliff faces are rock
        self.assertGreater(np.ptp(c[:, 0]), 0.3)                          # AO varies

    def test_deterministic(self):
        a, _ = _build(dict(CURVED, skirt_m=0.0))
        b, _ = _build(dict(CURVED, skirt_m=0.0), seed=8)
        for x, y in zip(self.assets, a):
            np.testing.assert_array_equal(x.mesh.positions, y.mesh.positions)
            np.testing.assert_array_equal(x.mesh.colors, y.mesh.colors)
        self.assertFalse(all(x.mesh.n_vertices == y.mesh.n_vertices and np.allclose(x.mesh.positions, y.mesh.positions)
                             for x, y in zip(self.assets, b)))


class DressingTests(unittest.TestCase):
    def test_revetment_marsh_stacks_and_island(self):
        params = dict(FAST, polyline=[[0, -4500], [0, -1500], [0, 1500], [0, 4500]], edge_height_cm=[1200, 1200, 300, 600],
                      tide_range_cm=600,
                      segments=[{"profile": "revetment"}, {"profile": "mangrove"},
                                {"profile": "sea_stacks", "count": 1, "stack_triangles": 15000, "height_m": [8, 8], "radius_m": [3, 3]}],
                      stacks=[{"at_m": 80.0, "offset_m": 45.0, "height_m": 9.0, "radius_m": 3.0, "kind": "bedded",
                               "target_triangles": 15000}])
        assets, _ = _build(params, seed=3)
        slots = set()
        for asset in assets:
            hard, _ = specs._check(asset)
            self.assertEqual(hard, [], asset.name)
            slots.update(asset.mesh.slot_names)
        for family in ("Stone_GraniteAshlar", "Wood_Weathered", "Wood_Tarred", "Bark_Oak", "Ground_Mud"):
            self.assertIn(family, slots)
        stacks = [a for a in assets if a.extras.get("kind") == "sea_stack"]
        self.assertEqual(len(stacks), 2)
        for stack in stacks:
            self.assertGreater(stack.mesh.positions[:, 2].max() / 100.0, 7.0)
        sockets = [s for a in assets for s in a.sockets]
        self.assertTrue(any(s["name"].startswith("Canopy_") for s in sockets))

    def test_closed_island(self):
        t = np.linspace(0, 2 * np.pi, 9)[:-1]
        ring = np.stack([np.cos(t) * 9000.0, np.sin(t) * 9000.0], 1).tolist()
        params = dict(FAST, polyline=ring, closed=True, sea_side="right", edge_height_cm=400, skirt_m=0.0,
                      segments=[{"profile": "beach"}], width_m=40.0, normal_smooth_m=10.0)
        assets, merged = _build(params)
        from sgde.mesh import merge
        mesh = merge([a.mesh for a in assets])
        self.assertEqual([p for p in mesh.validate(winding_tolerance=0.02) if "edges" not in p], [])
        strip = C.Strip(merged, 7, log=lambda *_: None)
        self.assertEqual(mesh.edge_report()["boundary"], 2 * len(strip.edge.xy))
        # The sea is outside: the strip lies beyond the ring.
        self.assertGreater(np.hypot(mesh.positions[:, 0], mesh.positions[:, 1]).min(), 9000.0 * np.cos(np.pi / 8) - 1.0)


if __name__ == "__main__":
    unittest.main()
