"""Mesh kernel and parametric builders: validity, winding, watertightness, transforms."""
import math
import unittest

import numpy as np

from sgde import parametric as pm
from sgde.mesh import Mesh, merge


def cube():
    p = np.array([[x, y, z] for z in (0, 1) for y in (0, 1) for x in (0, 1)], float) * 100.0
    f = [[0, 2, 1], [1, 2, 3], [4, 5, 6], [5, 7, 6], [0, 1, 4], [1, 5, 4],
         [2, 6, 3], [3, 6, 7], [0, 4, 2], [2, 4, 6], [1, 3, 5], [3, 7, 5]]
    return Mesh(p, f, slot="Test")


class MeshTests(unittest.TestCase):
    def assertValid(self, mesh, watertight=True):
        self.assertEqual(mesh.validate(watertight=watertight), [], mesh)
        self.assertTrue(np.isfinite(mesh.positions).all())

    def test_cube_winding_points_outward(self):
        m = cube().compute_normals(30.0)
        self.assertAlmostEqual(m.volume(), 1e6, places=3)
        self.assertTrue(m.is_watertight())
        self.assertValid(m)
        # Hard edges: every corner splits into three vertices.
        self.assertEqual(m.n_vertices, 24)

    def test_smooth_normals_share_vertices(self):
        m = cube().compute_normals(180.0)
        self.assertEqual(m.n_vertices, 8)
        corner = m.normals[np.argmin(m.positions.sum(axis=1))]
        np.testing.assert_allclose(corner, -np.ones(3) / math.sqrt(3), atol=1e-6)

    def test_mirror_keeps_faces_outward(self):
        m = pm.bevel_box((100, 60, 40), 4, 3)
        mirrored = m.copy().mirror("y")
        self.assertGreater(mirrored.volume(), 0)
        self.assertValid(mirrored)
        mirrored.transform(np.diag([1.0, -1.0, -1.0]))  # a rotation: no winding change
        self.assertGreater(mirrored.volume(), 0)

    def test_transform_normals(self):
        m = pm.bevel_box((100, 60, 40), 4, 3)
        m.rotate("z", 37.0).translate((10, 20, 30)).scale(2.0)
        self.assertValid(m)
        self.assertGreater(m.volume(), 0)

    def test_weld_and_degenerate(self):
        a = cube()
        b = cube()
        both = merge([a, b])
        both.weld(1e-3, attributes=False)
        self.assertEqual(both.n_vertices, 8)
        degenerate = Mesh([[0, 0, 0], [1, 0, 0], [2, 0, 0]], [[0, 1, 2]])
        degenerate.remove_degenerate(1e-9)
        self.assertEqual(degenerate.n_faces, 0)

    def test_box_uvs_in_centimetres(self):
        m = pm.bevel_box((100, 60, 40), 0.0, 1).box_uvs()
        _, area = m.face_normals()
        uv = m.uvs[m.faces]
        uv_area = 0.5 * np.abs(np.cross(uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]))
        np.testing.assert_allclose(uv_area, area, rtol=1e-9)  # 1 UV unit = 1 cm on every face

    def test_parametric_builders_are_watertight(self):
        builders = {
            "bevel_box": pm.bevel_box((100, 60, 40), 4, 4),
            "loft": pm.loft(np.array([[0, 0, 0], [0, 0, 50], [10, 0, 100]], float), pm.superellipse(10, 6, 3.0, 24)),
            "lathe": pm.lathe([[0, 0], [30, 0], [35, 40], [30, 80], [0, 80]], 32),
            "extrude": pm.extrude([[0, 0], [100, 0], [100, 50], [40, 80], [0, 50]], 30, bevel=3, bevel_segments=3),
            "tube": pm.sweep_tube([[0, 0, 0], [100, 0, 50], [200, 50, 0]], 5),
            "closed_tube": pm.sweep_tube([[0, 0, 0], [100, 0, 0], [100, 100, 0], [0, 100, 0]], 5, closed=True),
            "rope": pm.rope([[0, 0, 0], [100, 0, 50], [200, 50, 0]], 2),
            "planks": pm.planks(200, 100, seed=1),
        }
        for name, mesh in builders.items():
            with self.subTest(name):
                self.assertValid(mesh)
                self.assertTrue(mesh.is_watertight(), name)
                self.assertGreater(mesh.volume(), 0, name)

    def test_ribbon_is_valid(self):
        # Two-sided: front and back share positions, so only the non-topological checks apply.
        m = pm.ribbon([[0, 0, 0], [100, 0, 50], [200, 50, 0]], 20)
        self.assertEqual([p for p in m.validate() if "edges" not in p], [])
        one = pm.ribbon([[0, 0, 0], [100, 0, 50], [200, 50, 0]], 20, two_sided=False)
        self.assertValid(one, watertight=False)

    def test_plank_variation_in_blue(self):
        m = pm.planks(300, 100, seed=4)
        self.assertGreater(len(np.unique(np.round(m.colors[:, 2], 6))), 3)

    def test_loft_uvs_follow_arc_length(self):
        path = np.array([[0, 0, z] for z in np.linspace(0, 200, 11)], float)
        m = pm.loft(path, pm.circle(10, 32), caps=False)
        self.assertAlmostEqual(float(np.ptp(m.uvs[:, 1])), 200.0, places=3)
        self.assertAlmostEqual(float(np.ptp(m.uvs[:, 0])), 2 * math.pi * 10, delta=0.5)

    def test_triangulate_concave(self):
        poly = np.array([[0, 0], [4, 0], [4, 4], [2, 1.5], [0, 4]], float)
        tris = pm.triangulate_polygon(poly)
        self.assertEqual(len(tris), 3)
        area = sum(0.5 * np.cross(poly[b] - poly[a], poly[c] - poly[a]) for a, b, c in tris)
        self.assertAlmostEqual(area, pm.signed_area(poly), places=9)


if __name__ == "__main__":
    unittest.main()
