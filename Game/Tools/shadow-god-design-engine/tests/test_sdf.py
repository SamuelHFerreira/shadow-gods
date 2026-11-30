"""SDF primitives, booleans and the surface-nets mesher."""
import math
import unittest

import numpy as np

from sgde import mesher, sdf


class SdfTests(unittest.TestCase):
    def test_sphere_area_and_volume(self):
        m = mesher.mesh_sdf(sdf.sphere(50.0), 2.0)
        self.assertTrue(m.is_watertight())
        self.assertEqual(m.validate(watertight=True), [])
        self.assertAlmostEqual(m.area() / (4 * math.pi * 50 ** 2), 1.0, delta=0.005)
        self.assertAlmostEqual(m.volume() / (4.0 / 3.0 * math.pi * 50 ** 3), 1.0, delta=0.005)
        radial = m.positions / np.linalg.norm(m.positions, axis=1, keepdims=True)
        self.assertGreater(np.einsum("ij,ij->i", radial, m.normals).min(), 0.999)

    def test_narrow_band_matches_dense(self):
        shape = sdf.displace_fbm(sdf.round_box((30, 20, 15), 4), 3, 2.0, 15.0)
        lo, hi = shape.bounds
        lo, hi = lo - 2, hi + 2
        dims = tuple(int(np.ceil((h - l) / 1.0)) + 1 for l, h in zip(lo, hi))
        dense = sdf.evaluate_grid(shape, lo, 1.0, dims)
        band, fraction = sdf.evaluate_narrow_band(shape, lo, 1.0, dims)
        self.assertLess(fraction, 0.8)
        np.testing.assert_array_equal(np.sign(dense), np.sign(band))
        near = np.abs(dense) < 1.5
        np.testing.assert_allclose(band[near], dense[near], atol=1e-4)

    def test_primitives_sign(self):
        shapes = [sdf.box((10, 20, 30)), sdf.round_box((10, 20, 30), 3), sdf.ellipsoid((10, 20, 30)),
                  sdf.capsule((0, 0, -10), (0, 0, 10), 5), sdf.cylinder(10, 20), sdf.capped_cone(20, 10, 4),
                  sdf.torus(20, 5), sdf.superellipsoid((10, 20, 30), 0.5, 0.5)]
        for shape in shapes:
            with self.subTest(shape=shape):
                lo, hi = shape.bounds
                far = shape(np.array([hi + 10.0]))[0]
                self.assertGreater(far, 0)
        self.assertLess(sdf.box((10, 20, 30))(np.zeros((1, 3)))[0], 0)
        self.assertGreater(sdf.torus(20, 5)(np.zeros((1, 3)))[0], 0)
        self.assertLess(sdf.torus(20, 5)(np.array([[20.0, 0, 0]]))[0], 0)

    def test_booleans_and_mesh_validity(self):
        a = sdf.round_box((30, 20, 15), 3)
        b = sdf.sphere(14, (25, 0, 10))
        for shape in (a | b, a - b, a & sdf.sphere(28), sdf.smooth_union(a, b, k=6), sdf.smooth_subtract(a, b, k=4)):
            m = mesher.mesh_sdf(shape, 1.5)
            self.assertEqual(m.validate(), [])
            self.assertGreater(m.volume(), 0)

    def test_domain_ops(self):
        base = sdf.box((5, 5, 20))
        for shape in (base.twist(2.0), base.bend(1.0), base.mirror("x", 3.0), base.translate((1, 2, 3)).rotate(np.eye(3)),
                      base.scale(2.0)):
            m = mesher.mesh_sdf(shape, 1.0)
            self.assertGreater(m.n_faces, 100)
            self.assertGreater(m.volume(), 0)

    def test_round_cone(self):
        a, b = np.array([0.0, 0.0, 0.0]), np.array([0.0, 0.0, 100.0])
        cone = sdf.round_cone(a, b, 20.0, 5.0)
        pts = np.array([[0.0, 0.0, -20.0], [0.0, 0.0, 105.0], [20.0, 0.0, 0.0], [0.0, 0.0, 50.0], [0.0, 0.0, -30.0], [40.0, 0.0, 0.0]])
        d = cone(pts)
        np.testing.assert_allclose(d[:3], 0.0, atol=1e-6)        # on the end spheres and the wide rim
        self.assertLess(d[3], -5.0)                               # inside on the axis
        self.assertAlmostEqual(d[4], 10.0, places=6)              # beyond the wide end
        self.assertAlmostEqual(d[5], 20.0, places=4)              # beside the wide end
        # Its distance is exact: brute force against the surface of the swept spheres.
        t = np.linspace(0.0, 1.0, 2001)[:, None]
        rng = np.random.default_rng(1)
        q = rng.uniform(-60.0, 160.0, (200, 3))
        centres = a + t * (b - a)
        radii = 20.0 + t[:, 0] * (5.0 - 20.0)
        brute = (np.linalg.norm(q[:, None, :] - centres[None], axis=2) - radii[None]).min(axis=1)
        outside = brute > 0
        np.testing.assert_allclose(cone(q)[outside], brute[outside], atol=0.05)
        m = mesher.mesh_sdf(cone, 1.5)
        self.assertEqual(m.validate(watertight=True), [])

    def test_ao_and_convexity(self):
        shape = sdf.box((20, 20, 20))
        pts = np.array([[20.0, 0, 0], [20.0, 20.0, 0]])
        normals = np.array([[1.0, 0, 0], [1.0, 1.0, 0]]) / [[1.0], [math.sqrt(2)]]
        ao = sdf.ambient_occlusion(shape, pts, normals, 10.0)
        np.testing.assert_allclose(ao, 1.0, atol=1e-6)  # nothing occludes a convex box
        convex = sdf.convexity(shape, pts, 2.0)
        self.assertGreater(convex[1], convex[0])  # the edge is more convex than the face centre


if __name__ == "__main__":
    unittest.main()
