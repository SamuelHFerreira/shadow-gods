"""Reference analysis on synthetic images: k-means, silhouettes, the index and propose."""
import json
import tempfile
import unittest
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

from sgde import reference


def gradient_background(width, height, top=(150, 185, 220), bottom=(215, 205, 190)):
    t = np.linspace(0.0, 1.0, height)[:, None, None]
    image = (1.0 - t) * np.array(top, dtype=np.float64) + t * np.array(bottom, dtype=np.float64)
    return Image.fromarray(np.repeat(image, width, axis=1).astype(np.uint8))


def ellipse_image(path, width=400, height=300, half_w=120, half_h=60, fill=(110, 30, 25)):
    image = gradient_background(width, height)
    draw = ImageDraw.Draw(image)
    cx, cy = width // 2, height // 2
    draw.ellipse([cx - half_w, cy - half_h, cx + half_w, cy + half_h], fill=fill)
    image.save(path)
    return path


def airship_image(path):
    """An envelope ellipse over a smaller hull ellipse, with a clear gap, on a gradient sky."""
    image = gradient_background(600, 340)
    draw = ImageDraw.Draw(image)
    draw.ellipse([60, 40, 540, 160], fill=(200, 185, 150))     # envelope: 480 x 120
    draw.ellipse([150, 195, 450, 265], fill=(70, 50, 35))      # hull: 300 x 70, gap 35
    image.save(path)
    return path


class KMeansTests(unittest.TestCase):
    def test_deterministic(self):
        points = np.random.default_rng(1).normal(size=(3000, 3))
        a = reference.kmeans(points, 6)
        b = reference.kmeans(points.copy(), 6)
        np.testing.assert_array_equal(a[0], b[0])
        np.testing.assert_array_equal(a[1], b[1])
        self.assertAlmostEqual(float(a[2].sum()), 1.0)

    def test_finds_separated_clusters(self):
        rng = np.random.default_rng(2)
        centres = np.array([[0.2, 0.0, 0.0], [0.5, 0.1, 0.05], [0.8, -0.05, 0.1]])
        points = np.concatenate([c + rng.normal(scale=0.005, size=(400, 3)) for c in centres])
        found, _, shares = reference.kmeans(points, 3)
        for c in centres:
            self.assertLess(float(np.min(np.linalg.norm(found - c, axis=1))), 0.01)
        np.testing.assert_allclose(sorted(shares), [1 / 3] * 3, atol=1e-6)

    def test_palette_is_deterministic_and_sized(self):
        rng = np.random.default_rng(4)
        labs = np.concatenate([np.array(c) + rng.normal(scale=0.01, size=(2000, 3)) for c in
                               ([0.3, 0.05, 0.02], [0.5, -0.04, 0.08], [0.7, 0.0, -0.06], [0.85, 0.02, 0.02],
                                [0.2, 0.0, 0.0], [0.6, 0.1, 0.1], [0.4, -0.1, -0.02], [0.9, 0.0, 0.0])])
        first, second = reference.palette_of(labs), reference.palette_of(labs)
        self.assertEqual(first, second)
        self.assertTrue(reference.PALETTE_MIN <= len(first) <= reference.PALETTE_MAX)
        self.assertAlmostEqual(sum(s["share"] for s in first), 1.0, places=3)


class SilhouetteTests(unittest.TestCase):
    def test_ellipse_on_gradient(self):
        with tempfile.TemporaryDirectory() as folder:
            path = ellipse_image(Path(folder) / "ellipse.png")
            analysis = reference.analyse_file(path)
        sil = analysis["silhouette"]
        self.assertEqual(sil["subject_blobs"], 1)
        self.assertAlmostEqual(sil["height_over_width"], 0.5, delta=0.04)
        self.assertLess(abs(sil["main_axis_deg"]), 5.0)
        self.assertGreater(sil["confidence"], 0.6)
        # The width profile along the main axis of an ellipse is sqrt(1 - (2t - 1)^2).
        n = len(sil["axis_profile"])
        t = (np.arange(n) + 0.5) / n
        expected = np.sqrt(np.clip(1.0 - (2.0 * t - 1.0) ** 2, 0.0, 1.0))
        self.assertLess(float(np.mean(np.abs(np.array(sil["axis_profile"]) - expected))), 0.06)
        self.assertAlmostEqual(sil["centroid"][0], 0.5, delta=0.03)
        self.assertAlmostEqual(sil["upper_mass_share"], 0.5, delta=0.03)

    def test_upright_ellipse_profile(self):
        with tempfile.TemporaryDirectory() as folder:
            path = ellipse_image(Path(folder) / "tall.png", width=300, height=400, half_w=50, half_h=150)
            sil = reference.analyse_file(path)["silhouette"]
        self.assertAlmostEqual(sil["height_over_width"], 3.0, delta=0.2)
        self.assertGreater(abs(sil["main_axis_deg"]), 85.0)
        n = len(sil["row_profile"])
        t = (np.arange(n) + 0.5) / n
        expected = np.sqrt(np.clip(1.0 - (2.0 * t - 1.0) ** 2, 0.0, 1.0))
        self.assertLess(float(np.mean(np.abs(np.array(sil["row_profile"]) - expected))), 0.06)

    def test_alpha_channel_is_the_mask(self):
        with tempfile.TemporaryDirectory() as folder:
            image = Image.new("RGBA", (200, 200), (0, 0, 0, 0))
            ImageDraw.Draw(image).rectangle([50, 20, 150, 180], fill=(90, 90, 90, 255))
            image.save(Path(folder) / "cutout.png")
            sil = reference.analyse_file(Path(folder) / "cutout.png")["silhouette"]
        self.assertEqual(sil["method"], "alpha")
        self.assertAlmostEqual(sil["height_over_width"], 161 / 101, delta=0.05)


class IndexTests(unittest.TestCase):
    def test_odd_names_cache_and_unreadable_files(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder) / "images"
            (root / "Ships" / "Ariship" / "Nova pasta").mkdir(parents=True)
            (root / "Personagens").mkdir()
            ellipse_image(root / "Ships" / "Ariship" / "Nova pasta" / "Cópia (2) de navio.jpeg")
            ellipse_image(root / "Personagens" / "herói (1).PNG", fill=(20, 60, 140))
            frames = [gradient_background(120, 90), gradient_background(120, 90, top=(10, 10, 10))]
            frames[0].save(root / "anim.gif", save_all=True, append_images=frames[1:])
            (root / "broken.jpg").write_bytes(b"not an image at all")
            (root / "Atalho.lnk").write_bytes(b"shortcut")
            out = Path(folder) / "out"
            index = reference.build_index(root, jobs=1, out_dir=out, log=lambda *_: None)
            self.assertEqual(index["count"], 3)
            reasons = {s["path"]: s["reason"] for s in index["skipped"]}
            self.assertIn("broken.jpg", reasons)
            self.assertEqual(reasons["Atalho.lnk"], "not an image")
            ship = next(e for e in index["images"] if "navio" in e["path"])
            self.assertIn("airship", ship["tags"])
            self.assertNotIn("nova_pasta", ship["tags"])
            again = reference.build_index(root, jobs=1, out_dir=out, log=lambda *_: None)
            self.assertEqual(again["timing"]["analysed"], 0)
            stored = json.loads((out / "index.json").read_text(encoding="utf-8"))
            self.assertEqual(stored["count"], 3)
            self.assertEqual(len(reference.select(stored, "airship")), 1)
            self.assertEqual(len(reference.select(stored, "Ships/Ariship")), 1)
            board = reference.render_board(stored["images"], stored["root"], "test", out / "board.png")
            self.assertTrue(board.exists())
            self.assertIn("| Folder |", reference.stats_markdown(stored))

    def test_folder_tags(self):
        tags = reference.folder_tags("Personagens/Personagens Femininos/a.jpg")
        self.assertIn("character", tags)
        self.assertIn("female", tags)
        self.assertEqual(reference.folder_tags("loose.jpg"), [])
        self.assertIn("snow", reference.folder_tags("Cenarios/Neve & Gelo/x.jpg"))


class ProposeTests(unittest.TestCase):
    def test_airship_envelope_over_hull(self):
        with tempfile.TemporaryDirectory() as folder:
            path = airship_image(Path(folder) / "airship.png")
            spec, mask, _ = reference.propose(str(path), "airship", region="galeport", root=folder)
        measured = spec["params"]["_measured"]
        self.assertEqual(spec["kind"], "airship")
        self.assertTrue(spec["params"]["envelope_on_top"])
        self.assertIn("split", spec["notes"])
        self.assertEqual(measured["envelope_to_hull_length"]["source"], "measured")
        self.assertAlmostEqual(measured["envelope_to_hull_length"]["measured"], 480 / 300, delta=0.12)
        self.assertAlmostEqual(measured["envelope_fineness"]["measured"], 480 / 120, delta=0.4)
        self.assertAlmostEqual(measured["gap_to_envelope_diameter"]["measured"], 35 / 120, delta=0.08)
        self.assertAlmostEqual(measured["hull_height_to_length"]["measured"], 70 / 300, delta=0.04)
        for key in ("kind", "name", "kit", "seed", "params", "palette_roles", "inspired_by", "notes"):
            self.assertIn(key, spec)
        self.assertEqual(set(spec["palette_roles"]), {"primary", "secondary", "accent", "metal", "glow", "shadow"})
        hull, envelope = spec["params"]["hull"], spec["params"]["envelope"]
        self.assertGreater(envelope["length"], hull["length"])
        self.assertTrue(set(spec["name"]) <= set("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_"))

    def test_single_mass_falls_back_to_defaults(self):
        with tempfile.TemporaryDirectory() as folder:
            path = ellipse_image(Path(folder) / "blob.png")
            spec, _, _ = reference.propose(str(path), "airship", region="galeport", root=folder)
        self.assertEqual(spec["params"]["_measured"]["envelope_to_hull_length"]["source"], "default")

    def test_prop_taper(self):
        with tempfile.TemporaryDirectory() as folder:
            image = gradient_background(300, 400)
            ImageDraw.Draw(image).polygon([(150, 40), (220, 360), (80, 360)], fill=(60, 45, 30))   # a cone
            image.save(Path(folder) / "cone.png")
            spec, _, _ = reference.propose(str(Path(folder) / "cone.png"), "prop", region="millhaven", root=folder)
        params = spec["params"]
        self.assertLess(params["taper"], 0.5)
        self.assertLess(params["top_heaviness"], 0.4)
        self.assertAlmostEqual(params["height_over_width"], 320 / 140, delta=0.25)


if __name__ == "__main__":
    unittest.main()
