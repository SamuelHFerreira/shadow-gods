"""The arch_kit generator: arch outlines, masonry fitting, seamless bays, reveals, sockets, styles,
determinism and every piece's validity.

The culture pieces with thousands of bricks (bow-house, smock mill, humpback bridge, revetment)
take tens of seconds each with the colour bake; the default run builds them with coarse
masonry and no bake (geometry rules still apply). SGDE_SLOW_TESTS=1 builds them as specified.
"""
import math
import os
import unittest

import numpy as np

from sgde import palette, specs
from sgde.generators import deep_merge, get, kinds
from sgde.generators import arch_kit as K
from sgde.generators import arch_masonry as M
from sgde.generators import arch_styles as S

SLOW = os.environ.get("SGDE_SLOW_TESTS") == "1"
COARSE = {"masonry": {"course_cm": 30.0, "length_cm": [60.0, 90.0]}}


def build(params, seed=3, name="T"):
    gen = get("arch_kit")
    spec = specs.Spec("arch_kit", name, "Test", seed, params)
    return gen.fn(spec, deep_merge(gen.defaults, params))[0]


class ArchOutlineTests(unittest.TestCase):
    def test_heads_reach_the_crown_and_stay_z_convex(self):
        for arch in ("flat", "shouldered", "segmental", "round", "pointed", "oval", "horseshoe"):
            with self.subTest(arch=arch):
                op = M.Opening({"kind": "window", "width": 100.0, "height": 180.0, "bottom": 90.0, "arch": arch})
                self.assertAlmostEqual(op.top, 270.0, delta=0.5)
                self.assertAlmostEqual(op.poly[:, 1].min(), 90.0, delta=1e-6)
                # Every column crosses the outline once: one interval, inside the width (horseshoe bulges).
                us = np.linspace(op.poly[:, 0].min() + 0.1, op.poly[:, 0].max() - 0.1, 41)
                lo, hi = M.poly_columns(op.poly, us)
                self.assertTrue(np.all(np.isfinite(lo)) and np.all(hi > lo))

    def test_arch_shapes(self):
        seg = M.Opening({"width": 160.0, "height": 210.0, "arch": "segmental", "rise": 34.0, "kind": "door"})
        self.assertAlmostEqual(seg.spring, 176.0, delta=1e-6)
        pointed = M.Opening({"width": 100.0, "height": 200.0, "arch": "pointed", "ratio": 1.0})
        self.assertAlmostEqual(pointed.rise, 50.0 * math.sqrt(3.0), delta=0.01)   # equilateral
        shoe = M.Opening({"width": 100.0, "height": 200.0, "arch": "horseshoe", "horseshoe_deg": 25.0})
        self.assertGreater(np.ptp(shoe.poly[:, 0]), 100.0 + 5.0)                  # wider than its jambs
        oc = M.Opening({"kind": "oculus", "width": 80.0, "height": 80.0, "bottom": 100.0})
        self.assertAlmostEqual(oc.poly[:, 1].max(), 180.0, delta=0.1)

    def test_unit_pieces_fit_round_an_opening(self):
        op = M.Opening({"kind": "door", "width": 160.0, "height": 210.0, "arch": "round"})
        dom = M.Region(np.array([[-300.0, 0.0], [300.0, 0.0], [300.0, 400.0], [-300.0, 400.0]]), "domain")
        rows = M.fit_courses([(0.0, 400.0)], 40.0, 0.0, 1)
        units = M.lay_units(rows, -300.0, 300.0, "ashlar", 300.0, (60.0, 110.0), 7, 1.0)
        area = 0.0
        for u in units:
            for poly, tags in M.unit_pieces(u[:8], dom, [M.Region(op.poly)]):
                area += abs(M.pm.signed_area(poly))
                # No piece reaches into the opening.
                inside = (np.abs(poly[:, 0]) < 79.0) & (poly[:, 1] < 130.0)
                self.assertFalse(inside.any())
        opening = abs(M.pm.signed_area(op.poly))
        joints = 600.0 * 400.0 - opening - area
        self.assertGreater(area, 0.9 * (600.0 * 400.0 - opening))       # the wall is filled but for joints
        self.assertGreater(joints, 0.0)

    def test_bonds_repeat_with_the_period(self):
        for bond, length in (("flemish", 22.0), ("english", 22.0), ("running", 22.0), ("ashlar", (60.0, 110.0))):
            with self.subTest(bond=bond):
                cuts, phase = M.course_pattern(bond, 3, 300.0, length, 5)
                self.assertAlmostEqual(cuts[0], 0.0)
                self.assertAlmostEqual(cuts[-1], 300.0)
                self.assertTrue(np.all(np.diff(cuts) > 0))


class ArchKitTests(unittest.TestCase):
    def test_registered_pieces(self):
        self.assertIn("arch_kit", kinds())
        K._load_parts()
        for name in ("wall_bay", "facade_bay", "corbel", "parapet", "balustrade", "stair_flight", "column", "dome", "roof",
                     "chimney", "door_leaf", "gallery_ledge", "lift_cage", "coral_pod_house", "coral_bridge", "lantern_spire",
                     "bow_house", "smock_mill", "humpback_bridge", "revetment_segment", "gold_wall_panel", "tooth_column",
                     "tribute_stair"):
            self.assertIn(name, K.PIECES)

    def test_every_style_builds_a_valid_bay_with_known_families(self):
        for style in S.STYLES:
            with self.subTest(style=style):
                a = build({"piece": "wall_bay", "style": style, "bake": False,
                           "openings": [{"kind": "door", "u": -120.0, "bottom": 0.0}, {"kind": "window", "u": 150.0}]})
                hard, _ = specs._check(a)
                self.assertEqual(hard, [])
                unknown = [s for s in a.mesh.slot_names if not palette.family(s)["known"]]
                self.assertEqual(unknown, [], unknown)
                self.assertLess(a.mesh.n_faces, 400_000)

    def test_bays_tile_seamlessly(self):
        """The two ends of a bay carry the same section, unit for unit: the coursing and every cut
        unit continue into the next bay."""
        for style in ("ashveil_basalt", "tidemarch_brick", "galeport_limestone"):
            with self.subTest(style=style):
                a = build({"piece": "wall_bay", "style": style, "bake": False, "plinth": False, "cornice": False,
                           "openings": [{"kind": "window", "u": 0.0}]})
                m = a.mesh
                w = a.extras["tile_period_cm"]
                p = m.positions
                left = np.round(p[np.abs(p[:, 1] + w / 2.0) < 1e-4][:, [0, 2]], 2)
                right = np.round(p[np.abs(p[:, 1] - w / 2.0) < 1e-4][:, [0, 2]], 2)
                self.assertGreater(len(left), 20)
                self.assertEqual(sorted(map(tuple, np.unique(left, axis=0))), sorted(map(tuple, np.unique(right, axis=0))))

    def test_window_reveal_has_depth(self):
        st = S.style("ashveil_basalt")
        a = build({"piece": "wall_bay", "style": "ashveil_basalt", "bake": False, "openings": [{"kind": "window", "u": 0.0}]})
        m = a.mesh
        glass = m.slot_names.index("Glass_Leaded")
        xs = m.positions[np.unique(m.faces[m.face_slots == glass])][:, 0]
        self.assertAlmostEqual(float(np.median(xs)), -st["window"]["reveal_cm"], delta=1.0)
        # The sill projects in front of the face.
        self.assertGreater(m.positions[:, 0].max(), 5.0)

    def test_facade_sockets_and_storeys(self):
        a = build({"piece": "facade_bay", "style": "galeport_limestone", "bake": False})
        names = {s["name"] for s in a.sockets}
        for n in ("Bay_L", "Bay_R", "Top", "Floor_1", "Door_0"):
            self.assertIn(n, names)
        bl = next(s for s in a.sockets if s["name"] == "Bay_L")["position_cm"]
        br = next(s for s in a.sockets if s["name"] == "Bay_R")["position_cm"]
        self.assertAlmostEqual(br[1] - bl[1], 600.0)
        top = next(s for s in a.sockets if s["name"] == "Top")["position_cm"][2]
        self.assertAlmostEqual(top, 380.0 + 290.0)

    def test_bake_and_determinism(self):
        params = {"piece": "facade_bay", "style": "tidemarch_brick", "storeys_count": 1, "width_cm": 300.0}
        a, b, c = build(params, 5), build(params, 5), build(params, 6)
        np.testing.assert_array_equal(a.mesh.positions, b.mesh.positions)
        np.testing.assert_array_equal(a.mesh.colors, b.mesh.colors)
        # The masonry belongs to the style (so bays tile); the spec seed varies the grime.
        np.testing.assert_array_equal(a.mesh.positions, c.mesh.positions)
        self.assertFalse(np.allclose(a.mesh.colors[:, 3], c.mesh.colors[:, 3]))
        col = a.mesh.colors
        self.assertGreater(np.ptp(col[:, 0]), 0.3)          # AO varies
        self.assertGreater(col[:, 1].max(), 0.4)            # worn edges exist
        self.assertGreater(np.ptp(col[:, 2]), 0.5)          # per-brick variation
        self.assertGreater(col[:, 3].max(), 0.5)            # grime at the foot and under sills

    def test_generic_pieces_are_valid(self):
        cases = [
            {"piece": "corbel", "style": "ashveil_basalt", "kind": "stepped"},
            {"piece": "corbel", "style": "galeport_limestone", "kind": "ogee"},
            {"piece": "parapet", "style": "ashveil_basalt", "kind": "rail", "hazard": True},
            {"piece": "parapet", "style": "millhaven_gothic", "kind": "crenellated", "height_cm": 180.0, "style_overrides": COARSE},
            {"piece": "balustrade", "style": "galeport_limestone"},
            {"piece": "stair_flight", "style": "sunwound_gilt", "count": 8, "landing_cm": 200.0, "style_overrides": COARSE},
            {"piece": "column", "style": "galeport_limestone", "flutes": 16},
            {"piece": "dome", "style": "galeport_limestone", "drum_cm": 120.0, "ribs": 12, "courses_cm": 40.0, "lantern": True},
            {"piece": "dome", "style": "galeport_limestone", "half": True},
            {"piece": "roof", "style": "millhaven_gothic", "length_cm": 400.0, "depth_cm": 500.0, "style_overrides": COARSE},
            {"piece": "roof", "style": "galeport_limestone", "type": "hip", "length_cm": 600.0, "depth_cm": 500.0},
            {"piece": "roof", "style": "tidemarch_brick", "covering": "pantile", "length_cm": 300.0, "depth_cm": 400.0, "style_overrides": COARSE},
            {"piece": "roof", "style": "millhaven_gothic", "type": "cone", "radius_cm": 200.0},
            {"piece": "roof", "style": "galeport_limestone", "type": "onion", "radius_cm": 150.0},
            {"piece": "chimney", "style": "tidemarch_brick", "style_overrides": COARSE},
            {"piece": "door_leaf", "style": "ashveil_basalt"},
            {"piece": "door_leaf", "style": "sunwound_gilt", "leaf": {"style": "panelled", "gilt_edges": True}},
        ]
        for params in cases:
            with self.subTest(params=params):
                a = build(dict(params, bake=False))
                hard, _ = specs._check(a)
                self.assertEqual(hard, [])
                self.assertGreater(a.mesh.n_faces, 20)
                self.assertLess(a.mesh.n_faces, 600_000)

    def test_roof_courses_are_geometry(self):
        a = build({"piece": "roof", "style": "millhaven_gothic", "length_cm": 400.0, "depth_cm": 500.0, "gable_walls": False, "bake": False})
        slate = a.mesh.slot_names.index("Slate_Roof")
        n_slate_faces = int((a.mesh.face_slots == slate).sum())
        # About 400 / 30 slates a course, 18 courses a side on two sides, 12 triangles each.
        self.assertGreater(n_slate_faces, 12 * 2 * 12 * 14)
        self.assertGreater(np.ptp(a.mesh.colors[a.mesh.faces[a.mesh.face_slots == slate][:, 0], 2]), 0.8)

    def test_culture_pieces_are_valid(self):
        cases = [
            ("gallery_ledge", "ashveil_basalt", {"arc_cm": 600.0, "depth_cm": 600.0}),
            ("lift_cage", "ashveil_basalt", {}),
            ("gold_wall_panel", "sunwound_gilt", {"width_cm": 400.0, "height_cm": 320.0}),
            ("tooth_column", "sunwound_gilt", {"height_cm": 1200.0, "base_cm": 300.0, "tip_cm": 100.0}),
            ("tribute_stair", "sunwound_gilt", {"count": 12, "landing_cm": 300.0, "style_overrides": COARSE}),
            ("lantern_spire", "thistlewind_coral", {}),
            ("coral_bridge", "thistlewind_coral", {"span_cm": 1500.0}),
            ("coral_pod_house", "thistlewind_coral", {"voxel_cm": 9.0}),
        ]
        if SLOW:
            cases += [("bow_house", "tidemarch_brick", {}), ("smock_mill", "tidemarch_brick", {}),
                      ("humpback_bridge", "tidemarch_brick", {}), ("revetment_segment", "tidemarch_brick", {})]
        else:
            cases += [("bow_house", "tidemarch_brick", {"style_overrides": COARSE, "bake": False}),
                      ("smock_mill", "tidemarch_brick", {"style_overrides": COARSE, "bake": False}),
                      ("humpback_bridge", "tidemarch_brick", {"style_overrides": COARSE, "bake": False}),
                      ("revetment_segment", "tidemarch_brick", {"length_cm": 800.0, "drop_cm": 500.0, "bake": False})]
        for piece, style, extra in cases:
            with self.subTest(piece=piece):
                a = build(dict({"piece": piece, "style": style}, **extra))
                hard, _ = specs._check(a)
                self.assertEqual(hard, [])
                self.assertLess(a.mesh.n_faces, 1_500_000)
                self.assertTrue(a.sockets)
                unknown = [s for s in a.mesh.slot_names if not palette.family(s)["known"]]
                self.assertEqual(unknown, [], unknown)

    def test_tooth_column_proportions(self):
        a = build({"piece": "tooth_column", "style": "sunwound_gilt", "bake": False})
        lo, hi = a.mesh.bounds()
        self.assertAlmostEqual(hi[2], 4000.0, delta=40.0)
        base = a.mesh.positions[np.abs(a.mesh.positions[:, 2] - 100.0) < 10.0]
        self.assertTrue(500.0 < np.ptp(base[:, 1]) < 760.0)            # 5-7 m thick at the base
        tip = next(s for s in a.sockets if s["name"] == "Tip")["position_cm"]
        lean = math.degrees(math.atan2(tip[0], tip[2]))
        self.assertTrue(1.5 < lean < 4.0)                             # curved 4-6 degrees along its length
        gilt = a.mesh.slot_names.index("Metal_Gilt")
        gz = a.mesh.positions[np.unique(a.mesh.faces[a.mesh.face_slots == gilt])][:, 2]
        self.assertAlmostEqual(float(np.ptp(gz)), 300.0, delta=30.0)   # a 3 m band

    def test_tribute_stair_dimensions(self):
        a = build({"piece": "tribute_stair", "style": "sunwound_gilt", "count": 20, "landing_cm": 1200.0, "bake": False,
                   "style_overrides": COARSE})
        self.assertAlmostEqual(a.extras["rise_cm"], 20 * 16.0)
        self.assertAlmostEqual(a.extras["run_cm"], 20 * 40.0 + 1200.0)
        lo, hi = a.mesh.bounds()
        self.assertGreater(hi[1] - lo[1], 800.0)


if __name__ == "__main__":
    unittest.main()
