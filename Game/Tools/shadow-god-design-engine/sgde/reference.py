"""Reference analysis: measure the local reference images and turn one into a draft design spec.

The reference images (.sources/images, gitignored) are third-party art. This module only
*measures* them - palettes, value key, saturation, contrast and a rough subject silhouette - and
writes those measurements, contact sheets and draft specs under design_dir()/references, outside
the repository. It never copies their pixels into game assets or textures and never traces their
shapes: a draft spec carries a handful of ratios and blueprint material-family names, nothing
else. Board thumbnails are for local human review only.

Commands (see register()):
  sgde refs index [--root DIR] [--jobs N]     analyse every image (cached by file hash) -> index.json
  sgde refs show <image> [--json] [--mask PNG] [--max-side N]
                                              print one image's analysis (and write its subject mask)
  sgde refs board <folder|tag> [--out PNG]    contact sheet with palettes, value bars and aggregate palette
  sgde refs stats [--depth N] [--out MD]      per-folder aggregate value key, saturation and palette
  sgde refs propose --kind K <image> [--region R] [--out spec.json] [--preview] [--json] [--max-side N]
                                              draft spec from one reference (see "propose" below)

Every analysis is deterministic: k-means uses a fixed seed and the pixel sample is drawn from a
fixed random stream, so the same file always gives the same numbers.

Measurement units (all in the image's own frame, after downscaling to at most 512 px):
- lightness is OKLab L (0 black .. 1 white). L 0.30 is about sRGB grey 42, L 0.85 about grey 210;
- chroma is OKLCh C (0 grey .. about 0.32 for the most vivid sRGB colours);
- hue is the OKLCh angle in degrees (red about 29, orange 55, yellow 110, green 142, cyan 195,
  blue 264, violet 295, magenta 328);
- shapes are measured on the subject mask; ratios are of pixel lengths, profiles are normalised
  so their maximum is 1.
"""
import hashlib
import json
import math
import os
import re
import sys
import time
import unicodedata
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

from sgde import color, paths

# Bump when the analysis changes: cached results of an older version are recomputed.
ANALYSIS_VERSION = 4
INDEX_FORMAT = 1
MAX_SIDE = 512
IMAGE_EXTENSIONS = {".jpg", ".jpeg", ".png", ".gif", ".bmp", ".webp", ".tif", ".tiff"}
KMEANS_SEED = 20240611
SAMPLE_PIXELS = 12000
# The silhouette is estimated on a smaller copy (its measurements are ratios).
SILHOUETTE_SIDE = 320
PALETTE_MAX = 8
PALETTE_MIN = 6
# Palette entries closer than this (OKLab delta E) merge, down to PALETTE_MIN entries.
PALETTE_MERGE_DE = 0.04
NEAR_BLACK_L = 0.30
NEAR_WHITE_L = 0.85
VALUE_BINS = 16
HUE_BINS = 12
PROFILE_SAMPLES = 32
# The silhouette never accepts a subject/background separation weaker than this delta E.
MIN_SEPARATION_DE = 0.045

# Folder names (accent-folded, lower case) -> English tags. Unknown folders keep their own tag.
FOLDER_TAGS = {
    "personagens": ["character"], "personagens_femininos": ["character", "female"],
    "personagens_masculino": ["character", "male"], "personagens_variados": ["character"],
    "personagens_do_atlanticas_on": ["character"], "guild_wars_2": ["character"],
    "armaduras": ["armor", "prop"], "armas": ["weapon", "prop"], "aliados": ["ally", "character"],
    "acessorios": ["accessory", "prop"], "pistols": ["pistol", "weapon", "prop"],
    "inimigos": ["enemy", "creature"], "undead": ["undead", "creature"],
    "cenarios": ["scenery", "environment"], "cidade": ["city", "environment"],
    "interiores": ["interior", "environment"], "misticos": ["mystic"], "fortes": ["fort", "environment"],
    "sombrio": ["dark"], "sombrios": ["dark"], "cidades": ["city"], "castelos_torres": ["castle", "tower", "environment"],
    "steam": ["steampunk"], "golens": ["golem", "construct", "creature"], "golens2": ["golem", "construct", "creature"],
    "mecanus": ["mecanus", "construct"], "modrons": ["modron", "construct", "creature"],
    "portais": ["portal", "environment"], "ships": ["ship"], "ariship": ["airship"], "navios": ["sailing_ship"],
    "mapas": ["map"], "eventos": ["event"], "emissario": ["emissary", "character"], "tensos": ["tense"],
    "floresta": ["forest", "environment"], "neve_gelo": ["snow", "ice", "environment"],
    "deserto": ["desert", "environment"], "mistico": ["mystic", "environment"], "montanha": ["mountain", "environment"],
    "aguatico": ["aquatic", "environment"], "pantanos": ["swamp", "environment"], "aleatorios": ["environment"],
    "quimeras_animais": ["chimera", "animal", "creature"], "demonios": ["demon", "creature"],
    "colossos_gigantes": ["colossus", "giant", "creature"], "serpentes_wormer_largatos": ["serpent", "lizard", "creature"],
    "insetos": ["insect", "creature"], "humanoides_normais": ["humanoid", "character"], "elementais": ["elemental", "creature"],
    "plantas": ["plant", "creature"], "ratos": ["rat", "creature"], "besta": ["beast", "creature"],
    "estranhos": ["strange", "creature"], "dragao": ["dragon", "creature"], "monstros": ["monster", "creature"],
    "gblinoides": ["goblinoid", "creature"],
}
# Folder names that say nothing ("new folder").
GENERIC_FOLDER = re.compile(r"^(nova_pasta(_\d+)?|new_folder(_\d+)?|imagens.*)$")

# Kinds a draft spec can be, and the tag that suggests each by default.
KINDS = ("npc", "prop", "airship", "env_piece")
ROLES = ("primary", "secondary", "accent", "metal", "glow")


def warn(message):
    print(f"warning: {message}", file=sys.stderr)


# =============================================================================== small helpers

def slug(text):
    """ASCII, lower case, words joined by underscores ("Neve & Gelo" -> "neve_gelo")."""
    folded = unicodedata.normalize("NFKD", text).encode("ascii", "ignore").decode("ascii")
    return re.sub(r"[^a-z0-9]+", "_", folded.lower()).strip("_")


def folder_tags(relative_path):
    """Tags from the folder part of a path relative to the reference root."""
    tags = []
    for part in Path(relative_path).parts[:-1]:
        token = slug(part)
        if not token or GENERIC_FOLDER.match(token):
            continue
        for tag in [token] + FOLDER_TAGS.get(token, []):
            if tag not in tags:
                tags.append(tag)
    return tags


def file_hash(path):
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def _round(value, digits=4):
    if isinstance(value, (list, tuple, np.ndarray)):
        return [_round(v, digits) for v in value]
    if isinstance(value, (np.integer,)):
        return int(value)
    if value is None:
        return None
    return round(float(value), digits)


def write_json(path, data):
    """Write JSON atomically (a temporary file, then a rename)."""
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_name(path.name + ".tmp")
    with open(temporary, "w", encoding="utf-8") as handle:
        json.dump(data, handle, indent=1, ensure_ascii=False)
        handle.write("\n")
    os.replace(temporary, path)


def references_dir():
    return paths.design_dir() / "references"


# =============================================================================== loading

def load_image(path, max_side=MAX_SIDE):
    """Read an image as sRGB floats (H, W, 3), at most max_side pixels on its long side.

    Returns (rgb, alpha, original_size): alpha is an (H, W) float array when the file has a
    transparency channel that is actually used (some pixels transparent, some opaque), else None.
    GIFs give their first frame. Raises OSError / ValueError for unreadable files.
    """
    with Image.open(path) as image:
        original_size = image.size
        if image.format == "JPEG":
            image.draft("RGB", (max_side, max_side))
        has_alpha = image.mode in ("RGBA", "LA", "PA") or (image.mode == "P" and "transparency" in image.info)
        if image.mode in ("I;16", "I;16B", "I;16L", "I"):
            image = image.point(lambda v: v * (1.0 / 256.0)).convert("L")
        image = image.convert("RGBA" if has_alpha else "RGB")
        if max(image.size) > max_side:
            scale = max_side / max(image.size)
            size = (max(1, round(image.width * scale)), max(1, round(image.height * scale)))
            image = image.resize(size, Image.BILINEAR, reducing_gap=2.0)
        data = np.asarray(image, dtype=np.float32) / 255.0
    alpha = None
    if has_alpha:
        alpha = data[..., 3]
        transparent = float(np.mean(alpha < 0.5))
        if not 0.01 < transparent < 0.98:
            alpha = None
    return np.ascontiguousarray(data[..., :3]), alpha, original_size


def check_image_size(path, max_side):
    """(width, height) of an image; ValueError when either side is above max_side pixels.

    Pillow reads only the header here, so an oversized file (or a decompression bomb) is refused
    before its pixels are decoded; the analysis then decodes it and checks the data itself.
    """
    with Image.open(path) as image:
        width, height = image.size
    if max_side and max(width, height) > max_side:
        raise ValueError(f"image is {width}x{height} px, above the {max_side} px limit")
    return width, height


def write_mask(mask, out_path):
    """The subject mask as a black-and-white PNG (white = subject). Derived data: no pixels of
    the reference itself."""
    out_path = Path(out_path)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(np.asarray(mask, dtype=bool).astype(np.uint8) * 255).save(out_path)
    return out_path


# =============================================================================== k-means

def kmeans(points, k, weights=None, seed=KMEANS_SEED, max_iter=60, tol=1e-6):
    """Weighted k-means with k-means++ seeding from a fixed random stream.

    Returns (centres (k', d), labels (n,), shares (k',)) with k' <= k (fewer when there are fewer
    distinct points). Deterministic for the same input order, weights and seed.
    """
    points = np.asarray(points, dtype=np.float64)
    n = len(points)
    w = np.ones(n) if weights is None else np.asarray(weights, dtype=np.float64)
    if n == 0:
        return np.zeros((0, points.shape[1] if points.ndim == 2 else 3)), np.zeros(0, int), np.zeros(0)
    rng = np.random.default_rng(seed)
    total = w.sum()
    first = rng.choice(n, p=w / total) if total > 0 else 0
    centres = [points[first]]
    d2 = np.sum((points - points[first]) ** 2, axis=1)
    for _ in range(1, k):
        probability = w * d2
        mass = probability.sum()
        if mass <= 1e-12:
            break
        pick = rng.choice(n, p=probability / mass)
        centres.append(points[pick])
        d2 = np.minimum(d2, np.sum((points - points[pick]) ** 2, axis=1))
    centres = np.array(centres)
    labels = np.zeros(n, dtype=int)

    def squared_distances(c):
        # Written out per dimension rather than as a matrix product: no BLAS thread pool.
        return np.sum((points[:, None, :] - c[None, :, :]) ** 2, axis=2)

    for _ in range(max_iter):
        distances = squared_distances(centres)
        labels = np.argmin(distances, axis=1)
        counts = np.bincount(labels, weights=w, minlength=len(centres))
        updated = centres.copy()
        for axis in range(points.shape[1]):
            sums = np.bincount(labels, weights=w * points[:, axis], minlength=len(centres))
            nonempty = counts > 0
            updated[nonempty, axis] = sums[nonempty] / counts[nonempty]
        shift = float(np.max(np.abs(updated - centres)))
        centres = updated
        if shift < tol:
            break
    labels = np.argmin(squared_distances(centres), axis=1)
    shares = np.bincount(labels, weights=w, minlength=len(centres)) / max(total, 1e-12)
    keep = shares > 0
    remap = np.cumsum(keep) - 1
    return centres[keep], remap[labels], shares[keep]


def _merge_palette(centres, shares, min_count, merge_de):
    """Merge the closest pair of entries while it is closer than merge_de and more than
    min_count entries remain (weighted by share). Returns lists sorted by share, largest first."""
    centres = [np.asarray(c, dtype=np.float64) for c in centres]
    shares = [float(s) for s in shares]
    while len(centres) > min_count:
        best, pair = None, None
        for i in range(len(centres)):
            for j in range(i + 1, len(centres)):
                d = float(color.delta_e(centres[i], centres[j]))
                if best is None or d < best:
                    best, pair = d, (i, j)
        if best is None or best >= merge_de:
            break
        i, j = pair
        total = shares[i] + shares[j]
        centres[i] = (centres[i] * shares[i] + centres[j] * shares[j]) / max(total, 1e-12)
        shares[i] = total
        del centres[j], shares[j]
    order = np.argsort(-np.array(shares), kind="stable")
    return [centres[i] for i in order], [shares[i] for i in order]


def palette_of(labs, weights=None, k=PALETTE_MAX, min_count=PALETTE_MIN, merge_de=PALETTE_MERGE_DE,
               sample=SAMPLE_PIXELS, seed=KMEANS_SEED):
    """A 6-8 colour palette (OKLab k-means) of an (N, 3) array of OKLab pixels.

    Returns [{"hex", "lab", "share"}] sorted by share. A fixed-seed sample of at most `sample`
    pixels keeps it fast and deterministic.
    """
    labs = np.asarray(labs, dtype=np.float64).reshape(-1, 3)
    if len(labs) == 0:
        return []
    w = None if weights is None else np.asarray(weights, dtype=np.float64).reshape(-1)
    if len(labs) > sample:
        rng = np.random.default_rng(seed + 1)
        pick = np.sort(rng.choice(len(labs), size=sample, replace=False))
        labs = labs[pick]
        w = None if w is None else w[pick]
    centres, _, shares = kmeans(labs, k, w, seed=seed, max_iter=40, tol=1e-4)
    centres, shares = _merge_palette(centres, shares, min_count, merge_de)
    return [{"hex": color.oklab_to_hex(c), "lab": _round(c), "share": _round(s)} for c, s in zip(centres, shares)]


# =============================================================================== silhouette

def _otsu(values, bins=256):
    """Otsu's threshold of a 1-D sample, and its separability (between-class / total variance)."""
    values = np.asarray(values, dtype=np.float64)
    lo, hi = float(values.min()), float(np.percentile(values, 99.7))
    if hi <= lo + 1e-9:
        return lo, 0.0
    hist, edges = np.histogram(np.clip(values, lo, hi), bins=bins, range=(lo, hi))
    p = hist.astype(np.float64) / hist.sum()
    centres = 0.5 * (edges[:-1] + edges[1:])
    omega = np.cumsum(p)
    mu = np.cumsum(p * centres)
    mu_total = mu[-1]
    with np.errstate(divide="ignore", invalid="ignore"):
        between = (mu_total * omega - mu) ** 2 / (omega * (1.0 - omega))
    between = np.nan_to_num(between)
    index = int(np.argmax(between))
    total_variance = float(np.sum(p * (centres - mu_total) ** 2))
    separability = float(between[index] / total_variance) if total_variance > 0 else 0.0
    return float(edges[index + 1]), separability


def _disk(radius):
    r = max(1, int(round(radius)))
    y, x = np.ogrid[-r:r + 1, -r:r + 1]
    return x * x + y * y <= r * r


def _components(mask, min_area):
    labels, count = ndimage.label(mask, structure=np.ones((3, 3), dtype=bool))
    if count == 0:
        return labels, []
    areas = ndimage.sum(mask, labels, index=np.arange(1, count + 1))
    slices = ndimage.find_objects(labels)
    comps = []
    for index, (area, box) in enumerate(zip(areas, slices), start=1):
        if area >= min_area:
            comps.append({"label": index, "area": float(area), "y0": box[0].start, "y1": box[0].stop,
                          "x0": box[1].start, "x1": box[1].stop})
    comps.sort(key=lambda c: -c["area"])
    return labels, comps


def _belongs_to_subject(comp, main):
    """A secondary blob stays with the main one when it is big enough and stacked with it
    (overlapping columns, e.g. a hull under its envelope) or beside it (overlapping rows)."""
    if comp["area"] < 0.04 * main["area"]:
        return False
    main_w, main_h = main["x1"] - main["x0"], main["y1"] - main["y0"]
    comp_w, comp_h = comp["x1"] - comp["x0"], comp["y1"] - comp["y0"]
    overlap_x = min(comp["x1"], main["x1"]) - max(comp["x0"], main["x0"])
    overlap_y = min(comp["y1"], main["y1"]) - max(comp["y0"], main["y0"])
    gap_x = max(0, max(comp["x0"], main["x0"]) - min(comp["x1"], main["x1"]))
    gap_y = max(0, max(comp["y0"], main["y0"]) - min(comp["y1"], main["y1"]))
    stacked = overlap_x >= 0.5 * comp_w and gap_y <= 0.6 * main_h
    beside = overlap_y >= 0.5 * comp_h and gap_x <= 0.3 * main_w
    return stacked or beside


def _ring(h, w, inset, band):
    """Boolean mask of a rectangular ring `band` pixels wide, `inset` pixels inside the frame."""
    ring = np.zeros((h, w), dtype=bool)
    ring[inset:h - inset, inset:w - inset] = True
    inner = inset + band
    if inner < h - inner and inner < w - inner:
        ring[inner:h - inner, inner:w - inner] = False
    return ring


def _coons_background(smooth, inset, band):
    """A smooth background estimate from the four sides of a ring: each side's colour profile
    (per-column or per-row median across the band, then a wide median filter that ignores the
    subject crossing the frame) blended inward as a bilinear Coons patch. It reproduces
    gradients, vignettes and sky-to-ground transitions that vary smoothly between the edges."""
    h, w = smooth.shape[:2]
    a, b = inset, inset + band
    region = smooth[a:h - a, a:w - a]
    sides = {"top": np.median(region[: b - a], axis=0), "bottom": np.median(region[-(b - a):], axis=0),
             "left": np.median(region[:, : b - a], axis=1), "right": np.median(region[:, -(b - a):], axis=1)}
    for key, profile in sides.items():
        size = max(3, int(round(0.25 * len(profile))) | 1)
        profile = ndimage.median_filter(profile, size=(size, 1), mode="nearest")
        sides[key] = ndimage.gaussian_filter1d(profile, sigma=size / 4.0, axis=0, mode="nearest")
    rh, rw = region.shape[:2]
    u = np.linspace(0.0, 1.0, rw)[None, :, None]
    v = np.linspace(0.0, 1.0, rh)[:, None, None]
    top, bottom, left, right = sides["top"], sides["bottom"], sides["left"], sides["right"]
    c00, c10 = 0.5 * (top[0] + left[0]), 0.5 * (top[-1] + right[0])
    c01, c11 = 0.5 * (bottom[0] + left[-1]), 0.5 * (bottom[-1] + right[-1])
    patch = ((1 - v) * top[None] + v * bottom[None] + (1 - u) * left[:, None] + u * right[:, None]
             - ((1 - u) * (1 - v) * c00 + u * (1 - v) * c10 + (1 - u) * v * c01 + u * v * c11))
    distance = np.zeros((h, w))
    distance[a:h - a, a:w - a] = np.linalg.norm(region - patch, axis=-1)
    return distance


def _cluster_distance(smooth, ring):
    """Distance to the nearest of up to four k-means colours of the ring (patterned or two-tone
    backdrops). Colours covering under 8% of the ring are dropped: they are usually the subject
    crossing the frame."""
    pixels = smooth[ring]
    centres, _, shares = kmeans(pixels[:: max(1, len(pixels) // 4000)], 4, seed=KMEANS_SEED + 7, max_iter=30, tol=1e-4)
    if np.any(shares >= 0.08):
        centres = centres[shares >= 0.08]
    return np.min(np.linalg.norm(smooth[:, :, None, :] - centres[None, None, :, :], axis=-1), axis=-1)


def _local_detail(lab):
    """Local lightness standard deviation (7 px window, lightly blurred)."""
    plane = lab[..., 0]
    mean = ndimage.uniform_filter(plane, size=7)
    mean_sq = ndimage.uniform_filter(plane * plane, size=7)
    return ndimage.gaussian_filter(np.sqrt(np.maximum(mean_sq - mean * mean, 0.0)), 2.0)


def _clean_mask(raw, radius):
    """Opening (specks, thin lines), closing, hole filling."""
    mask = ndimage.binary_opening(raw, structure=_disk(radius))
    mask = ndimage.binary_closing(mask, structure=_disk(radius * 1.5), border_value=0)
    return ndimage.binary_fill_holes(mask)


def _subject_of(mask, min_area):
    """The largest blob plus the blobs stacked with or beside it; and the significant blob count."""
    labels, comps = _components(mask, min_area)
    if not comps:
        return np.zeros_like(mask), 0, 0
    main = comps[0]
    chosen = [main] + [c for c in comps[1:] if _belongs_to_subject(c, main)]
    return np.isin(labels, [c["label"] for c in chosen]), len(comps), len(chosen)


def _detail_ratio(mask, detail):
    """Mean local detail inside the mask over that outside it: painted subjects are busier than
    their backdrops, while a patch of open sky picked by mistake is calmer than its frame."""
    if not mask.any() or mask.all():
        return 1.0
    return float((detail[mask].mean() + 0.005) / (detail[~mask].mean() + 0.005))


def _mask_quality(mask, gradient, mean_gradient, separability, blobs, subject_blobs, detail, strong):
    """How plausible a candidate silhouette is (higher is better), for picking among candidates:
    its outline should run along strong image edges, the two classes should separate well, it
    should be busier than its backdrop, cover the image's strongest edges (a mask that leaves a
    whole part of the subject out leaves that part's outline outside), neither vanish nor fill
    the frame, hug the image border or leave many stray blobs. Returns (quality, edge alignment,
    detail ratio)."""
    h, w = mask.shape
    area = float(mask.mean())
    if area <= 0.0:
        return 0.0, 0.0, 1.0
    outline = mask & ~ndimage.binary_erosion(mask, border_value=1)
    outline[:2, :] = outline[-2:, :] = False
    outline[:, :2] = outline[:, -2:] = False
    edge = float(gradient[outline].mean() / mean_gradient) if outline.any() else 0.0
    perimeter = np.concatenate([mask[0, :], mask[-1, :], mask[:, 0], mask[:, -1]])
    hugging = float(perimeter.mean())
    size = 1.0 if 0.02 <= area <= 0.7 else (area / 0.02 if area < 0.02 else max(0.0, (0.97 - area) / 0.27))
    strays = 1.0 / (1.0 + 0.15 * max(0, blobs - subject_blobs))
    busy = _detail_ratio(mask, detail)
    coverage = float((strong & ndimage.binary_dilation(mask, iterations=2)).sum() / max(strong.sum(), 1))
    quality = (max(edge, 0.0) ** 0.25 * max(separability, 0.05) * size * max(0.1, 1.0 - 1.5 * hugging) * strays
               * float(np.clip(busy, 0.3, 1.5)) * (0.1 + 0.9 * coverage))
    return quality, edge, busy


def silhouette_mask(lab, alpha=None):
    """Separate the subject from its background.

    Returns (mask (H, W) bool, info dict). With a used alpha channel the mask is simply the
    opaque pixels. Otherwise the subject is what differs from the border's colours:
    1. a few background models are built from a ring along the image border - a Coons patch of
       the sides' colour profiles (gradients), the ring's k-means colours (two-tone or patterned
       backdrops), their minimum, and a Coons patch from a ring inset by 7% (framed artwork and
       torn-parchment edges); two of them also add the excess local detail (texture);
    2. for each, Otsu's threshold of the distance map (never below MIN_SEPARATION_DE nor 1.5x
       the ring's own typical distance), and Otsu's threshold within the lower class as a
       second try (a very distinct part can hide a paler one); then an opening that removes specks and thin lines
       (rigging, spears, hair strands), a closing and hole filling, then the largest blob plus
       the blobs stacked with or beside it;
    3. the candidate whose outline best follows the image's edges, that covers the strongest
       edges, with the best separation and a plausible size, wins (_mask_quality).
    """
    h, w = lab.shape[:2]
    radius = max(1.0, 0.008 * min(h, w))
    min_area = 0.002 * h * w
    if alpha is not None:
        mask, blobs, subject_blobs = _subject_of(_clean_mask(alpha >= 0.5, radius), min_area)
        return mask, {"method": "alpha", "threshold": 0.5, "separability": 1.0, "background_spread": 0.0,
                      "blobs": blobs, "subject_blobs": subject_blobs, "edge_alignment": None,
                      "detail_ratio": None, "quality": None}
    smooth = ndimage.gaussian_filter(lab, sigma=(1.2, 1.2, 0.0))
    band = max(2, int(round(0.035 * min(h, w))))
    inset = int(round(0.07 * min(h, w)))
    outer = _ring(h, w, 0, band)
    inner = _ring(h, w, inset, band)
    plane = smooth[..., 0]
    gradient = np.hypot(ndimage.sobel(plane, axis=0), ndimage.sobel(plane, axis=1))
    mean_gradient = float(gradient.mean()) + 1e-6
    interior = ~outer
    strong = interior & (gradient > np.percentile(gradient[interior], 85))
    coons = _coons_background(smooth, 0, band)
    clusters = _cluster_distance(smooth, outer)
    detail = _local_detail(lab)
    texture = np.maximum(0.0, detail - float(np.percentile(detail[outer], 60)))
    framed = _coons_background(smooth, inset, band)
    candidates = (
        ("border-gradient", coons, outer),
        ("border-gradient+detail", coons + texture, outer),
        ("border-colours", clusters, outer),
        ("border-both", np.minimum(coons, clusters), outer),
        ("border-both+detail", np.minimum(coons, clusters) + texture, outer),
        ("inner-frame", framed, inner),
    )
    best = None
    for name, distance, ring in candidates:
        values = distance.reshape(-1)
        threshold, separability = _otsu(values)
        ring_level = float(np.percentile(distance[ring], 60))
        floor = max(MIN_SEPARATION_DE, ring_level * 1.5)
        thresholds = [(name, max(threshold, floor))]
        # A very distinct part (a dark hull) can pull Otsu's threshold above a paler part of the
        # same subject (its envelope): also try Otsu's threshold within the lower class.
        lower = values[values <= threshold]
        if lower.size > 100:
            low = max(_otsu(lower)[0], floor)
            if low < 0.8 * max(threshold, floor):
                thresholds.append((name + "/low", low))
        for label, level in thresholds:
            raw = distance > level
            mask, blobs, subject_blobs = _subject_of(_clean_mask(raw, radius), min_area)
            quality, edge, busy = _mask_quality(mask, gradient, mean_gradient, separability, blobs, subject_blobs, detail, strong)
            if best is None or quality > best[0]:
                inside = distance[mask]
                info = {"method": label, "threshold": level, "separability": separability,
                    "background_spread": float(np.percentile(distance[ring], 90)),
                        "subject_contrast": float(np.median(inside)) if inside.size else 0.0,
                        "blobs": blobs, "subject_blobs": subject_blobs, "edge_alignment": edge,
                        "detail_ratio": busy, "quality": quality}
                best = (quality, mask, info)
    return best[1], best[2]


def _profile(counts, samples=PROFILE_SAMPLES):
    """Resample a per-row (or per-slice) width array to `samples` band means, max-normalised."""
    counts = np.asarray(counts, dtype=np.float64)
    if counts.size == 0 or counts.max() <= 0:
        return [0.0] * samples
    edges = np.linspace(0, counts.size, samples + 1)
    out = []
    for i in range(samples):
        a, b = edges[i], edges[i + 1]
        lo, hi = int(math.floor(a)), int(math.ceil(b))
        segment = counts[lo:max(hi, lo + 1)]
        weights = np.ones(segment.size)
        weights[0] -= a - lo
        if hi > b:
            weights[-1] -= hi - b
        weights = np.clip(weights, 0.0, 1.0)
        out.append(float(np.sum(segment * weights) / max(np.sum(weights), 1e-9)))
    out = np.array(out)
    return list(out / out.max())


def shape_of(mask):
    """Shape measurements of a subject mask (see the module docstring for conventions).

    - bbox: [x0, y0, x1, y1] as fractions of the image width/height;
    - height_over_width: bbox height / width in pixels;
    - area_share: mask pixels / image pixels; fill: mask pixels / bbox pixels;
    - row_profile: filled width of each of 32 horizontal bands, top to bottom, max = 1;
    - column_profile: filled height of each of 32 vertical bands, left to right, max = 1;
    - main_axis_deg: principal axis angle, 0 = horizontal, 90 = vertical (image y points down,
      so positive angles lean the top to the left); elongation: sqrt of the PCA eigenvalue ratio;
      axis_aspect: the extent along the main axis over the extent across it;
    - axis_profile: filled width across the principal axis in 32 slices along it (top to bottom
      for steep axes, left to right for shallow ones), max = 1;
    - centroid: [x, y] of the mass as fractions of the bbox; upper_mass_share: share of the
      mass in the bbox's upper half;
    - touches: image borders the subject touches (left, top, right, bottom).
    """
    h, w = mask.shape
    ys, xs = np.nonzero(mask)
    if ys.size == 0:
        return None
    x0, x1, y0, y1 = int(xs.min()), int(xs.max()) + 1, int(ys.min()), int(ys.max()) + 1
    bw, bh = x1 - x0, y1 - y0
    sub = mask[y0:y1, x0:x1]
    rows = sub.sum(axis=1)
    cols = sub.sum(axis=0)
    cy, cx = float(ys.mean()), float(xs.mean())
    coords = np.stack([xs - cx, ys - cy], axis=1).astype(np.float64)
    dx, dy = coords[:, 0], coords[:, 1]
    cov = np.array([[np.sum(dx * dx), np.sum(dx * dy)], [np.sum(dx * dy), np.sum(dy * dy)]]) / max(len(coords) - 1, 1)
    evals, evecs = np.linalg.eigh(cov)
    major = evecs[:, 1]
    angle = math.degrees(math.atan2(-major[1], major[0])) % 180.0
    angle = angle - 180.0 if angle > 90.0 else angle
    elongation = math.sqrt(max(evals[1], 1e-9) / max(evals[0], 1e-9))
    # Orient the axis top-to-bottom when steep, left-to-right when shallow.
    if abs(angle) > 45.0:
        if major[1] < 0:
            major = -major
    elif major[0] < 0:
        major = -major
    t = coords[:, 0] * major[0] + coords[:, 1] * major[1]
    across = coords[:, 0] * -major[1] + coords[:, 1] * major[0]
    t_lo, t_hi = float(t.min()), float(t.max()) + 1.0
    axis_aspect = (t_hi - t_lo) / max(float(across.max() - across.min()) + 1.0, 1.0)
    slices = max(PROFILE_SAMPLES, int(round(t_hi - t_lo)))
    counts = np.bincount(np.clip(((t - t_lo) / (t_hi - t_lo) * slices).astype(int), 0, slices - 1), minlength=slices)
    counts = counts * (slices / (t_hi - t_lo))
    touches = [side for side, hit in (("left", x0 <= 1), ("top", y0 <= 1), ("right", x1 >= w - 1), ("bottom", y1 >= h - 1)) if hit]
    return {
        "bbox": _round([x0 / w, y0 / h, x1 / w, y1 / h]),
        "height_over_width": _round(bh / bw),
        "area_share": _round(ys.size / (h * w)),
        "fill": _round(ys.size / (bw * bh)),
        "row_profile": _round(_profile(rows), 3),
        "column_profile": _round(_profile(cols), 3),
        "main_axis_deg": _round(angle, 1),
        "elongation": _round(elongation, 3),
        "axis_aspect": _round(axis_aspect, 3),
        "axis_profile": _round(_profile(counts), 3),
        "centroid": _round([(cx - x0 + 0.5) / bw, (cy - y0 + 0.5) / bh]),
        "upper_mass_share": _round(float(rows[: bh // 2].sum() + (rows[bh // 2] * 0.5 if bh % 2 else 0.0)) / ys.size),
        "touches": touches,
    }


def silhouette_confidence(shape, info):
    """0..1: how far the silhouette can be trusted.

    The product of: the background separation (Otsu separability, the subject's distance from
    the background relative to the threshold, how uniform the background ring is), how well the
    outline follows image edges, whether the subject is busier than its backdrop, a plausible
    size (3..70% of the frame), how many borders the frame cuts it at, and stray blobs."""
    if shape is None:
        return 0.0
    if info.get("method") == "alpha":
        separation = 1.0
    else:
        separation = float(np.clip((info.get("separability", 0.0) - 0.35) / 0.4, 0.0, 1.0))
        contrast = info.get("subject_contrast", 0.0) / max(info.get("threshold", 1.0), 1e-6)
        separation *= float(np.clip(contrast - 1.0, 0.2, 1.0))
        separation *= float(np.clip(1.0 - (info.get("background_spread", 0.0) - 0.05) / 0.15, 0.3, 1.0))
        separation *= float(np.clip((info.get("edge_alignment") or 0.0) / 3.0, 0.3, 1.0))
        separation *= float(np.clip(((info.get("detail_ratio") or 1.0) - 0.6) / 0.6, 0.15, 1.0))
    area = shape["area_share"]
    if area < 0.03:
        size = float(np.clip(area / 0.03, 0.0, 1.0))
    elif area > 0.7:
        size = float(np.clip((0.95 - area) / 0.25, 0.0, 1.0))
    else:
        size = 1.0
    framing = 0.82 ** len(shape["touches"])
    strays = 1.0 / (1.0 + 0.25 * max(0, info.get("blobs", 1) - info.get("subject_blobs", 1)) / 3.0)
    return float(np.clip(separation * size * framing * strays, 0.0, 1.0))


def confidence_label(value):
    return "good" if value >= 0.6 else "fair" if value >= 0.35 else "poor"


# =============================================================================== per-image analysis

def _silhouette_input(rgb, alpha):
    """OKLab (and alpha) at most SILHOUETTE_SIDE pixels on the long side."""
    h, w = rgb.shape[:2]
    if max(h, w) <= SILHOUETTE_SIDE:
        return color.srgb_to_oklab(rgb.astype(np.float64)), alpha
    scale = SILHOUETTE_SIDE / max(h, w)
    size = (max(1, round(w * scale)), max(1, round(h * scale)))
    small = np.asarray(Image.fromarray((np.clip(rgb, 0, 1) * 255 + 0.5).astype(np.uint8)).resize(size, Image.BILINEAR), dtype=np.float64) / 255.0
    small_alpha = None
    if alpha is not None:
        small_alpha = np.asarray(Image.fromarray((alpha * 255 + 0.5).astype(np.uint8)).resize(size, Image.BILINEAR), dtype=np.float64) / 255.0
    return color.srgb_to_oklab(small), small_alpha


def _measure(rgb, alpha):
    """All measurements of one image, plus the subject mask (not serialised)."""
    h, w = rgb.shape[:2]
    lab = color.srgb_to_oklab(rgb.astype(np.float64))
    valid = np.ones((h, w), dtype=bool) if alpha is None else alpha >= 0.5
    pixels = lab[valid]
    L = pixels[:, 0]
    chroma = np.hypot(pixels[:, 1], pixels[:, 2])
    hue = np.degrees(np.arctan2(pixels[:, 2], pixels[:, 1])) % 360.0

    hist, _ = np.histogram(L, bins=VALUE_BINS, range=(0.0, 1.0))
    median_l = float(np.median(L))
    value = {
        "histogram": _round(hist / max(hist.sum(), 1), 4),
        "median": _round(median_l),
        "mean": _round(L.mean()),
        "p10": _round(np.percentile(L, 10)),
        "p90": _round(np.percentile(L, 90)),
        "near_black": _round(np.mean(L < NEAR_BLACK_L)),
        "near_white": _round(np.mean(L > NEAR_WHITE_L)),
        "key": "low" if median_l < 0.40 else "high" if median_l > 0.65 else "mid",
    }

    srgb = rgb[valid]
    top = srgb.max(axis=1)
    hsv_s = np.where(top > 1e-6, (top - srgb.min(axis=1)) / np.maximum(top, 1e-6), 0.0)
    saturation = {
        "chroma_mean": _round(chroma.mean()),
        "chroma_median": _round(np.median(chroma)),
        "chroma_p90": _round(np.percentile(chroma, 90)),
        "hsv_saturation_mean": _round(hsv_s.mean()),
        "colourfulness": "grey" if np.median(chroma) < 0.02 else "muted" if np.median(chroma) < 0.05 else "moderate" if np.median(chroma) < 0.09 else "vivid",
    }

    chromatic = chroma >= color.NEUTRAL_CHROMA
    warm_axis = color.warmth(pixels)
    warm = chromatic & (warm_axis > 0.01)
    cool = chromatic & (warm_axis < -0.01)
    warm_weight, cool_weight = float(chroma[warm].sum()), float(chroma[cool].sum())
    hue_hist = np.bincount((hue[chromatic] // (360.0 / HUE_BINS)).astype(int) % HUE_BINS,
                           weights=chroma[chromatic], minlength=HUE_BINS)
    hue_hist = hue_hist / hue_hist.sum() if hue_hist.sum() > 0 else hue_hist
    dominant = []
    for index in np.argsort(-hue_hist, kind="stable")[:3]:
        if hue_hist[index] <= 0.05:
            break
        centre = (index + 0.5) * 360.0 / HUE_BINS
        dominant.append({"hue_deg": centre, "name": color.hue_name(centre), "weight": _round(hue_hist[index], 3)})
    temperature = {
        "warm_share": _round(warm.mean()),
        "cool_share": _round(cool.mean()),
        "neutral_share": _round(1.0 - warm.mean() - cool.mean()),
        "balance": _round((warm_weight - cool_weight) / max(warm_weight + cool_weight, 1e-9)),
        "hue_histogram": _round(hue_hist, 3),
        "dominant_hues": dominant,
    }

    plane = lab[..., 0]
    mean = ndimage.uniform_filter(plane, size=9, mode="reflect")
    mean_sq = ndimage.uniform_filter(plane * plane, size=9, mode="reflect")
    local = np.sqrt(np.maximum(mean_sq - mean * mean, 0.0))
    gradient = np.hypot(ndimage.sobel(plane, axis=0), ndimage.sobel(plane, axis=1)) / 8.0
    contrast = {
        "rms": _round(L.std()),
        "local": _round(local[valid].mean()),
        "edge_density": _round(np.mean(gradient[valid] > 0.04)),
    }

    small_mask, info = silhouette_mask(*_silhouette_input(rgb, alpha))
    shape = shape_of(small_mask)
    mask = small_mask
    if small_mask.shape != (h, w):
        mask = np.asarray(Image.fromarray(small_mask.astype(np.uint8) * 255).resize((w, h), Image.NEAREST)) > 127
    confidence = silhouette_confidence(shape, info)
    silhouette = {
        "method": info["method"],
        "confidence": _round(confidence, 3),
        "reliability": confidence_label(confidence),
        "threshold": _round(info.get("threshold"), 4),
        "separability": _round(info.get("separability"), 3),
        "edge_alignment": _round(info.get("edge_alignment"), 3),
        "detail_ratio": _round(info.get("detail_ratio"), 3),
        "blobs": info.get("blobs", 0),
        "subject_blobs": info.get("subject_blobs", 0),
    }
    if shape:
        silhouette.update(shape)

    result = {
        "size": [w, h],
        "palette": palette_of(pixels),
        "value": value,
        "saturation": saturation,
        "temperature": temperature,
        "contrast": contrast,
        "silhouette": silhouette,
        "subject_palette": None,
    }
    if shape and confidence >= 0.35 and 0.02 <= shape["area_share"] <= 0.9:
        result["subject_palette"] = palette_of(lab[mask & valid])
    return result, mask


def analyse_file(path, max_side=MAX_SIDE, keep_mask=False):
    """Analyse one image file. Returns the analysis dict (and the mask when keep_mask)."""
    rgb, alpha, original_size = load_image(path, max_side)
    if min(rgb.shape[:2]) < 16:
        raise ValueError(f"image too small ({rgb.shape[1]}x{rgb.shape[0]})")
    analysis, mask = _measure(rgb, alpha)
    analysis["original_size"] = list(original_size)
    analysis["has_alpha"] = alpha is not None
    analysis["analysis_version"] = ANALYSIS_VERSION
    return (analysis, mask, rgb) if keep_mask else analysis


def _init_worker():
    """One BLAS/OpenMP thread per worker process: the pool already uses every core."""
    for name in ("OMP_NUM_THREADS", "MKL_NUM_THREADS", "OPENBLAS_NUM_THREADS"):
        os.environ[name] = "1"


def _worker(path):
    try:
        return path, analyse_file(path), None
    except Exception as error:  # noqa: BLE001 - reported per file, never fatal for the batch
        return path, None, f"{type(error).__name__}: {error}"


# =============================================================================== index

def list_images(root):
    """Every image under root (sorted, relative POSIX paths) and the files skipped by extension."""
    root = Path(root)
    images, others = [], []
    for directory, subdirs, files in os.walk(root):
        subdirs.sort()
        for name in sorted(files):
            full = Path(directory) / name
            relative = full.relative_to(root).as_posix()
            (images if full.suffix.lower() in IMAGE_EXTENSIONS else others).append(relative)
    return images, others


def index_path():
    return references_dir() / "index.json"


def cache_path():
    return references_dir() / "cache.json"


def load_index(path=None):
    path = Path(path) if path else index_path()
    if not path.exists():
        raise FileNotFoundError(f"no reference index at {path}; run 'sgde refs index' first")
    with open(path, encoding="utf-8") as handle:
        return json.load(handle)


def build_index(root=None, jobs=None, out_dir=None, log=print):
    """Index every image under root into out_dir/index.json, reusing cached analyses.

    The cache (out_dir/cache.json) is keyed by the SHA-256 of each file's bytes and the analysis
    version, so moved or renamed files are not re-analysed; files are only re-hashed when their
    size or modification time changed. Unreadable files are remembered by hash too (and skipped
    with a warning on every run) until their bytes change. Returns the index dict.
    """
    root = Path(root) if root else paths.SOURCES_DIR
    out_dir = Path(out_dir) if out_dir else references_dir()
    if not root.is_dir():
        raise FileNotFoundError(f"reference root not found: {root}")
    jobs = jobs or max(1, (os.cpu_count() or 2) - 1)
    started = time.perf_counter()
    images, others = list_images(root)

    previous = {}
    index_file = out_dir / "index.json"
    if index_file.exists():
        try:
            with open(index_file, encoding="utf-8") as handle:
                previous = {entry["path"]: entry for entry in json.load(handle).get("images", [])}
        except (OSError, ValueError) as error:
            warn(f"ignoring unreadable index {index_file}: {error}")
    cache, known_failures = {}, {}
    cache_file = out_dir / "cache.json"
    if cache_file.exists():
        try:
            with open(cache_file, encoding="utf-8") as handle:
                stored = json.load(handle)
            if stored.get("analysis_version") == ANALYSIS_VERSION:
                cache = stored.get("entries", {})
                known_failures = stored.get("failures", {})
        except (OSError, ValueError) as error:
            warn(f"ignoring unreadable cache {cache_file}: {error}")

    records, pending, rehashed = [], {}, 0
    for relative in images:
        full = root / relative
        stat = full.stat()
        old = previous.get(relative)
        if old and old.get("bytes") == stat.st_size and old.get("mtime_ns") == stat.st_mtime_ns and old.get("hash"):
            digest = old["hash"]
        else:
            digest = file_hash(full)
            rehashed += 1
        records.append({"path": relative, "hash": digest, "bytes": stat.st_size, "mtime_ns": stat.st_mtime_ns})
        if digest not in cache and digest not in known_failures:
            pending.setdefault(digest, str(full))
    hashed_at = time.perf_counter()
    log(f"{len(images)} images ({len(others)} other files skipped), {rehashed} hashed, "
        f"{len(images) - len(pending)} cached, {len(pending)} to analyse with {jobs} jobs")

    failures = dict(known_failures)
    if pending:
        todo = sorted(pending.items(), key=lambda item: item[1])
        by_path = {full: digest for digest, full in todo}
        done = 0
        if jobs > 1:
            with ProcessPoolExecutor(max_workers=jobs, initializer=_init_worker) as pool:
                results = pool.map(_worker, [full for _, full in todo], chunksize=4)
                for full, analysis, error in results:
                    done += 1
                    if analysis is None:
                        failures[by_path[full]] = error
                    else:
                        cache[by_path[full]] = analysis
                    if done % 250 == 0:
                        log(f"  analysed {done}/{len(todo)}")
        else:
            for _, full in todo:
                full, analysis, error = _worker(full)
                if analysis is None:
                    failures[by_path[full]] = error
                else:
                    cache[by_path[full]] = analysis
    analysed_at = time.perf_counter()

    entries, skipped = [], [{"path": p, "reason": "not an image"} for p in others]
    for record in records:
        analysis = cache.get(record["hash"])
        if analysis is None:
            reason = failures.get(record["hash"], "unreadable")
            warn(f"skipping {record['path']}: {reason}")
            skipped.append({"path": record["path"], "reason": reason})
            continue
        folder = Path(record["path"]).parent.as_posix()
        record.update(folder="" if folder == "." else folder, tags=folder_tags(record["path"]), analysis=analysis)
        entries.append(record)
    index = {
        "format": INDEX_FORMAT,
        "analysis_version": ANALYSIS_VERSION,
        "root": str(root),
        "max_side": MAX_SIDE,
        "count": len(entries),
        "skipped": skipped,
        "images": entries,
    }
    write_json(cache_file, {"analysis_version": ANALYSIS_VERSION, "entries": dict(sorted(cache.items())),
                            "failures": {h: failures[h] for h in sorted(failures) if h in {r["hash"] for r in records}}})
    write_json(index_file, index)
    finished = time.perf_counter()
    index["timing"] = {"scan_and_hash_s": round(hashed_at - started, 2), "analyse_s": round(analysed_at - hashed_at, 2),
                       "write_s": round(finished - analysed_at, 2), "total_s": round(finished - started, 2),
                       "analysed": len(pending), "failed": len(failures)}
    log(f"indexed {len(entries)} images, skipped {len(skipped)} files "
        f"(hash {index['timing']['scan_and_hash_s']} s, analyse {index['timing']['analyse_s']} s, "
        f"write {index['timing']['write_s']} s, total {index['timing']['total_s']} s) -> {index_file}")
    return index


def _matches(entry, selector):
    """True when an index entry's folder starts with the selector (accent/case-insensitive,
    whole path segments) or one of its tags equals it."""
    wanted = [slug(part) for part in selector.replace("\\", "/").strip("/").split("/") if part]
    folder = [slug(part) for part in entry.get("folder", "").split("/") if part]
    if wanted and folder[: len(wanted)] == wanted:
        return True
    return len(wanted) == 1 and wanted[0] in entry.get("tags", [])


def select(index, selector):
    if selector in ("", ".", "*", "all"):
        return list(index["images"])
    if selector in ("(root)", "root"):
        return [e for e in index["images"] if not e.get("folder")]
    return [e for e in index["images"] if _matches(e, selector)]


# =============================================================================== aggregates

def aggregate_palette(entries, k=PALETTE_MAX, key="palette"):
    """Cluster the palettes of many images (each entry weighted by its share, so every image
    counts once) into one palette: [{"hex", "lab", "share"}]."""
    labs, weights = [], []
    for entry in entries:
        for swatch in entry["analysis"].get(key) or entry["analysis"]["palette"]:
            labs.append(swatch["lab"])
            weights.append(swatch["share"])
    if not labs:
        return []
    labs, weights = np.array(labs), np.array(weights)
    centres, _, shares = kmeans(labs, k, weights, seed=KMEANS_SEED + 3)
    centres, shares = _merge_palette(centres, shares, PALETTE_MIN, PALETTE_MERGE_DE)
    return [{"hex": color.oklab_to_hex(c), "lab": _round(c), "share": _round(s)} for c, s in zip(centres, shares)]


def aggregate_stats(entries):
    """Folder-level statistics: medians/means over the images' own measurements."""
    if not entries:
        return None
    a = [e["analysis"] for e in entries]

    def med(getter):
        return _round(np.median([getter(x) for x in a]))

    def mean(getter):
        return _round(np.mean([getter(x) for x in a]))

    hue = np.mean([x["temperature"]["hue_histogram"] for x in a], axis=0)
    hue = hue / hue.sum() if hue.sum() > 0 else hue
    dominant = [{"hue_deg": (i + 0.5) * 360.0 / HUE_BINS, "name": color.hue_name((i + 0.5) * 360.0 / HUE_BINS), "weight": _round(hue[i], 3)}
                for i in np.argsort(-hue, kind="stable")[:3] if hue[i] > 0.05]
    value_median = float(np.median([x["value"]["median"] for x in a]))
    return {
        "count": len(entries),
        "value_median": _round(value_median),
        "value_p10_median": med(lambda x: x["value"]["p10"]),
        "value_p90_median": med(lambda x: x["value"]["p90"]),
        "near_black": mean(lambda x: x["value"]["near_black"]),
        "near_white": mean(lambda x: x["value"]["near_white"]),
        "key": "low" if value_median < 0.40 else "high" if value_median > 0.65 else "mid",
        "value_histogram": _round(np.mean([x["value"]["histogram"] for x in a], axis=0), 4),
        "chroma_median": med(lambda x: x["saturation"]["chroma_median"]),
        "chroma_p90": med(lambda x: x["saturation"]["chroma_p90"]),
        "hsv_saturation": mean(lambda x: x["saturation"]["hsv_saturation_mean"]),
        "warm_cool_balance": mean(lambda x: x["temperature"]["balance"]),
        "warm_share": mean(lambda x: x["temperature"]["warm_share"]),
        "cool_share": mean(lambda x: x["temperature"]["cool_share"]),
        "dominant_hues": dominant,
        "rms_contrast": med(lambda x: x["contrast"]["rms"]),
        "local_contrast": med(lambda x: x["contrast"]["local"]),
        "edge_density": med(lambda x: x["contrast"]["edge_density"]),
        "silhouette_good_share": mean(lambda x: 1.0 if x["silhouette"]["reliability"] == "good" else 0.0),
        "palette": aggregate_palette(entries),
    }


def folder_groups(index, depth=1):
    groups = {}
    for entry in index["images"]:
        parts = [p for p in entry.get("folder", "").split("/") if p]
        key = "/".join(parts[:depth]) if parts else "(root)"
        groups.setdefault(key, []).append(entry)
    return dict(sorted(groups.items(), key=lambda item: (-len(item[1]), item[0])))


def stats_markdown(index, depth=1, min_count=1):
    """Per-folder aggregate value key, saturation and palette as a markdown document."""
    groups = folder_groups(index, depth)
    lines = [
        "# Reference statistics",
        "",
        f"{index['count']} images from `{index['root']}`, grouped by folder (depth {depth}). "
        "Lightness is OKLab L (0..1; L 0.30 is about sRGB grey 42, L 0.85 about grey 210); chroma is "
        "OKLCh C (0 grey, about 0.3 the most vivid sRGB colours). Folder figures are medians (or means "
        "of shares) over the images. Warm/cool balance runs from -1 (all cool) to +1 (all warm).",
        "",
        "| Folder | Images | Key | Value median | p10-p90 | Near black | Near white | Chroma median | Chroma p90 | Warm/cool | Dominant hues | Local contrast | Good silhouettes |",
        "|---|---|---|---|---|---|---|---|---|---|---|---|---|",
    ]
    details = []
    for name, entries in groups.items():
        if len(entries) < min_count:
            continue
        s = aggregate_stats(entries)
        hues = ", ".join(f"{h['name']} {h['weight']:.0%}" for h in s["dominant_hues"]) or "-"
        lines.append(f"| {name} | {s['count']} | {s['key']} | {s['value_median']:.2f} | {s['value_p10_median']:.2f}-{s['value_p90_median']:.2f} | "
                     f"{s['near_black']:.0%} | {s['near_white']:.0%} | {s['chroma_median']:.3f} | {s['chroma_p90']:.3f} | "
                     f"{s['warm_cool_balance']:+.2f} | {hues} | {s['local_contrast']:.3f} | {s['silhouette_good_share']:.0%} |")
        swatches = ", ".join(f"`{p['hex']}` {p['share']:.0%} ({color.describe(p['lab'])})" for p in s["palette"])
        details.append(f"- **{name}**: {swatches}")
    lines += ["", "## Aggregate palettes", "", "Each folder's image palettes clustered together, weighted by area share (every image counts once).", ""]
    lines += details
    return "\n".join(lines) + "\n"


# =============================================================================== boards

def _font(size):
    try:
        return ImageFont.load_default(size=size)
    except (TypeError, OSError):
        return ImageFont.load_default()


def _value_bar(draw, box, histogram):
    x0, y0, x1, y1 = box
    x = float(x0)
    width = x1 - x0
    for index, share in enumerate(histogram):
        span = share * width
        if span <= 0:
            continue
        grey = int(round(float(color.oklab_to_srgb([(index + 0.5) / len(histogram), 0.0, 0.0])[0]) * 255))
        draw.rectangle([int(round(x)), y0, max(int(round(x)), int(round(x + span)) - 1), y1 - 1], fill=(grey, grey, grey))
        x += span


def _swatch_bar(draw, box, swatches):
    x0, y0, x1, y1 = box
    x = float(x0)
    total = sum(s["share"] for s in swatches) or 1.0
    for swatch in swatches:
        span = swatch["share"] / total * (x1 - x0)
        rgb = tuple(int(round(v * 255)) for v in color.hex_to_srgb(swatch["hex"]))
        draw.rectangle([int(round(x)), y0, max(int(round(x)), int(round(x + span)) - 1), y1 - 1], fill=rgb)
        x += span


def render_board(entries, root, title, out_path, columns=None, cell=200):
    """A contact sheet: per image a thumbnail, its palette strip and value-key bar, and the
    aggregate palette of the selection in the header. Thumbnails are for local review only."""
    count = len(entries)
    columns = columns or max(4, min(12, int(math.ceil(math.sqrt(count * 1.4)))))
    rows = max(1, int(math.ceil(count / columns)))
    thumb_h = int(cell * 0.8)
    cell_h = thumb_h + 50
    pad = 8
    header_h = 170
    footer_h = 28
    width = pad + columns * (cell + pad)
    height = header_h + rows * (cell_h + pad) + footer_h
    board = Image.new("RGB", (width, height), (24, 24, 27))
    draw = ImageDraw.Draw(board)
    title_font, text_font, small_font = _font(20), _font(13), _font(11)

    stats = aggregate_stats(entries)
    draw.text((pad, 8), title, fill=(235, 230, 220), font=title_font)
    if stats:
        summary = (f"{count} images | key {stats['key']} (median L {stats['value_median']:.2f}, near black {stats['near_black']:.0%}, "
                   f"near white {stats['near_white']:.0%}) | chroma median {stats['chroma_median']:.3f} | warm/cool {stats['warm_cool_balance']:+.2f}")
        draw.text((pad, 36), summary, fill=(200, 196, 188), font=text_font)
        x = pad
        swatch_w = max(60, min(140, (width - 2 * pad) // max(len(stats["palette"]), 1) - 6))
        for swatch in stats["palette"]:
            rgb = tuple(int(round(v * 255)) for v in color.hex_to_srgb(swatch["hex"]))
            draw.rectangle([x, 60, x + swatch_w, 110], fill=rgb, outline=(60, 60, 64))
            draw.text((x, 114), f"{swatch['hex']} {swatch['share']:.0%}", fill=(200, 196, 188), font=small_font)
            x += swatch_w + 6
        draw.text((pad, 132), "aggregate value key", fill=(150, 148, 140), font=small_font)
        _value_bar(draw, (pad + 120, 132, min(width - pad, pad + 120 + 600), 146), stats["value_histogram"])

    for i, entry in enumerate(entries):
        cx = pad + (i % columns) * (cell + pad)
        cy = header_h + (i // columns) * (cell_h + pad)
        draw.rectangle([cx, cy, cx + cell - 1, cy + thumb_h - 1], fill=(14, 14, 16))
        try:
            with Image.open(Path(root) / entry["path"]) as image:
                if image.format == "JPEG":
                    image.draft("RGB", (cell, thumb_h))
                image = image.convert("RGB")
                image.thumbnail((cell, thumb_h), Image.BILINEAR)
                board.paste(image, (cx + (cell - image.width) // 2, cy + (thumb_h - image.height) // 2))
        except (OSError, ValueError) as error:
            draw.text((cx + 6, cy + 6), f"unreadable: {error}"[:40], fill=(220, 90, 80), font=small_font)
        analysis = entry["analysis"]
        _swatch_bar(draw, (cx, cy + thumb_h + 2, cx + cell, cy + thumb_h + 16), analysis["palette"])
        _value_bar(draw, (cx, cy + thumb_h + 18, cx + cell, cy + thumb_h + 26), analysis["value"]["histogram"])
        name = Path(entry["path"]).name
        name = name if len(name) <= 30 else name[:27] + "..."
        sil = analysis["silhouette"]["reliability"]
        draw.text((cx, cy + thumb_h + 29), name, fill=(190, 186, 178), font=small_font)
        draw.text((cx, cy + thumb_h + 41), f"L {analysis['value']['median']:.2f}  C {analysis['saturation']['chroma_median']:.3f}  sil {sil}",
                  fill=(140, 138, 130), font=small_font)
    draw.text((pad, height - footer_h + 8), "Third-party reference thumbnails: local review only. Never copy into game assets or distribute.",
              fill=(200, 120, 90), font=small_font)
    out_path = Path(out_path)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    board.save(out_path, optimize=True)
    return out_path


# =============================================================================== CLI: index / show / board / stats

def _cmd_index(args):
    build_index(args.root, args.jobs, args.out_dir)
    return 0


def _find_entry(index, image):
    """The index entry for a path (absolute, or relative to the index root) or a unique file name."""
    root = Path(index["root"])
    candidate = Path(image)
    try:
        relative = candidate.resolve().relative_to(root.resolve()).as_posix() if candidate.is_absolute() or candidate.exists() else image
    except ValueError:
        relative = None
    for entry in index["images"]:
        if relative and entry["path"] == relative:
            return entry
    matches = [e for e in index["images"] if Path(e["path"]).name == Path(image).name]
    return matches[0] if len(matches) == 1 else None


def resolve_image(image, root=None):
    """A reference image path: as given, or relative to the reference root."""
    candidate = Path(image)
    if candidate.exists():
        return candidate
    root = Path(root) if root else paths.SOURCES_DIR
    if (root / image).exists():
        return root / image
    raise FileNotFoundError(f"image not found: {image}")


def format_analysis(path, analysis, tags=None):
    v, s, t, c, sil = (analysis[k] for k in ("value", "saturation", "temperature", "contrast", "silhouette"))
    lines = [f"{path}  ({analysis['original_size'][0]}x{analysis['original_size'][1]}, analysed at {analysis['size'][0]}x{analysis['size'][1]})"]
    if tags:
        lines.append(f"tags: {', '.join(tags)}")
    lines.append("palette:")
    for swatch in analysis["palette"]:
        lines.append(f"  {swatch['hex']}  {swatch['share']:6.1%}  {color.describe(swatch['lab'])}")
    if analysis.get("subject_palette"):
        lines.append("subject palette:")
        for swatch in analysis["subject_palette"]:
            lines.append(f"  {swatch['hex']}  {swatch['share']:6.1%}  {color.describe(swatch['lab'])}")
    lines.append(f"value: key {v['key']}, median L {v['median']:.3f} (p10 {v['p10']:.2f}, p90 {v['p90']:.2f}), "
                 f"near black {v['near_black']:.0%}, near white {v['near_white']:.0%}")
    lines.append(f"saturation: {s['colourfulness']}, chroma median {s['chroma_median']:.3f}, p90 {s['chroma_p90']:.3f}, HSV S mean {s['hsv_saturation_mean']:.2f}")
    hues = ", ".join(f"{h['name']} {h['weight']:.0%}" for h in t["dominant_hues"]) or "none"
    lines.append(f"temperature: warm {t['warm_share']:.0%}, cool {t['cool_share']:.0%}, balance {t['balance']:+.2f}; dominant hues: {hues}")
    lines.append(f"contrast: RMS {c['rms']:.3f}, local {c['local']:.3f}, edge density {c['edge_density']:.2f}")
    lines.append(f"silhouette: {sil['reliability']} ({sil['confidence']:.2f}, {sil['method']}), blobs {sil['blobs']} (subject {sil['subject_blobs']})")
    if "bbox" in sil:
        lines.append(f"  bbox {sil['bbox']}, height/width {sil['height_over_width']:.2f}, area {sil['area_share']:.0%}, fill {sil['fill']:.0%}, "
                     f"touches {','.join(sil['touches']) or 'none'}")
        lines.append(f"  main axis {sil['main_axis_deg']:.0f} deg, elongation {sil['elongation']:.2f}, centroid {sil['centroid']}, upper mass {sil['upper_mass_share']:.0%}")
        lines.append("  row profile    " + _sparkline(sil["row_profile"]))
        lines.append("  axis profile   " + _sparkline(sil["axis_profile"]))
    return "\n".join(lines)


def _sparkline(values):
    blocks = " .:-=+*#%@"
    return "".join(blocks[min(len(blocks) - 1, int(round(v * (len(blocks) - 1))))] for v in values)


def _cmd_show(args):
    path = resolve_image(args.image, args.root)
    if args.max_side:
        check_image_size(path, args.max_side)
    entry = None
    if not args.mask:  # the index keeps no masks, so --mask always analyses afresh
        try:
            index = load_index()
            entry = _find_entry(index, str(path))
        except FileNotFoundError:
            index = None
    if entry and entry["analysis"].get("analysis_version") == ANALYSIS_VERSION and entry["hash"] == file_hash(path):
        analysis, tags = entry["analysis"], entry["tags"]
    else:
        if args.mask:
            analysis, mask, _ = analyse_file(path, keep_mask=True)
            write_mask(mask, args.mask)
        else:
            analysis = analyse_file(path)
        try:
            tags = folder_tags(path.resolve().relative_to(Path(args.root or paths.SOURCES_DIR).resolve()).as_posix())
        except ValueError:
            tags = []
    if args.json:
        print(json.dumps({"path": str(path), "tags": tags, "analysis": analysis}, indent=1))
    else:
        print(format_analysis(path, analysis, tags))
    return 0


def _cmd_board(args):
    index = load_index()
    entries = select(index, args.selector)
    if not entries:
        print(f"no indexed image matches {args.selector!r} (a folder path such as Ships/Ariship, or a tag such as airship)", file=sys.stderr)
        return 1
    if args.limit and len(entries) > args.limit:
        step = len(entries) / args.limit
        entries = [entries[int(i * step)] for i in range(args.limit)]
    out = Path(args.out) if args.out else references_dir() / "boards" / f"{slug(args.selector) or 'all'}.png"
    render_board(entries, index["root"], f"References: {args.selector}", out, columns=args.columns)
    print(f"board of {len(entries)} images -> {out}")
    return 0


def _cmd_stats(args):
    index = load_index()
    text = stats_markdown(index, args.depth, args.min_count)
    if args.out:
        Path(args.out).parent.mkdir(parents=True, exist_ok=True)
        Path(args.out).write_text(text, encoding="utf-8")
        print(f"stats -> {args.out}")
    else:
        print(text, end="")
    if args.json:
        data = {name: aggregate_stats(entries) for name, entries in folder_groups(index, args.depth).items() if len(entries) >= args.min_count}
        write_json(args.json, data)
        print(f"stats json -> {args.json}")
    return 0


# =============================================================================== propose
#
# `sgde refs propose` turns one reference into a draft spec a designer then edits. The spec has
# the keys kind, name, kit, seed, params, palette_roles, inspired_by and notes:
# - kind: npc | prop | airship | env_piece; name: <Kind>_<image stem> (letters, digits, _);
#   kit: the region in PascalCase; seed: from the file's SHA-256, so a re-run gives the same seed;
# - palette_roles: {primary, secondary, accent, metal, glow, shadow: blueprint family name}. The
#   reference's palette is matched to the region's own families (OKLab delta E with lightness
#   weighted 0.5, plus 0.5 x the chroma difference), so the draft carries our materials, never
#   the reference's colours;
# - params: plain values a generator can consume (below), plus two underscore keys that are
#   evidence, not parameters: "_measured" ({field: {value, confidence 0..1, source}}, where
#   source is "measured", "clamped" (measured, then pulled into the blueprint's range) or
#   "default" (the measurement was unreliable, so the region default is used)) and "_palette"
#   ({role: {reference_hex, share, family, family_hex, cost, source}}).
#
# Only ratios, counts and a few classified features leave the image: never its pixels, never
# its outline or width profile (those stay in the local index). Absolute sizes come from the
# blueprint (region defaults, ship classes, archetypes), not from the picture.
#
# params by kind (lengths in cm, ratios dimensionless; side view for airships, front view for
# npcs):
# airship:
#   ship_class        nearest blueprint class (airships.<class>) by envelope/hull length,
#                     fineness and height/length; livery: that class's default livery
#   hull              {length, beam, depth}: length and beam from the class, depth =
#                     hull_height_to_length x length
#   envelope          {count, length, diameter, gap, offset_x}: length = envelope_to_hull_length
#                     x hull length, diameter = length / envelope_fineness, gap =
#                     gap_to_envelope_diameter x diameter, offset_x = envelope centre ahead of
#                     the hull centre as a fraction of hull length (side view: + is right)
#   ratios            {envelope_to_hull_length, envelope_fineness, envelope_diameter_to_hull_height,
#                     gap_to_envelope_diameter, hull_height_to_length, overall_height_to_length}:
#                     the upper mass (envelope) and the lower mass (hull) are split at the deepest
#                     valley of the silhouette's row-width profile; the gap is the run of rows
#                     around it narrower than 30% of the smaller mass's widest row
#   envelope_on_top   false when the upper mass is much shorter than the lower one (sails, a
#                     superstructure): the split is then not an envelope over a hull
# npc:
#   archetype         nearest blueprint archetype of the region; race: race_human
#   height_cm         the archetype's height; height_over_width: bounding box
#   heads_tall        1 / (top-to-neck share of the height), only when no headwear is detected
#   shoulder_width_cm, hip_width_cm, shoulder_to_hip: widest row below the neck (shoulders and
#                     hanging arms) and the median row at 47-56% of the height
#   hem               none | hip | knee | calf | floor: where the legs part (a central gap in the
#                     rows below 60% of the height); hem_flare = widest row just above the hem
#                     over the hip width; long_garment = hem is knee or lower
#   headwear          none | close_cap_or_hood | brimmed_hat | tall_hat_or_hood | pointed_hood |
#                     horns_or_crest, from the head's height share, its width against the
#                     shoulders and the shape of the topmost rows; headwear_height_cm is the
#                     height above a bare head (0.13 of the figure)
#   silhouette        inverted_wedge | column | bell | hourglass | balanced
#   top_heaviness     share of the mass in the upper half
# prop and env_piece:
#   height_cm, width_cm   region default height; width = height / height_over_width (for an
#                     elongated prop, along and across its main axis)
#   height_over_width bounding box (or length over width along the main axis when elongated)
#   elongated, axis_deg   main axis from PCA; elongated when the axes' ratio is 2.5 or more
#   taper             mean width of the top (or leading) quarter over the bottom (trailing)
#                     quarter: < 1 narrows upwards
#   top_heaviness     share of the mass in the upper (leading) half
#   features          up to 3 bulges along the main axis: {at: 0..1 from the top or leading end,
#                     width: relative to the widest slice}, quantised to 0.05
#   blobs             separate parts in the subject

KIND_KITS = {"npc": "Characters", "prop": "Props", "airship": "Airships", "env_piece": "Environment"}
FALLBACK_DEFAULTS = {
    "airship": {"hull_length_cm": 2600, "envelope_to_hull_length": 1.4, "envelope_fineness": 4.5,
                "envelope_diameter_to_hull_height": 1.6, "gap_to_envelope_diameter": 0.18, "hull_height_to_length": 0.2,
                "beam_to_length": 0.24, "overall_height_to_length": 0.47, "envelope_count": 1},
    "npc": {"height_cm": 180, "heads_tall": 7.75, "shoulder_to_hip": 1.3, "height_over_width": 3.5, "hem_flare": 1.0},
    "prop": {"height_cm": 100, "height_over_width": 1.0, "taper": 1.0, "top_heaviness": 0.5},
    "env_piece": {"height_cm": 600, "height_over_width": 1.2, "taper": 0.85, "top_heaviness": 0.45},
}
# Below this confidence a measured field falls back to the region default.
MIN_FIELD_CONFIDENCE = 0.3
PALETTE_LIGHTNESS_WEIGHT = 0.5
PALETTE_CHROMA_PENALTY = 0.5


def _smooth(values, size):
    return ndimage.uniform_filter1d(np.asarray(values, dtype=np.float64), size=max(1, int(size)), mode="nearest")


def _crop(mask):
    ys, xs = np.nonzero(mask)
    return mask[ys.min():ys.max() + 1, xs.min():xs.max() + 1]


def _row_runs(row, min_gap):
    """(start, end) runs of True in a 1-D bool array, merging gaps shorter than min_gap."""
    padded = np.concatenate([[False], row, [False]])
    edges = np.flatnonzero(padded[1:] != padded[:-1])
    runs = [[int(a), int(b)] for a, b in zip(edges[::2], edges[1::2])]
    merged = []
    for run in runs:
        if merged and run[0] - merged[-1][1] < min_gap:
            merged[-1][1] = run[1]
        else:
            merged.append(run)
    return merged


def _field(value, confidence, default, rule=None, digits=3):
    """A measured field: use it when confident enough (clamped into rule), else the default."""
    entry = {"measured": None if value is None else _round(value, digits), "confidence": _round(confidence, 2)}
    if value is None or confidence < MIN_FIELD_CONFIDENCE:
        entry.update(value=default, source="default")
    elif rule and not rule[0] <= value <= rule[1]:
        entry.update(value=_round(min(max(value, rule[0]), rule[1]), digits), source="clamped", rule=list(rule))
    else:
        entry.update(value=_round(value, digits), source="measured")
    return entry


def measure_airship(mask, silhouette_confidence):
    """Envelope-over-hull measurements of a side-view silhouette (see the propose notes).

    1. The split row is the deepest valley of the row-width profile (smoothed), where a row's
       depth is 1 - width / min(widest row above, widest row below); it must be at least 0.3
       deep to count as two masses.
    2. Each column's vertical runs above the split belong to the envelope and those below to the
       hull (a run crossing the split is cut there). The envelope's diameter is the 95th
       percentile of its per-column thickness; the hull's height is the median thickness over
       its middle half (keel to rail at midships, so castles do not count); the gap is the
       median distance from the envelope's underside to the hull's top over those midships
       columns; lengths are the columns' extents (0.5th to 99.5th percentile).
    Before both steps the silhouette is opened with a horizontal line 4% of the length long,
    which removes what is narrow horizontally (masts, struts, rigging, hanging lines) but keeps
    the horizontally long envelope and hull, so the gap between them reads as empty.
    """
    sub = _crop(mask)
    opened = ndimage.binary_opening(sub, structure=np.ones((1, max(3, int(0.04 * sub.shape[1])))))
    if opened.sum() >= 0.5 * sub.sum():
        sub = _crop(opened)
    h, w = sub.shape
    rows = sub.sum(axis=1).astype(np.float64)
    smooth = _smooth(rows, max(3, h // 40))
    top_max = np.maximum.accumulate(smooth)
    bottom_max = np.maximum.accumulate(smooth[::-1])[::-1]
    depth = 1.0 - smooth / np.maximum(np.minimum(top_max, bottom_max), 1e-9)
    lo, hi = int(0.1 * h), int(0.92 * h)
    framing = 0.6 if ("left" in _touches(mask) or "right" in _touches(mask)) else 1.0
    result = {"height_px": h, "length_px": w, "overall_height_to_length": h / w, "split": False,
              "overall_confidence": silhouette_confidence * framing}
    if hi - lo < 3:
        return result
    y = lo + int(np.argmax(depth[lo:hi]))
    valley_depth = float(depth[y])
    # Each side of the split keeps its largest part and the parts under or over it: an inset
    # (an end view, a second ship) beside the hull is not the hull.
    sub = sub.copy()
    for part in (sub[:y], sub[y:]):
        labels, count = ndimage.label(part, structure=np.ones((3, 3), dtype=bool))
        if count > 1:
            areas = ndimage.sum(part, labels, index=np.arange(1, count + 1))
            boxes = ndimage.find_objects(labels)
            main = int(np.argmax(areas))
            x0, x1 = boxes[main][1].start, boxes[main][1].stop
            for index, box in enumerate(boxes):
                overlap = min(box[1].stop, x1) - max(box[1].start, x0)
                if index != main and overlap < 0.5 * (box[1].stop - box[1].start):
                    part[labels == index + 1] = False
    min_gap = max(2, int(0.01 * h))
    env_top, env_bottom = np.full(w, -1), np.full(w, -1)
    hull_top, hull_bottom = np.full(w, -1), np.full(w, -1)
    for x in range(w):
        for start, end in _row_runs(sub[:, x], min_gap):
            if start < y:
                env_top[x] = start if env_top[x] < 0 else min(env_top[x], start)
                env_bottom[x] = max(env_bottom[x], min(end, y))
            if end > y:
                top = max(start, y)
                hull_top[x] = top if hull_top[x] < 0 else min(hull_top[x], top)
                hull_bottom[x] = max(hull_bottom[x], end)
    env_cols = np.flatnonzero(env_top >= 0)
    hull_cols = np.flatnonzero(hull_top >= 0)
    if env_cols.size < 3 or hull_cols.size < 3:
        return result
    env_x0, env_x1 = np.percentile(env_cols, [0.5, 99.5])
    hull_x0, hull_x1 = np.percentile(hull_cols, [0.5, 99.5])
    env_length, hull_length = env_x1 - env_x0 + 1, hull_x1 - hull_x0 + 1
    diameter = float(np.percentile(env_bottom[env_cols] - env_top[env_cols], 95))
    # Where rigging, nets or a skirt fill the gap the envelope's runs reach down to the split
    # and the thickness above overstates the diameter. The tips then give the axis: the nose and
    # tail sit on it, so the diameter is twice the height of the envelope's crown above them.
    tip = max(1, int(0.03 * env_cols.size))
    tips = np.concatenate([env_cols[:tip], env_cols[-tip:]])
    axis = float(np.mean((env_top[tips] + env_bottom[tips]) / 2.0))
    middle = env_cols[(env_cols >= env_x0 + 0.35 * env_length) & (env_cols <= env_x1 - 0.35 * env_length)]
    crown = float(np.median(env_top[middle])) if middle.size else float(env_top[env_cols].min())
    from_tips = 2.0 * (axis - crown)
    merged = np.mean(env_bottom[env_cols] >= y - 1) > 0.25
    diameter_method = "thickness"
    if merged and from_tips > 0.25 * diameter and diameter > 1.15 * from_tips:
        diameter, diameter_method = from_tips, "tips"
    quarter = (hull_x1 - hull_x0) / 4.0
    mid = hull_cols[(hull_cols >= hull_x0 + quarter) & (hull_cols <= hull_x1 - quarter)]
    mid = mid if mid.size else hull_cols
    hull_height = float(np.median(hull_bottom[mid] - hull_top[mid]))
    both = mid[env_bottom[mid] >= 0]
    gap = float(np.median(np.maximum(hull_top[both] - env_bottom[both], 0))) if both.size else 0.0
    env_area = float(sub[:y].sum())
    hull_area = float(sub[y:].sum())
    balance = 1.0 if min(env_area, hull_area) >= 0.08 * (env_area + hull_area) else 0.5
    split_confidence = silhouette_confidence * float(np.clip((valley_depth - 0.25) / 0.45, 0.0, 1.0)) * balance
    envelope_on_top = env_length >= 0.8 * hull_length
    if not envelope_on_top:
        split_confidence *= 0.5
    result.update(
        split=valley_depth >= 0.3, valley_depth=valley_depth, split_row=y / h, gap_px=gap, envelope_on_top=envelope_on_top,
        diameter_method=diameter_method,
        split_confidence=split_confidence,
        envelope_to_hull_length=env_length / hull_length,
        envelope_fineness=env_length / max(diameter, 1.0),
        envelope_diameter_to_hull_height=diameter / max(hull_height, 1.0),
        gap_to_envelope_diameter=gap / max(diameter, 1.0),
        hull_height_to_length=hull_height / max(hull_length, 1.0),
        envelope_offset_x=((env_x0 + env_x1) - (hull_x0 + hull_x1)) / 2.0 / max(hull_length, 1.0),
    )
    return result


def _touches(mask):
    ys, xs = np.nonzero(mask)
    h, w = mask.shape
    return [side for side, hit in (("left", xs.min() <= 1), ("top", ys.min() <= 1), ("right", xs.max() >= w - 2),
                                   ("bottom", ys.max() >= h - 2)) if hit]


def measure_figure(mask, silhouette_confidence):
    """Front-view figure measurements (see the propose notes).

    - shoulders: the widest filled row at 14-32% of the height (shoulders and upper arms);
    - hips: the median row width at 45-64% of the height; where the arms hang clear of the
      body (three runs or more) only the central run counts, otherwise the whole row (arms
      included, so a broad-shouldered figure with arms at its sides under-reads its taper);
    - neck: the deepest valley of the row widths at 9-20% of the height (a 6.5 to 9 heads tall
      figure, with room for headwear), relative to the widest rows above and below it; without a
      valley at least 0.15 deep (long hair, a hood, a gorget) the head's size is unknown and
      heads_tall falls back to the default;
    - headwear from the head region (top to neck, or the top 16% without a neck): two or more
      separate runs in most of the top 3% of rows mean horns or a crest (hair strands part
      lower down); a head region at least 0.75 of the
      shoulders wide with its widest row in its upper part and narrower below (a brim over a
      face, not hair spreading downwards) a brimmed hat; a head over 17% of the height a tall
      hat or hood (pointed
      when its top 3% is under 0.3 of its width);
    - hem: where the legs part below 60% of the height (a gap near the row's centre, held
      over 4% of the height); hem_flare: the widest row just above the hem over the hip width.
    """
    touches = _touches(mask)
    sub = _crop(mask)
    h, w = sub.shape
    rows = sub.sum(axis=1).astype(np.float64)
    extents = np.zeros(h)
    for i, row in enumerate(sub):
        xs = np.flatnonzero(row)
        if xs.size:
            extents[i] = xs[-1] - xs[0] + 1
    smooth = _smooth(rows, max(3, h // 60))
    t = (np.arange(h) + 0.5) / h
    plausible = 1.0 if 2.0 <= h / w <= 6.5 else 0.35
    base = silhouette_confidence * plausible * (0.5 if "top" in touches else 1.0)
    result = {"height_over_width": h / w, "touches": touches, "base_confidence": base}

    shoulder_w = float(smooth[(t >= 0.14) & (t <= 0.32)].max())
    min_gap = max(2, int(0.02 * w))
    hips = []
    for row_index in np.flatnonzero((t >= 0.45) & (t <= 0.64)):
        runs = _row_runs(sub[row_index], min_gap)
        if len(runs) >= 3:
            # Arms hang clear of the body: keep the run nearest the figure's centre line.
            centre = w / 2.0
            hips.append(min((abs((a + b) / 2.0 - centre), b - a) for a, b in runs)[1])
        elif runs:
            hips.append(float(rows[row_index]))
    hip_w = float(np.median(hips)) if hips else float(np.median(smooth[(t >= 0.58) & (t <= 0.64)]))
    upper = np.flatnonzero(t <= 0.35)
    above_max = np.maximum.accumulate(smooth[upper])
    below_max = np.maximum.accumulate(smooth[upper][::-1])[::-1]
    neck_depth_all = 1.0 - smooth[upper] / np.maximum(np.minimum(above_max, below_max), 1e-9)
    band = np.flatnonzero((t[upper] >= 0.09) & (t[upper] <= 0.2))
    i_neck = int(band[np.argmax(neck_depth_all[band])])
    neck_depth = float(neck_depth_all[i_neck])
    has_neck = neck_depth >= 0.15
    head_fraction = float(t[i_neck]) if has_neck else None
    head_end = i_neck if has_neck else int(0.16 * h)
    head_w = float(extents[:head_end + 1].max())
    head_confidence = base * (float(np.clip((neck_depth - 0.1) / 0.3, 0.0, 1.0)) if has_neck else 0.0)
    top_rows = sub[: max(3, int(0.03 * h))]
    multi = np.mean([len(_row_runs(r, min_gap)) >= 2 for r in top_rows if r.any()]) if top_rows.any() else 0.0
    top_w = float(extents[: max(2, int(0.03 * h))].mean())
    head_to_shoulder = head_w / max(shoulder_w, 1e-9)
    tall = head_fraction is not None and head_fraction > 0.17
    if multi >= 0.5 and head_w >= 0.4 * shoulder_w:
        headwear = "horns_or_crest"
    elif (head_to_shoulder >= 0.75 and (head_fraction is None or head_fraction <= 0.2)
          and int(np.argmax(extents[:head_end + 1])) <= 0.6 * head_end
          and extents[int(0.85 * head_end)] < 0.75 * head_w):
        headwear = "brimmed_hat"
    elif tall:
        headwear = "pointed_hood" if top_w < 0.3 * head_w else "tall_hat_or_hood"
    elif head_fraction is not None and (head_fraction > 0.145 or head_to_shoulder >= 0.6):
        headwear = "close_cap_or_hood"
    else:
        headwear = "none" if has_neck else "unknown"
    headwear_confidence = base * (0.8 if headwear in ("horns_or_crest", "brimmed_hat") else 1.0 if has_neck else 0.2)

    # Where do the legs part? A gap near the row's centre of mass, held over 4% of the height.
    centre_tolerance = 0.15 * w
    legs = np.zeros(h, dtype=bool)
    for row_index in range(int(0.6 * h), h):
        row = sub[row_index]
        xs = np.flatnonzero(row)
        if xs.size == 0:
            continue
        centre = xs.mean()
        runs = _row_runs(row, min_gap)
        legs[row_index] = any(abs((a[1] + b[0]) / 2 - centre) < centre_tolerance for a, b in zip(runs, runs[1:]))
    window = max(2, int(0.04 * h))
    held = _smooth(legs.astype(np.float64), window) >= 0.7
    parted = np.flatnonzero(held[int(0.6 * h):])
    hem_t = float(t[int(0.6 * h) + parted[0]]) if parted.size else 1.0
    hem = "floor" if hem_t > 0.9 else "calf" if hem_t > 0.78 else "knee" if hem_t > 0.68 else "hip" if hem_t > 0.62 else "none"
    above = (t >= max(0.5, hem_t - 0.08)) & (t <= min(hem_t, 0.97))
    hem_w = float(smooth[above].max()) if above.any() else hip_w
    hem_confidence = base * (0.35 if "bottom" in touches else 1.0)
    result.update(
        head_fraction=head_fraction if head_fraction is not None else float(t[head_end]), has_neck=has_neck,
        neck_depth=neck_depth, head_confidence=head_confidence, head_to_shoulder=head_to_shoulder,
        headwear=headwear, headwear_confidence=headwear_confidence,
        headwear_extra_fraction=max(0.0, (head_fraction or 0.0) - 0.13),
        shoulder_over_height=shoulder_w / h, hip_over_height=hip_w / h, shoulder_to_hip=shoulder_w / max(hip_w, 1e-9),
        hem=hem, hem_t=hem_t, hem_flare=hem_w / max(hip_w, 1e-9), hem_over_height=hem_w / h, hem_confidence=hem_confidence,
        top_heaviness=float(rows[: h // 2].sum() / max(rows.sum(), 1.0)),
    )
    return result


def measure_object(shape, silhouette_confidence):
    """Prop / environment-piece measurements from the index-style shape record."""
    elongated = shape["elongation"] >= 2.5
    if elongated:
        profile = np.array(shape["axis_profile"])
        aspect = shape.get("axis_aspect", shape["elongation"])
    else:
        profile = np.array(shape["row_profile"])
        aspect = shape["height_over_width"]
    quarter = max(1, len(profile) // 4)
    taper = float(profile[:quarter].mean() / max(profile[-quarter:].mean(), 1e-6))
    half = len(profile) // 2
    top_heaviness = float(profile[:half].sum() / max(profile.sum(), 1e-6)) if elongated else shape["upper_mass_share"]
    features = []
    smooth = _smooth(profile, 3)
    for i in range(1, len(smooth) - 1):
        if smooth[i] >= smooth[i - 1] and smooth[i] > smooth[i + 1]:
            left, right = smooth[:i].min(), smooth[i + 1:].min()
            if smooth[i] - max(left, right) >= 0.12:
                features.append({"at": round(round((i + 0.5) / len(smooth) / 0.05) * 0.05, 2), "width": round(round(float(profile[i]) / 0.05) * 0.05, 2)})
    features = sorted(features, key=lambda f: -f["width"])[:3]
    plausible = 1.0 if shape["area_share"] >= 0.02 else 0.5
    return {"elongated": elongated, "axis_deg": shape["main_axis_deg"], "aspect": aspect, "taper": taper,
            "top_heaviness": top_heaviness, "features": sorted(features, key=lambda f: f["at"]),
            "blobs": shape.get("subject_blobs", 1), "confidence": silhouette_confidence * plausible}


def _region_defaults(bp, region, kind):
    defaults = dict(FALLBACK_DEFAULTS[kind])
    if bp is not None and region in bp.regions:
        defaults.update(bp.regions[region].get("proposal_defaults", {}).get(kind, {}))
    return defaults


def default_region(kind, tags):
    if "undead" in tags:
        return "undead"
    if kind == "airship" or "airship" in tags:
        return "galeport"
    if {"portal", "mystic", "demon"} & set(tags):
        return "cult"
    if {"forest", "beast", "mountain"} & set(tags):
        return "vale_wilds"
    return "millhaven"


def _value_shift(swatches, target):
    """The lightness lift that moves a palette's share-weighted median L up to the region's
    value-key median (0 to +0.25): the reference's colour story is kept (relative values, hues,
    chroma) but re-keyed before matching, since a dark painting's colours are lit and shaded while
    families are albedos. Palettes already lighter than the key are left alone (a white clay
    render or a pale backdrop is closer to albedo than to a darkened scene)."""
    ordered = sorted(swatches, key=lambda s: s["lab"][0])
    shares = np.cumsum([s["share"] for s in ordered])
    median = ordered[int(np.searchsorted(shares, shares[-1] / 2.0))]["lab"][0]
    return float(np.clip(target - median, 0.0, 0.25))


def match_palette(analysis, bp, region, kind=None):
    """Map a reference's palette to the region's families by role: {role: evidence dict}.

    Roles primary, secondary, accent, metal and glow come from the reference (subject palette
    when the silhouette is usable, else the whole image), value-shifted to the region's key
    (_value_shift); shadow is always the region's default. Near-black and blank near-white
    entries (backdrops, deep shadow) are skipped unless nothing else is left.
    """
    swatches = analysis.get("subject_palette") or analysis["palette"]
    usable = [s for s in swatches if 0.18 <= s["lab"][0] <= 0.97 or math.hypot(s["lab"][1], s["lab"][2]) >= 0.03]
    usable = usable or list(swatches)
    target = bp.regions[region].get("value_key", {}).get("median", 0.45)
    shift = _value_shift(usable, target)
    usable = [dict(s, lab=[min(max(s["lab"][0] + shift, 0.0), 1.0), s["lab"][1], s["lab"][2]], original_lab=s["lab"]) for s in usable]
    families = bp.region_families(region)
    if kind == "npc":
        # Characters also wear the families made for people (skin, hair, cloth, leather).
        families += [f for f in bp.families.values() if "character" in f.tags and f not in families]
    elif kind == "airship":
        # Ships are built from the liveries' families, not from the city's streets and walls.
        livery_families = {name for entry in bp.airships.values() if entry.get("kind") == "livery"
                           for name in entry.get("slots", {}).values()}
        ship = [f for f in families if "airship" in f.tags or f.name in livery_families]
        families = ship or families
    surfaces = [f for f in families if not f.is_emissive and "hair" not in f.tags]
    metals = [f for f in surfaces if f.is_metal or f.name.startswith(("Metal_", "Copper_"))]
    non_metals = [f for f in surfaces if f not in metals]
    glows = [f for f in families if f.is_emissive]
    defaults = bp.regions[region].get("default_families", {})

    def best(lab, candidates, exclude=()):
        pool = [f for f in candidates if f.name not in exclude] or list(candidates)
        if not pool:
            return None, None
        if all(f.is_emissive for f in pool):
            labs = np.array([color.linear_to_oklab(np.array(f.emissive) / max(max(f.emissive), 1e-6)) for f in pool])
        else:
            labs = np.array([f.base_color_oklab for f in pool])
        costs = color.match_cost(lab, labs, PALETTE_LIGHTNESS_WEIGHT, PALETTE_CHROMA_PENALTY)
        index = int(np.argmin(costs))
        return pool[index], float(costs[index])

    chosen = {}

    def record(role, swatch, family, cost, source):
        chosen[role] = {"reference_hex": swatch["hex"] if swatch else None, "share": swatch["share"] if swatch else None,
                        "matched_as": color.oklab_to_hex(swatch["lab"]) if swatch else None,
                        "family": family.name if family else defaults.get(role),
                        "family_hex": family.base_color_hex if family else None,
                        "cost": _round(cost, 3) if cost is not None else None, "source": source}

    def chroma(s):
        return math.hypot(s["lab"][1], s["lab"][2])

    ordered = sorted(usable, key=lambda s: -s["share"])
    primary = ordered[0]
    family, cost = best(primary["lab"], surfaces)
    record("primary", primary, family, cost, "matched")
    secondary = next((s for s in ordered[1:] if color.delta_e(s["lab"], primary["lab"]) >= 0.06), None)
    if secondary:
        family, cost = best(secondary["lab"], surfaces, exclude={chosen["primary"]["family"]})
        record("secondary", secondary, family, cost, "matched")
    else:
        record("secondary", None, bp.families.get(defaults.get("secondary")), None, "default")
    taken = {chosen["primary"]["family"], chosen["secondary"]["family"]}
    accents = [s for s in ordered[1:] if chroma(s) >= 0.04 and s is not secondary]
    if accents:
        accent = max(accents, key=lambda s: chroma(s) * math.sqrt(s["share"]))
        family, cost = best(accent["lab"], non_metals, exclude=taken)
        record("accent", accent, family, cost, "matched")
    else:
        record("accent", None, bp.families.get(defaults.get("accent")), None, "default")
    metal_hit = None
    for swatch in ordered:
        family, cost = best(swatch["lab"], metals)
        if family is not None and cost <= 0.12 and (metal_hit is None or cost < metal_hit[2]):
            metal_hit = (swatch, family, cost)
    if metal_hit:
        record("metal", metal_hit[0], metal_hit[1], metal_hit[2], "matched")
    else:
        record("metal", None, bp.families.get(defaults.get("metal")), None, "default")
    bright = [s for s in swatches if s["lab"][0] >= 0.7 and chroma(s) >= 0.08]
    bright = [dict(s, original_lab=s["lab"]) for s in bright]
    if bright and glows:
        glow = max(bright, key=lambda s: chroma(s))
        family, cost = best(glow["lab"], glows)
        record("glow", glow, family, cost, "matched")
    else:
        record("glow", None, bp.families.get(defaults.get("glow")), None, "default")
    record("shadow", None, bp.families.get(defaults.get("shadow")), None, "default")
    chosen["_value_shift"] = _round(shift, 3)
    return chosen


def _nearest_class(bp, ratios):
    """The blueprint ship class whose proportions are nearest to the measured ratios."""
    best, best_distance = None, None
    for name, data in bp.airships.items():
        if data.get("kind") != "class":
            continue
        size, env = data["size"], data["envelope"]
        theirs = {"envelope_to_hull_length": env["length_cm"] / size["hull_length_cm"],
                  "envelope_fineness": env["length_cm"] / env["diameter_cm"],
                  "overall_height_to_length": size["height_cm"] / size["loa_cm"]}
        distance = sum(math.log(max(ratios[k], 1e-3) / theirs[k]) ** 2 for k in theirs if ratios.get(k))
        if best is None or distance < best_distance:
            best, best_distance = name, distance
    return best


def _brief_rule(bp, key):
    for data in bp.airships.values():
        if data.get("kind") == "brief":
            value = data.get("proportions", {}).get(key)
            if isinstance(value, list):
                return value
    return None


def _propose_airship(mask, analysis, bp, defaults, notes):
    sil = analysis["silhouette"]
    m = measure_airship(mask, sil["confidence"])
    split_c = m.get("split_confidence", 0.0) if m.get("split") else 0.0
    fields = {
        "overall_height_to_length": _field(m["overall_height_to_length"], m["overall_confidence"], defaults["overall_height_to_length"], _brief_rule(bp, "overall_height_to_length")),
        "envelope_to_hull_length": _field(m.get("envelope_to_hull_length"), split_c, defaults["envelope_to_hull_length"], _brief_rule(bp, "envelope_to_hull_length")),
        "envelope_fineness": _field(m.get("envelope_fineness"), split_c, defaults["envelope_fineness"], _brief_rule(bp, "envelope_fineness")),
        "envelope_diameter_to_hull_height": _field(m.get("envelope_diameter_to_hull_height"), split_c, defaults["envelope_diameter_to_hull_height"], _brief_rule(bp, "envelope_diameter_to_hull_height")),
        "gap_to_envelope_diameter": _field(m.get("gap_to_envelope_diameter"), split_c, defaults["gap_to_envelope_diameter"], _brief_rule(bp, "gap_to_envelope_diameter")),
        "hull_height_to_length": _field(m.get("hull_height_to_length"), split_c, defaults["hull_height_to_length"], _brief_rule(bp, "hull_height_to_length")),
        "envelope_offset_x": _field(m.get("envelope_offset_x"), split_c, 0.0, [-0.1, 0.1]),
    }
    ratios = {k: v["value"] for k, v in fields.items() if k != "envelope_offset_x"}
    ship_class = _nearest_class(bp, ratios) if bp.airships else defaults.get("ship_class")
    cls = bp.airships.get(ship_class, {})
    hull_length = cls.get("size", {}).get("hull_length_cm", defaults["hull_length_cm"])
    beam_ratio = cls["size"]["beam_cm"] / cls["size"]["hull_length_cm"] if cls else defaults["beam_to_length"]
    env_length = ratios["envelope_to_hull_length"] * hull_length
    env_diameter = env_length / ratios["envelope_fineness"]
    params = {
        "ship_class": ship_class,
        "livery": cls.get("livery"),
        "hull": {"length": round(hull_length), "beam": round(beam_ratio * hull_length), "depth": round(ratios["hull_height_to_length"] * hull_length)},
        "envelope": {"count": cls.get("envelope", {}).get("count", defaults["envelope_count"]), "length": round(env_length),
                     "diameter": round(env_diameter), "gap": round(ratios["gap_to_envelope_diameter"] * env_diameter),
                     "offset_x": fields["envelope_offset_x"]["value"]},
        "ratios": {k: _round(v, 3) for k, v in ratios.items()},
        "envelope_on_top": bool(m.get("envelope_on_top", True)),
    }
    d_over_h = env_diameter / max(params["hull"]["depth"], 1)
    rule = _brief_rule(bp, "envelope_diameter_to_hull_height")
    if rule and not rule[0] <= d_over_h <= rule[1]:
        notes.append(f"After clamping, envelope diameter / hull depth is {d_over_h:.2f}, outside the brief's {rule[0]}-{rule[1]}; adjust the depth or the fineness.")
    if m.get("split"):
        notes.append(f"Envelope/hull split at {m['split_row']:.0%} of the height (valley depth {m['valley_depth']:.2f}, gap {m['gap_px']:.0f} px, "
                     f"envelope diameter from its {m['diameter_method']}); "
                     f"split confidence {split_c:.2f}.")
    else:
        notes.append("No envelope/hull split found in the silhouette: the split ratios are the region defaults.")
    if not m.get("envelope_on_top", True):
        notes.append("The upper mass is much shorter than the lower one (sails or a superstructure?), so it may not be an envelope.")
    notes.append(f"Nearest ship class: {ship_class}; hull length and beam come from it (a side view cannot give the beam).")
    return params, fields


def _nearest_archetype(bp, region, measured):
    hem_index = {name: i for i, name in enumerate(("none", "hip", "knee", "calf", "floor"))}
    best, best_distance = None, None
    for name, data in bp.characters.items():
        if data.get("kind") != "archetype" or (data.get("regions") and region not in data["regions"]):
            continue
        distance = (math.log(measured["shoulder_to_hip"] / data["shoulder_to_hip"])) ** 2
        distance += 0.08 * (hem_index[measured["hem"]] - hem_index.get(data["hem"], 0)) ** 2
        distance += 0.5 * (math.log(measured["hem_flare"] / data.get("hem_flare", 1.0))) ** 2
        if best is None or distance < best_distance:
            best, best_distance = name, distance
    return best


def _silhouette_label(shoulder_to_hip, hem_flare, long_garment):
    if shoulder_to_hip >= 1.5 and hem_flare < 1.3:
        return "inverted_wedge"
    if long_garment and hem_flare >= 1.3:
        return "bell" if shoulder_to_hip < 1.3 else "hourglass"
    if shoulder_to_hip < 1.2 and hem_flare < 1.2:
        return "column"
    return "balanced"


def _propose_npc(mask, analysis, bp, region, defaults, notes):
    sil = analysis["silhouette"]
    m = measure_figure(mask, sil["confidence"])
    base = m["base_confidence"]
    fields = {
        "height_over_width": _field(m["height_over_width"], base, defaults["height_over_width"], [1.8, 6.5]),
        "shoulder_to_hip": _field(m["shoulder_to_hip"], base, defaults["shoulder_to_hip"], [0.9, 2.2]),
        "hem_flare": _field(m["hem_flare"], m["hem_confidence"], defaults["hem_flare"], [0.6, 2.5]),
        "top_heaviness": _field(m["top_heaviness"], base, 0.5, [0.3, 0.75]),
    }
    hem = m["hem"] if m["hem_confidence"] >= MIN_FIELD_CONFIDENCE else "none"
    headwear = m["headwear"] if m["headwear_confidence"] >= MIN_FIELD_CONFIDENCE and m["headwear"] != "unknown" else "none"
    measured_heads = 1.0 / m["head_fraction"] if (m["has_neck"] and headwear == "none") else None
    fields["heads_tall"] = _field(measured_heads, m["head_confidence"] if measured_heads else 0.0, defaults["heads_tall"], [6.5, 8.5], 2)
    fields["head_to_shoulder"] = _field(m["head_to_shoulder"], m["head_confidence"], 0.45, [0.25, 1.2])
    shoulder_to_hip = fields["shoulder_to_hip"]["value"]
    hem_flare = fields["hem_flare"]["value"]
    long_garment = hem in ("knee", "calf", "floor")
    archetype = _nearest_archetype(bp, region, {"shoulder_to_hip": shoulder_to_hip, "hem": hem, "hem_flare": hem_flare}) or defaults.get("archetype")
    height = bp.characters.get(archetype, {}).get("height_cm", defaults["height_cm"])
    shoulder_over_height = m["shoulder_over_height"] if base >= MIN_FIELD_CONFIDENCE else 1.0 / defaults["height_over_width"]
    shoulder_cm = shoulder_over_height * height
    params = {
        "archetype": archetype,
        "race": "race_human",
        "height_cm": height,
        "height_over_width": fields["height_over_width"]["value"],
        "heads_tall": fields["heads_tall"]["value"],
        "shoulder_width_cm": round(shoulder_cm, 1),
        "hip_width_cm": round(shoulder_cm / shoulder_to_hip, 1),
        "shoulder_to_hip": shoulder_to_hip,
        "hem": hem,
        "hem_flare": hem_flare,
        "hem_width_cm": round(shoulder_cm / shoulder_to_hip * hem_flare, 1),
        "long_garment": long_garment,
        "headwear": headwear,
        "headwear_height_cm": round(m["headwear_extra_fraction"] * height, 1) if headwear not in ("none", "brimmed_hat") else 0.0,
        "silhouette": _silhouette_label(shoulder_to_hip, hem_flare, long_garment),
        "top_heaviness": fields["top_heaviness"]["value"],
    }
    fields["hem"] = {"value": hem, "measured": m["hem"], "confidence": _round(m["hem_confidence"], 2),
                     "source": "measured" if hem == m["hem"] else "default", "legs_part_at": _round(m["hem_t"], 3)}
    fields["headwear"] = {"value": headwear, "measured": m["headwear"], "confidence": _round(m["headwear_confidence"], 2),
                          "source": "measured" if headwear == m["headwear"] else "default", "head_fraction": _round(m["head_fraction"], 3)}
    neck = (f"neck at {m['head_fraction']:.0%} of the height (depth {m['neck_depth']:.2f})" if m["has_neck"]
            else "no neck valley (hair, hood or gorget), so the head's size is unknown")
    notes.append(f"Front view assumed: {neck}; legs part at {m['hem_t']:.0%}. "
                 f"Nearest {region} archetype: {archetype}; its height sets the scale.")
    if "bottom" in m["touches"]:
        notes.append("The figure is cut off at the bottom of the frame: the hem and the height ratio are unreliable.")
    return params, fields


def _propose_object(analysis, kind, defaults, notes):
    sil = analysis["silhouette"]
    m = measure_object(sil, sil["confidence"])
    c = m["confidence"]
    fields = {
        "height_over_width": _field(m["aspect"], c, defaults["height_over_width"], [0.1, 15.0]),
        "taper": _field(m["taper"], c, defaults["taper"], [0.05, 5.0]),
        "top_heaviness": _field(m["top_heaviness"], c, defaults["top_heaviness"], [0.1, 0.9]),
    }
    height = defaults["height_cm"]
    aspect = fields["height_over_width"]["value"]
    params = {
        "height_cm": height,
        "width_cm": round(height / aspect, 1),
        "depth_cm": round(height / aspect, 1),
        "height_over_width": aspect,
        "elongated": m["elongated"],
        "axis_deg": m["axis_deg"],
        "taper": fields["taper"]["value"],
        "top_heaviness": fields["top_heaviness"]["value"],
        "features": m["features"] if c >= MIN_FIELD_CONFIDENCE else [],
        "blobs": m["blobs"],
    }
    if m["elongated"]:
        notes.append(f"Elongated subject (main axis {m['axis_deg']:.0f} degrees): height_cm is the length along the axis, "
                     "width across it; taper and features run from the top (or left) end.")
    notes.append("Depth is not measurable from one view: depth_cm repeats the width.")
    return params, fields


def propose(image, kind, region=None, root=None, bp=None):
    """A draft spec (dict) for `kind` from one reference image; also returns the subject mask
    and the analysed RGB (local review previews only)."""
    from sgde.blueprint import load_blueprint, pascal

    if kind not in KINDS:
        raise ValueError(f"kind must be one of {', '.join(KINDS)}")
    path = resolve_image(image, root)
    root_dir = Path(root) if root else paths.SOURCES_DIR
    try:
        relative = path.resolve().relative_to(root_dir.resolve()).as_posix()
    except ValueError:
        relative = path.name
    tags = folder_tags(relative)
    bp = bp or load_blueprint()
    region = region or default_region(kind, tags)
    if region not in bp.regions:
        raise KeyError(f"unknown region {region!r}; known: {', '.join(sorted(bp.regions))}")
    analysis, mask, rgb = analyse_file(path, keep_mask=True)
    sil = analysis["silhouette"]
    defaults = _region_defaults(bp, region, kind)
    notes = [f"Draft from 'sgde refs propose' ({sil['reliability']} silhouette, confidence {sil['confidence']:.2f}, method {sil['method']}); edit before building."]
    if not mask.any():
        notes.append("No subject could be separated from the background: every shape field is a region default.")
        mask = np.ones_like(mask)
        analysis["silhouette"].update(confidence=0.0, **shape_of(mask))
    if kind == "airship":
        params, fields = _propose_airship(mask, analysis, bp, defaults, notes)
    elif kind == "npc":
        params, fields = _propose_npc(mask, analysis, bp, region, defaults, notes)
    else:
        params, fields = _propose_object(analysis, kind, defaults, notes)
    palette = match_palette(analysis, bp, region, kind)
    defaulted = sorted(k for k, v in fields.items() if v.get("source") == "default")
    if defaulted:
        notes.append(f"Region defaults used for: {', '.join(defaulted)}.")
    clamped = sorted(k for k, v in fields.items() if v.get("source") == "clamped")
    if clamped:
        notes.append(f"Measured but pulled into the blueprint's range: {', '.join(clamped)}.")
    params["_measured"] = fields
    params["_palette"] = palette
    digest = file_hash(path)
    stem = re.sub(r"_+", "_", re.sub(r"[^A-Za-z0-9]+", "_", unicodedata.normalize("NFKD", path.stem).encode("ascii", "ignore").decode("ascii"))).strip("_")
    stem = re.sub(r"^(\d+x\d+_\d+_|resize_)", "", stem, flags=re.IGNORECASE)[:40].strip("_") or digest[:8]
    spec = {
        "kind": kind,
        "name": f"{pascal(kind)}_{stem[:1].upper()}{stem[1:]}",
        "kit": f"{pascal(region)}_{KIND_KITS[kind]}",
        "seed": int(digest[:8], 16) % 2147483647,
        "params": params,
        "palette_roles": {role: palette[role]["family"] for role in ("primary", "secondary", "accent", "metal", "glow", "shadow")},
        "inspired_by": [relative],
        "notes": " ".join(notes),
    }
    return spec, mask, rgb


def render_proposal_preview(spec, mask, rgb, out_path):
    """A local review image: the reference with its subject outline, the measured bands and
    the matched families as swatches. Third-party pixels: local review only."""
    image = Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8))
    h, w = mask.shape
    canvas = Image.new("RGB", (w + 260, max(h, 330)), (24, 24, 27))
    canvas.paste(image, (0, 0))
    draw = ImageDraw.Draw(canvas)
    outline = mask & ~ndimage.binary_erosion(mask)
    ys, xs = np.nonzero(outline)
    for y, x in zip(ys[::1], xs[::1]):
        canvas.putpixel((int(x), int(y)), (255, 0, 255))
    if mask.any():
        my, mx = np.nonzero(mask)
        draw.rectangle([int(mx.min()), int(my.min()), int(mx.max()), int(my.max())], outline=(255, 220, 0))
        measured = spec["params"].get("_measured", {})
        top, height = int(my.min()), int(my.max() - my.min() + 1)
        marks = []
        if spec["kind"] == "npc":
            marks = [("neck", measured.get("headwear", {}).get("head_fraction")), ("legs", measured.get("hem", {}).get("legs_part_at"))]
        for label, frac in marks:
            if frac is not None:
                y = top + int(frac * height)
                draw.line([int(mx.min()), y, int(mx.max()), y], fill=(0, 255, 255))
                draw.text((int(mx.max()) + 2, y - 6), label, fill=(0, 255, 255))
    font = _font(12)
    x0, y = w + 10, 8
    draw.text((x0, y), spec["name"][:34], fill=(235, 230, 220), font=font)
    y += 20
    bp_families = None
    try:
        from sgde.blueprint import load_blueprint
        bp_families = load_blueprint().families
    except Exception:  # noqa: BLE001 - the preview still renders without swatches
        bp_families = {}
    for role, family in spec["palette_roles"].items():
        evidence = spec["params"]["_palette"].get(role, {})
        ref = evidence.get("reference_hex")
        if ref:
            draw.rectangle([x0, y, x0 + 20, y + 16], fill=tuple(int(v * 255) for v in color.hex_to_srgb(ref)))
        fam = bp_families.get(family)
        if fam:
            draw.rectangle([x0 + 24, y, x0 + 44, y + 16], fill=tuple(int(v * 255) for v in color.hex_to_srgb(fam.base_color_hex)))
        draw.text((x0 + 50, y + 2), f"{role}: {family}", fill=(200, 196, 188), font=_font(11))
        y += 22
    y += 6
    for key, value in spec["params"].items():
        if key.startswith("_") or isinstance(value, (dict, list)):
            continue
        draw.text((x0, y), f"{key}: {value}"[:40], fill=(170, 168, 160), font=_font(11))
        y += 14
    draw.text((4, max(h, 330) - 14), "local review only (third-party reference)", fill=(200, 120, 90), font=_font(10))
    out_path = Path(out_path)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(out_path)
    return out_path


def _cmd_propose(args):
    if args.max_side:
        check_image_size(resolve_image(args.image, args.root), args.max_side)
    spec, mask, rgb = propose(args.image, args.kind, args.region, args.root)
    out = Path(args.out) if args.out else references_dir() / "proposals" / f"{spec['name']}.json"
    write_json(out, spec)
    preview = render_proposal_preview(spec, mask, rgb, out.with_suffix(".png")) if args.preview else None
    if args.json:
        print(json.dumps({"spec_path": str(out), "preview_path": str(preview) if preview else None, "spec": spec},
                         indent=1, ensure_ascii=False))
        return 0
    print(f"{spec['kind']} draft {spec['name']} ({spec['kit']}) -> {out}")
    for line in spec["notes"].split(". "):
        if line:
            print(f"  {line.rstrip('.')}.")
    if preview:
        print(f"  preview (local review only) -> {preview}")
    return 0


def register(subparsers):
    refs = subparsers.add_parser("refs", help="analyse the reference images and draft specs from them")
    commands = refs.add_subparsers(dest="refs_command", metavar="<refs command>")

    index = commands.add_parser("index", help="analyse every reference image (cached by file hash) into index.json")
    index.add_argument("--root", help=f"reference image folder (default {paths.SOURCES_DIR})")
    index.add_argument("--jobs", type=int, default=None, help="worker processes (default: CPU count - 1)")
    index.add_argument("--out-dir", help="output folder (default <design dir>/references)")
    index.set_defaults(func=_cmd_index)

    show = commands.add_parser("show", help="print one image's analysis")
    show.add_argument("image", help="image path (absolute, or relative to the reference root)")
    show.add_argument("--root", help="reference root for relative paths and tags")
    show.add_argument("--json", action="store_true", help="print the raw analysis as JSON")
    show.add_argument("--max-side", type=int, default=0, help="refuse images wider or taller than this many pixels (read from the header, before decoding)")
    show.add_argument("--mask", help="also write the subject mask here as a black-and-white PNG (analyses afresh)")
    show.set_defaults(func=_cmd_show)

    board = commands.add_parser("board", help="contact sheet of a folder or tag, with palettes and value bars")
    board.add_argument("selector", help="folder path (e.g. Ships/Ariship) or tag (e.g. airship, undead); 'all' for everything")
    board.add_argument("--out", help="output PNG (default <design dir>/references/boards/<selector>.png)")
    board.add_argument("--limit", type=int, default=0, help="at most this many images, evenly spread (default all)")
    board.add_argument("--columns", type=int, default=None, help="thumbnails per row")
    board.set_defaults(func=_cmd_board)

    stats = commands.add_parser("stats", help="per-folder aggregate value key, saturation and palette (markdown)")
    stats.add_argument("--depth", type=int, default=1, help="folder depth to group by (default 1)")
    stats.add_argument("--min-count", type=int, default=1, help="skip groups with fewer images")
    stats.add_argument("--out", help="write the markdown here instead of printing it")
    stats.add_argument("--json", help="also write the aggregate statistics as JSON here")
    stats.set_defaults(func=_cmd_stats)

    propose = commands.add_parser("propose", help="draft an SGDE spec from one reference image")
    propose.add_argument("image", help="image path (absolute, or relative to the reference root)")
    propose.add_argument("--kind", required=True, choices=KINDS)
    propose.add_argument("--region", help="blueprint region whose families and defaults to use")
    propose.add_argument("--out", help="output spec JSON (default <design dir>/references/proposals/<name>.json)")
    propose.add_argument("--root", help="reference root for relative paths and tags")
    propose.add_argument("--preview", action="store_true", help="also write <out>.png: the outline and matched families (local review only)")
    propose.add_argument("--max-side", type=int, default=0, help="refuse images wider or taller than this many pixels (read from the header, before decoding)")
    propose.add_argument("--json", action="store_true", help="print {spec_path, preview_path, spec} as JSON instead of the summary")
    propose.set_defaults(func=_cmd_propose)

    refs.set_defaults(func=lambda args: refs.print_help() or 2)
