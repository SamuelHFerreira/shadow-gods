"""The airship generator: determinism, the brief's ratios, valid meshes, sockets and budgets.

Building every class at full detail with the colour bake takes minutes, so the class sweep
skips the bake (`lod.bake: false`, geometry is unchanged); set SGDE_SLOW_TESTS=1 to also build
the two largest classes with the bake and check their full budgets.
"""
import hashlib
import json
import os
import unittest
from pathlib import Path

import numpy as np

from sgde import specs
from sgde.generators import get, kinds
from sgde.generators import airship as A

ENGINE = Path(__file__).resolve().parent.parent
SHIP_BUDGET = 1_500_000
SCREW_BUDGET = 20_000

# The brief's rules (blueprint/airships.json, galeport_brief.proportions) that every class must
# meet; the Petrel is a skiff and uses the skiff ranges.
RULES = {
    "envelope_to_hull_length": (1.25, 1.6),
    "envelope_fineness": (4.0, 5.5),
    "envelope_diameter_to_hull_height": (1.4, 2.0),
    "gap_to_envelope_diameter": (0.10, 0.30),
    "hull_height_to_length": (0.17, 0.24),
}
SKIFF = {"envelope_to_hull_length": (1.2, 1.3), "envelope_fineness": (3.0, 3.5)}
TWIN = {"envelope_to_hull_length": (0.95, 1.15)}


def _build(cls, seed=3, **params):
    spec = specs.Spec("airship", f"Airship_{cls.capitalize()}", "Airships", seed, dict(params, **{"class": cls}))
    return A.build(spec, {})


def _digest(mesh):
    h = hashlib.sha1()
    for arr in (mesh.positions, mesh.faces, mesh.normals, mesh.uvs, mesh.colors, mesh.face_slots):
        h.update(np.ascontiguousarray(np.round(arr, 5) if arr.dtype.kind == "f" else arr).tobytes())
    return h.hexdigest()


class AirshipTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.fleet = {c: _build(c, lod={"bake": False}) for c in A.CLASSES}

    def test_registered(self):
        self.assertIn("airship", kinds())
        self.assertIn("harbour_prop", kinds())

    def test_deterministic(self):
        a = _build("petrel", seed=5)
        b = _build("petrel", seed=5)
        self.assertEqual([x.name for x in a], [x.name for x in b])
        for x, y in zip(a, b):
            self.assertEqual(_digest(x.mesh), _digest(y.mesh))
            self.assertEqual(json.dumps(x.extras, sort_keys=True), json.dumps(y.extras, sort_keys=True))

    def test_ratios_against_the_brief(self):
        for cls, assets in self.fleet.items():
            ratios = assets[0].extras["ratios"]
            rules = dict(RULES)
            if cls == "petrel":
                rules.update(SKIFF)
            if cls == "albatross":
                rules.update(TWIN)
                rules.pop("envelope_diameter_to_hull_height")   # per single envelope; twins sit side by side
            for key, (lo, hi) in rules.items():
                with self.subTest(cls=cls, ratio=key):
                    self.assertGreaterEqual(ratios[key], lo - 1e-3)
                    self.assertLessEqual(ratios[key], hi + 1e-3)
            # Hard limits never pass.
            self.assertLessEqual(ratios["gap_to_envelope_diameter"], 0.35)
            self.assertGreaterEqual(ratios["hull_height_to_length"], 0.15)

    def test_meshes_valid(self):
        for cls, assets in self.fleet.items():
            for asset in assets:
                with self.subTest(asset=asset.name):
                    hard, _ = specs._check(asset)
                    self.assertEqual(hard, [])
                    self.assertTrue(np.isfinite(asset.mesh.positions).all())

    def test_sockets(self):
        for cls, assets in self.fleet.items():
            ship = assets[0]
            sockets = ship.extras["sockets"]
            names = {s["name"] for s in sockets}
            with self.subTest(cls=cls):
                self.assertTrue("bridle" in names or "bridle_0" in names)
                self.assertIn("gangway_R", names)
                self.assertIn("gangway_L", names)
                self.assertIn("deck_centre", names)
                screws = [s for s in sockets if s["type"] == "screw"]
                self.assertGreater(len(screws), 0)
                lo, hi = ship.mesh.bounds()
                for s in sockets:
                    self.assertEqual(len(s["position_cm"]), 3)
                    self.assertEqual(len(s["rotation_deg"]), 3)
                # The same sockets become the mesh's static-mesh sockets on import.
                self.assertEqual({s["name"] for s in ship.sockets}, names)
                self.assertEqual(len(names), len(sockets))          # names are unique
                for s in screws:
                    self.assertTrue(s["mesh"].startswith("/ShadowGodsArt/Meshes/Airships/SM_Airship_"))
                    self.assertEqual(s["axis"], "X")
                    # Every screw pivot sits inside the ship's reach (on its mount, not floating off).
                    self.assertTrue(np.all(np.asarray(s["position_cm"]) > lo - 400.0) and np.all(np.asarray(s["position_cm"]) < hi + 400.0))
                # The standard livery emits its rotors, and every socket points at one of them.
                rotors = {f"/ShadowGodsArt/Meshes/Airships/SM_{a.name}" for a in assets[1:]}
                self.assertTrue({s["mesh"] for s in screws} <= rotors)

    def test_budgets(self):
        for cls, assets in self.fleet.items():
            with self.subTest(cls=cls):
                self.assertLess(assets[0].mesh.n_faces, SHIP_BUDGET)
                for rotor in assets[1:]:
                    self.assertLess(rotor.mesh.n_faces, SCREW_BUDGET)

    def test_classes_distinct(self):
        """Each class has its own silhouette size and its primary features."""
        loa = {c: a[0].extras["ratios"]["loa_cm"] for c, a in self.fleet.items()}
        self.assertEqual(sorted(loa, key=loa.get), ["petrel", "tern", "kittiwake", "cormorant", "skua", "albatross"])
        slots = {c: set(a[0].mesh.slot_names) for c, a in self.fleet.items()}
        self.assertIn("Glow_Candle", slots["kittiwake"])        # the lit saloon
        self.assertEqual(len([s for s in self.fleet["albatross"][0].extras["sockets"] if s["name"].startswith("bridle")]), 2)
        self.assertEqual(len([s for s in self.fleet["albatross"][0].extras["sockets"] if s["type"] == "screw"]), 6)

    def test_variant_shares_rotors(self):
        assets = A.build(specs.Spec("airship", "Airship_Skua_Pirate", "Airships", 52,
                                    {"class": "skua", "livery": "pirate", "lod": {"bake": False}}), {})
        self.assertEqual(len(assets), 1)          # the rotors come from SM_Airship_Skua_Screw*
        self.assertIn("Glow_Ember", assets[0].mesh.slot_names)
        self.assertNotIn("Glow_Aether", assets[0].mesh.slot_names)
        meshes = {s["mesh"] for s in assets[0].extras["sockets"] if s["type"] == "screw"}
        self.assertTrue(all("SM_Airship_Skua_Screw" in m for m in meshes))

    def test_specs_parse(self):
        for path in sorted((ENGINE / "specs" / "airships").glob("*.json")):
            with self.subTest(path.name):
                spec = specs.load_spec(path)
                self.assertEqual(spec.kind, "airship")
                self.assertEqual(spec.kit, "Airships")
                params = A.resolve_params(spec.params)
                self.assertIn(params["class"], A.CLASSES)
                A.livery_slots(params)

    def test_harbour_props(self):
        gen = get("harbour_prop")
        for prop in ("mooring_mast", "cargo_crane", "gangway", "cargo_net", "cell_rack", "fuel_line", "lamp_post"):
            with self.subTest(prop=prop):
                asset = gen.fn(specs.Spec("harbour_prop", "T", "Harbour", 1, {"prop": prop}), dict(gen.defaults, prop=prop))[0]
                hard, _ = specs._check(asset)
                self.assertEqual(hard, [])
                self.assertEqual(asset.kit, "Harbour")
                self.assertTrue(asset.name.startswith("Harbour_"))
                self.assertGreaterEqual(asset.mesh.positions[:, 2].min(), -1e-3)
                self.assertLess(asset.mesh.n_faces, 200_000)

    @unittest.skipUnless(os.environ.get("SGDE_SLOW_TESTS"), "set SGDE_SLOW_TESTS=1 for the full-bake budget builds")
    def test_full_budget_with_bake(self):
        for cls in ("skua", "albatross"):
            assets = _build(cls)
            self.assertLess(assets[0].mesh.n_faces, SHIP_BUDGET)
            c = assets[0].mesh.colors
            self.assertGreater(np.ptp(c[:, 0]), 0.3)       # AO varies
            self.assertGreater(c[:, 1].max(), 0.5)         # worn edges exist


if __name__ == "__main__":
    unittest.main()
