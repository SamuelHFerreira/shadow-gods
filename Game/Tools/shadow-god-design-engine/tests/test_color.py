"""Colour conversions, hex helpers, distances and warmth (sgde.color)."""
import unittest

import numpy as np

from sgde import color


class ConversionTests(unittest.TestCase):
    def setUp(self):
        self.rgb = np.random.default_rng(3).random((500, 3))

    def test_srgb_linear_round_trip(self):
        back = color.linear_to_srgb(color.srgb_to_linear(self.rgb))
        np.testing.assert_allclose(back, self.rgb, atol=1e-9)

    def test_oklab_round_trip(self):
        lab = color.srgb_to_oklab(self.rgb)
        np.testing.assert_allclose(color.oklab_to_srgb(lab), self.rgb, atol=1e-6)

    def test_oklch_round_trip(self):
        lab = color.srgb_to_oklab(self.rgb)
        np.testing.assert_allclose(color.oklch_to_oklab(color.oklab_to_oklch(lab)), lab, atol=1e-9)

    def test_shapes_are_preserved(self):
        image = self.rgb.reshape(10, 50, 3)
        self.assertEqual(color.srgb_to_oklab(image).shape, (10, 50, 3))
        self.assertEqual(color.srgb_to_oklab([0.5, 0.5, 0.5]).shape, (3,))

    def test_reference_points(self):
        np.testing.assert_allclose(color.srgb_to_oklab([1.0, 1.0, 1.0]), [1.0, 0.0, 0.0], atol=1e-6)
        np.testing.assert_allclose(color.srgb_to_oklab([0.0, 0.0, 0.0]), [0.0, 0.0, 0.0], atol=1e-9)
        # Ottosson's published value for sRGB red.
        np.testing.assert_allclose(color.srgb_to_oklab([1.0, 0.0, 0.0]), [0.62796, 0.22486, 0.12585], atol=1e-4)
        self.assertAlmostEqual(float(color.srgb_to_linear(0.5)), 0.21404, places=4)


class HexTests(unittest.TestCase):
    def test_round_trip(self):
        for text in ("#000000", "#ffffff", "#7a1e1a", "#3fe0c8"):
            self.assertEqual(color.srgb_to_hex(color.hex_to_srgb(text)), text)
            self.assertEqual(color.linear_to_hex(color.hex_to_linear(text)), text)
            self.assertEqual(color.oklab_to_hex(color.hex_to_oklab(text)), text)

    def test_validation(self):
        self.assertTrue(color.is_hex("#A0b1C2"))
        for bad in ("a0b1c2", "#abc", "#gg0000", "", None, 12):
            self.assertFalse(color.is_hex(bad))
        with self.assertRaises(ValueError):
            color.hex_to_srgb("#12345")


class DistanceTests(unittest.TestCase):
    def test_delta_e(self):
        a, b = color.hex_to_oklab("#7a1e1a"), color.hex_to_oklab("#2a3654")
        self.assertAlmostEqual(float(color.delta_e(a, a)), 0.0)
        self.assertAlmostEqual(float(color.delta_e(a, b)), float(color.delta_e(b, a)))
        self.assertGreater(float(color.delta_e(a, b)), 0.1)
        self.assertEqual(color.delta_e_matrix([a, b], [a, b, a]).shape, (2, 3))

    def test_nearest_palette_entry(self):
        palette = ["#000000", "#ffffff", "#c02020", "#2040c0"]
        self.assertEqual(color.nearest_palette_entry("#b03030", palette)[0], 2)
        self.assertEqual(color.nearest_palette_entry("#f0f0f0", palette)[0], 1)
        self.assertEqual(color.nearest_palette_entry([0.1, 0.2, 0.8], palette, space="srgb")[0], 3)

    def test_chroma_penalty_prefers_matching_chroma(self):
        # A mid grey between a slightly lighter grey and a vivid colour of the same lightness.
        grey = color.hex_to_oklab("#777777")
        palette = np.array([color.hex_to_oklab("#8a8a8a"), color.oklch_to_oklab([float(grey[0]), 0.12, 30.0])])
        self.assertEqual(int(np.argmin(color.match_cost(grey, palette, 1.0, 0.5))), 0)


class WarmthTests(unittest.TestCase):
    def test_warm_and_cool(self):
        self.assertGreater(float(color.warmth(color.hex_to_oklab("#ff8000"))), 0.1)
        self.assertLess(float(color.warmth(color.hex_to_oklab("#2040c0"))), -0.1)
        self.assertEqual(color.temperature_class(color.hex_to_oklab("#808080")), "neutral")
        self.assertEqual(color.temperature_class(color.hex_to_oklab("#c06020")), "warm")
        self.assertEqual(color.temperature_class(color.hex_to_oklab("#3060a0")), "cool")

    def test_hue_names(self):
        self.assertEqual(color.hue_name(color.srgb_to_oklch([1.0, 0.0, 0.0])[2]), "red")
        self.assertEqual(color.hue_name(color.srgb_to_oklch([0.0, 0.0, 1.0])[2]), "blue")
        self.assertIn("grey", color.describe(color.hex_to_oklab("#505050")))

    def test_kelvin(self):
        for kelvin in (2000, 2700, 4000, 5500, 6500, 9000):
            estimate = float(color.cct_from_linear(color.kelvin_to_linear(kelvin)))
            self.assertLess(abs(estimate - kelvin) / kelvin, 0.03, kelvin)
        warm, cool = color.kelvin_to_linear(2000), color.kelvin_to_linear(10000)
        self.assertGreater(warm[0], warm[2])
        self.assertGreater(cool[2], cool[0])


if __name__ == "__main__":
    unittest.main()
