"""Preview renderer smoke tests."""
import unittest

import numpy as np

from sgde import parametric as pm
from sgde import preview as pv
from sgde.mesh import merge


class PreviewTests(unittest.TestCase):
    def test_render_draws_the_object(self):
        box = pm.bevel_box((100, 60, 40), 4, 3, slot="Stone_Rock")
        cam = pv.frame_bounds(*box.bounds(), 30.0, 20.0)
        img = pv.render(box, cam, 96, 80, ss=2)
        self.assertEqual(img.shape, (80, 96, 3))
        bg = pv.render(box.copy().translate((1e6, 0, 0)), cam, 96, 80, ss=2)
        changed = np.abs(img.astype(int) - bg.astype(int)).sum(axis=2) > 6
        self.assertGreater(changed.mean(), 0.1)

    def test_back_faces_are_culled(self):
        box = pm.bevel_box((100, 100, 100), 4, 3)
        cam = pv.Camera((0.0, 0.0, 0.0), (1.0, 0.0, 0.0), 60.0, near=1.0)  # inside the box
        inside = pv.render(box, cam, 64, 64, ss=1)
        empty = pv.render(box.copy().translate((1e6, 0, 0)), cam, 64, 64, ss=1)
        np.testing.assert_array_equal(inside, empty)

    def test_shadows_contact_sheet_and_clipping(self):
        ground = pm.bevel_box((2000, 2000, 10), 1, 1, center=(0, 0, -5))
        post = pm.bevel_box((50, 50, 400), 2, 2, center=(0, 0, 200))
        scene = merge([ground, post])
        cam = pv.Camera.look((-600.0, 0.0, 150.0), 0.0, -10.0, 70.0, near=5.0)
        img = pv.render(scene, cam, 64, 48, ss=1, lighting=pv.Lighting.outdoor(180.0, 30.0), shadows=True,
                        fog={"color": (0.5, 0.6, 0.7), "distance": 5e4})
        self.assertEqual(img.shape, (48, 64, 3))
        sheet = pv.contact_sheet(post, "post", 64, 1)
        self.assertEqual(sheet.size[0], 128)


if __name__ == "__main__":
    unittest.main()
