"""Colour science for SGDE: sRGB, linear RGB, OKLab and OKLCh, hex helpers, distances and warmth.

Every conversion is vectorised: it takes an array whose last axis holds the three channels (or a
plain triple) and returns a float64 array of the same shape. Conventions:
- sRGB and linear RGB are floats in 0..1 (hex strings are sRGB, "#rrggbb");
- OKLab is (L, a, b) with L in 0..1 and a, b roughly -0.4..0.4 (Bjorn Ottosson, 2020);
- OKLCh is (L, C, h) with the hue h in degrees, 0..360;
- distances (delta E) are Euclidean in OKLab. A delta E of about 0.02 is a just-noticeable
  difference; 0.1 is a clearly different colour.
"""
import math
import re

import numpy as np

_HEX_RE = re.compile(r"^#?([0-9a-fA-F]{6})$")

# Linear sRGB -> LMS -> OKLab (Ottosson's matrices).
_M1 = np.array([[0.4122214708, 0.5363325363, 0.0514459929],
                [0.2119034982, 0.6806995451, 0.1073969566],
                [0.0883024619, 0.2817188376, 0.6299787005]])
_M2 = np.array([[0.2104542553, 0.7936177850, -0.0040720468],
                [1.9779984951, -2.4285922050, 0.4505937099],
                [0.0259040371, 0.7827717662, -0.8086757660]])
# Exact inverses of the forward matrices (Ottosson's published inverses round-trip to ~1e-6).
_M2_INV = np.linalg.inv(_M2)
_M1_INV = np.linalg.inv(_M1)
# Linear sRGB (D65) <-> CIE XYZ.
_RGB_TO_XYZ = np.array([[0.4124564, 0.3575761, 0.1804375],
                        [0.2126729, 0.7151522, 0.0721750],
                        [0.0193339, 0.1191920, 0.9503041]])
_XYZ_TO_RGB = np.linalg.inv(_RGB_TO_XYZ)
# Relative luminance weights of linear sRGB.
LUMA = np.array([0.2126729, 0.7151522, 0.0721750])

# The warm axis in the OKLab a/b plane: hue 55 degrees, between red (about 29) and yellow (about
# 110). Its opposite, 235 degrees, is cyan-blue. Greens and magentas project near zero.
WARM_HUE_DEG = 55.0
# Below this OKLCh chroma a colour counts as neutral (grey) for warmth and hue statistics.
NEUTRAL_CHROMA = 0.03

# Hue names by OKLCh hue angle (degrees): each name covers the arc up to the next one.
HUE_NAMES = (
    (0.0, "magenta-red"), (15.0, "red"), (45.0, "orange"), (75.0, "amber"), (100.0, "yellow"),
    (120.0, "lime"), (135.0, "green"), (165.0, "teal"), (190.0, "cyan"), (225.0, "azure"),
    (250.0, "blue"), (285.0, "violet"), (320.0, "magenta"), (350.0, "magenta-red"),
)


def _arr(x):
    return np.asarray(x, dtype=np.float64)


def _mat3(x, matrix):
    """x @ matrix.T over the last axis, written out per channel: no BLAS call, so no thread
    pool (which stalls badly on a loaded machine) and bit-identical results everywhere."""
    x = _arr(x)
    return (x[..., 0, None] * matrix[:, 0] + x[..., 1, None] * matrix[:, 1] + x[..., 2, None] * matrix[:, 2])


# --------------------------------------------------------------------------------- transfer

def srgb_to_linear(rgb):
    """sRGB (0..1) to linear RGB, the IEC 61966-2-1 transfer function."""
    c = _arr(rgb)
    return np.where(c <= 0.04045, c / 12.92, ((np.maximum(c, 0.0) + 0.055) / 1.055) ** 2.4)


def linear_to_srgb(rgb):
    """Linear RGB to sRGB (0..1); values outside 0..1 are encoded, not clipped."""
    c = _arr(rgb)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(np.maximum(c, 0.0), 1.0 / 2.4) - 0.055)


# --------------------------------------------------------------------------------- OKLab / OKLCh

def linear_to_oklab(rgb):
    return _mat3(np.cbrt(_mat3(rgb, _M1)), _M2)


def oklab_to_linear(lab):
    return _mat3(_mat3(lab, _M2_INV) ** 3, _M1_INV)


def srgb_to_oklab(rgb):
    return linear_to_oklab(srgb_to_linear(rgb))


def oklab_to_srgb(lab):
    return linear_to_srgb(oklab_to_linear(lab))


def oklab_to_oklch(lab):
    lab = _arr(lab)
    chroma = np.hypot(lab[..., 1], lab[..., 2])
    hue = np.degrees(np.arctan2(lab[..., 2], lab[..., 1])) % 360.0
    return np.stack([lab[..., 0], chroma, hue], axis=-1)


def oklch_to_oklab(lch):
    lch = _arr(lch)
    h = np.radians(lch[..., 2])
    return np.stack([lch[..., 0], lch[..., 1] * np.cos(h), lch[..., 1] * np.sin(h)], axis=-1)


def srgb_to_oklch(rgb):
    return oklab_to_oklch(srgb_to_oklab(rgb))


def luminance(linear_rgb):
    """Relative luminance Y (0..1) of linear RGB."""
    x = _arr(linear_rgb)
    return x[..., 0] * LUMA[0] + x[..., 1] * LUMA[1] + x[..., 2] * LUMA[2]


def value_srgb(linear_rgb):
    """The grey level (sRGB 0..255) with the same luminance as a linear RGB colour."""
    return np.clip(linear_to_srgb(luminance(linear_rgb)), 0.0, 1.0) * 255.0


# --------------------------------------------------------------------------------- hex

def is_hex(text):
    """True for "#rrggbb" (the leading # is required)."""
    return isinstance(text, str) and text.startswith("#") and bool(_HEX_RE.match(text))


def hex_to_srgb(text):
    """'#rrggbb' -> sRGB float triple (numpy array). Raises ValueError for anything else."""
    match = _HEX_RE.match(text.strip()) if isinstance(text, str) else None
    if not match:
        raise ValueError(f"not a hex colour: {text!r}")
    digits = match.group(1)
    return np.array([int(digits[i:i + 2], 16) for i in (0, 2, 4)], dtype=np.float64) / 255.0


def srgb_to_hex(rgb):
    """sRGB float triple (clipped to 0..1) -> '#rrggbb'."""
    c = np.clip(_arr(rgb).reshape(3), 0.0, 1.0)
    return "#" + "".join(f"{int(round(v * 255.0)):02x}" for v in c)


def hex_to_linear(text):
    return srgb_to_linear(hex_to_srgb(text))


def linear_to_hex(rgb):
    return srgb_to_hex(linear_to_srgb(rgb))


def hex_to_oklab(text):
    return srgb_to_oklab(hex_to_srgb(text))


def oklab_to_hex(lab):
    return srgb_to_hex(oklab_to_srgb(lab))


# --------------------------------------------------------------------------------- distances

def delta_e(lab1, lab2):
    """Euclidean OKLab distance; broadcasts like numpy."""
    d = _arr(lab1) - _arr(lab2)
    return np.sqrt(np.sum(d * d, axis=-1))


def delta_e_matrix(labs1, labs2):
    """Pairwise OKLab distances: (N, 3) x (M, 3) -> (N, M)."""
    a = _arr(labs1).reshape(-1, 3)
    b = _arr(labs2).reshape(-1, 3)
    return delta_e(a[:, None, :], b[None, :, :])


def match_cost(lab, palette_labs, lightness_weight=1.0, chroma_penalty=0.0):
    """Matching cost from one colour to each palette entry: a weighted OKLab distance plus a
    chroma penalty.

    cost = sqrt((lightness_weight * dL)^2 + da^2 + db^2) + chroma_penalty * |C_entry - C_colour|

    A lightness weight below 1 forgives value differences (a painted reference is lit and
    shaded, a material family is an albedo); the chroma penalty keeps greys on grey entries and
    saturated colours on saturated ones.
    """
    lab = _arr(lab).reshape(3)
    pal = _arr(palette_labs).reshape(-1, 3)
    d = pal - lab
    dist = np.sqrt((lightness_weight * d[:, 0]) ** 2 + d[:, 1] ** 2 + d[:, 2] ** 2)
    chroma = np.hypot(pal[:, 1], pal[:, 2])
    return dist + chroma_penalty * np.abs(chroma - math.hypot(lab[1], lab[2]))


def nearest_palette_entry(color, palette, space="oklab", lightness_weight=1.0, chroma_penalty=0.0):
    """Index of the palette entry nearest to `color`, and its cost.

    `color` and `palette` are hex strings or triples in `space` ("oklab", "srgb" or "linear");
    hex strings are always read as sRGB. With the default weights the cost is plain OKLab delta E.
    """
    lab = _to_oklab(color, space)
    labs = np.array([_to_oklab(entry, space) for entry in palette])
    if len(labs) == 0:
        raise ValueError("empty palette")
    costs = match_cost(lab, labs, lightness_weight, chroma_penalty)
    index = int(np.argmin(costs))
    return index, float(costs[index])


def _to_oklab(color, space):
    if isinstance(color, str):
        return hex_to_oklab(color)
    if space == "oklab":
        return _arr(color)
    if space == "srgb":
        return srgb_to_oklab(color)
    if space == "linear":
        return linear_to_oklab(color)
    raise ValueError(f"unknown colour space {space!r}")


# --------------------------------------------------------------------------------- warmth & hue

def warmth(lab):
    """Signed warmth in OKLab units: the projection of (a, b) on the warm axis (hue 55 degrees).

    Positive is warm (reds, oranges, ambers), negative cool (cyans, blues); greys, greens and
    magentas sit near zero. Saturated colours reach about +-0.2.
    """
    lab = _arr(lab)
    angle = math.radians(WARM_HUE_DEG)
    return lab[..., 1] * math.cos(angle) + lab[..., 2] * math.sin(angle)


def temperature_class(lab, neutral_chroma=NEUTRAL_CHROMA, margin=0.01):
    """'warm', 'cool' or 'neutral' for one OKLab colour."""
    lab = _arr(lab)
    if math.hypot(lab[1], lab[2]) < neutral_chroma:
        return "neutral"
    w = float(warmth(lab))
    if w > margin:
        return "warm"
    if w < -margin:
        return "cool"
    return "neutral"


def hue_name(hue_deg):
    """A coarse English name for an OKLCh hue angle (degrees)."""
    h = float(hue_deg) % 360.0
    name = HUE_NAMES[0][1]
    for start, label in HUE_NAMES:
        if h >= start:
            name = label
    return name


def describe(lab):
    """A short description of an OKLab colour, e.g. 'dark muted amber' or 'light grey'."""
    lab = _arr(lab)
    L, C, h = oklab_to_oklch(lab)
    value = "very dark" if L < 0.3 else "dark" if L < 0.5 else "mid" if L < 0.7 else "light" if L < 0.87 else "very light"
    if C < NEUTRAL_CHROMA:
        return f"{value} grey"
    strength = "muted" if C < 0.07 else "rich" if C < 0.14 else "vivid"
    return f"{value} {strength} {hue_name(h)}"


# --------------------------------------------------------------------------------- colour temperature

def kelvin_to_linear(kelvin):
    """Linear sRGB colour of a black body at `kelvin` (1667..25000 K), normalised so max = 1.

    Uses the Kim et al. (2002) cubic spline approximation of the Planckian locus in CIE xy, then
    XYZ -> linear sRGB; out-of-gamut negatives are clipped to zero.
    """
    t = float(np.clip(kelvin, 1667.0, 25000.0))
    if t <= 4000.0:
        x = -0.2661239e9 / t ** 3 - 0.2343589e6 / t ** 2 + 0.8776956e3 / t + 0.179910
    else:
        x = -3.0258469e9 / t ** 3 + 2.1070379e6 / t ** 2 + 0.2226347e3 / t + 0.240390
    if t <= 2222.0:
        y = -1.1063814 * x ** 3 - 1.34811020 * x ** 2 + 2.18555832 * x - 0.20219683
    elif t <= 4000.0:
        y = -0.9549476 * x ** 3 - 1.37418593 * x ** 2 + 2.09137015 * x - 0.16748867
    else:
        y = 3.0817580 * x ** 3 - 5.87338670 * x ** 2 + 3.75112997 * x - 0.37001483
    xyz = np.array([x / y, 1.0, (1.0 - x - y) / y])
    rgb = np.maximum(_XYZ_TO_RGB @ xyz, 0.0)
    return rgb / rgb.max()


def kelvin_to_hex(kelvin):
    return linear_to_hex(kelvin_to_linear(kelvin))


def cct_from_linear(rgb):
    """Correlated colour temperature (K) of a linear sRGB colour, by McCamy's formula.

    Meaningful for near-white light colours (about 2000..12000 K); returns nan for black.
    """
    xyz = _mat3(rgb, _RGB_TO_XYZ)
    total = np.sum(xyz, axis=-1)
    with np.errstate(divide="ignore", invalid="ignore"):
        x = xyz[..., 0] / total
        y = xyz[..., 1] / total
        n = (x - 0.3320) / (0.1858 - y)
    return 449.0 * n ** 3 + 3525.0 * n ** 2 + 6823.3 * n + 5520.33


def cct_from_hex(text):
    return float(cct_from_linear(hex_to_linear(text)))
