"""
Shared tiling maps for the v2 surface masters (M_SG_Surface, M_SG_Kit), in plain Python.

import_art.py writes them into <art root>/Source/Shared on the "textures" step when they are
missing, then imports them (the editor's Python has no numpy or Pillow, hence the plain loops).
All three are periodic, so they tile without seams, and deterministic (fixed seeds):

    T_SG_Macro.png         256 px, linear RGB, one tile per MacroTileCm (10 m by default):
                           R broad brightness swings (1-2 per tile), G mid-size blotches (about
                           2 m: hue shift, anti-tiling mask, moss), B fine variation (roughness).
    T_SG_Grunge.png        512 px, linear RGB, one tile per GrungeTileCm (1.5 m): R fine
                           breakup noise (edge wear), G dirt blotches (cavity grime, puddles),
                           B vertical streaks.
    T_SG_DetailNormal.png  512 px tangent-space normal map, one tile per DetailTileCm (25 cm):
                           fine isotropic grain for close-up relief, faded out by distance.

Each channel is stretched to 0..1 around a mean of about 0.5, so "value - 0.5" terms in the
material graph average to nothing.

Command line (for previews and tests): python3 shared_maps.py <output folder>
"""

import math
import os
import random
import struct
import sys
import zlib

MAPS = ("T_SG_Macro", "T_SG_Grunge", "T_SG_DetailNormal")


def _lattice(cells_x, cells_y, seed):
    rng = random.Random(seed)
    return [[rng.random() for _ in range(cells_x)] for _ in range(cells_y)]


def _smooth(t):
    return t * t * (3.0 - 2.0 * t)


def value_noise(width, height, cells_x, cells_y, seed):
    """Periodic value noise (smoothstep-interpolated lattice), row-major floats in 0..1."""
    lattice = _lattice(cells_x, cells_y, seed)
    # Per-column lattice index and weight, shared by every row.
    columns = []
    for x in range(width):
        fx = x * cells_x / width
        ix = int(fx)
        columns.append((ix % cells_x, (ix + 1) % cells_x, _smooth(fx - ix)))
    out = []
    for y in range(height):
        fy = y * cells_y / height
        iy = int(fy)
        wy = _smooth(fy - iy)
        row_a = lattice[iy % cells_y]
        row_b = lattice[(iy + 1) % cells_y]
        # Interpolate the two lattice rows once per lattice column, then along x per pixel.
        mixed = [a + (b - a) * wy for a, b in zip(row_a, row_b)]
        out.extend(mixed[i0] + (mixed[i1] - mixed[i0]) * wx for i0, i1, wx in columns)
    return out


def fbm(width, height, octaves, seed):
    """Sum of value-noise octaves: octaves is a list of (cells_x, cells_y, weight)."""
    total = [0.0] * (width * height)
    for index, (cells_x, cells_y, weight) in enumerate(octaves):
        layer = value_noise(width, height, cells_x, cells_y, seed * 7919 + index * 104729)
        total = [t + v * weight for t, v in zip(total, layer)]
    return total


def stretch(values, low=0.02, high=0.98):
    """Linear stretch so the 2nd..98th percentiles span 0..1 (clamped)."""
    ordered = sorted(values)
    lo = ordered[int(low * (len(ordered) - 1))]
    hi = ordered[int(high * (len(ordered) - 1))]
    scale = 1.0 / max(hi - lo, 1e-6)
    return [min(1.0, max(0.0, (v - lo) * scale)) for v in values]


def to_bytes(channels):
    """Interleave equal-length 0..1 channels into RGB8 bytes."""
    data = bytearray(len(channels[0]) * 3)
    for c, channel in enumerate(channels):
        data[c::3] = bytes(int(v * 255.0 + 0.5) for v in channel)
    return data


def write_png_rgb(path, width, height, pixels):
    """An RGB8 PNG from a flat bytearray (row-major, 3 bytes per pixel)."""
    stride = width * 3
    raw = bytearray()
    for row in range(height):
        raw.append(0)
        raw.extend(pixels[row * stride:(row + 1) * stride])

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    with open(path, "wb") as handle:
        handle.write(b"\x89PNG\r\n\x1a\n")
        handle.write(chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)))
        handle.write(chunk(b"IDAT", zlib.compress(bytes(raw), 6)))
        handle.write(chunk(b"IEND", b""))


def macro_map(size=256, seed=11):
    r = stretch(fbm(size, size, [(2, 2, 1.0), (4, 4, 0.5)], seed))
    g = stretch(fbm(size, size, [(5, 5, 1.0), (10, 10, 0.45), (20, 20, 0.2)], seed + 1))
    b = stretch(fbm(size, size, [(16, 16, 1.0), (32, 32, 0.5)], seed + 2))
    return size, size, to_bytes([r, g, b])


def grunge_map(size=512, seed=23):
    r = stretch(fbm(size, size, [(24, 24, 1.0), (48, 48, 0.6), (96, 96, 0.35)], seed))
    g = stretch(fbm(size, size, [(4, 4, 1.0), (8, 8, 0.6), (16, 16, 0.3)], seed + 1))
    # Streaks: long in V (rows), narrow in U (columns).
    b = stretch(fbm(size, size, [(48, 3, 1.0), (96, 6, 0.5)], seed + 2))
    return size, size, to_bytes([r, g, b])


def detail_normal_map(size=512, seed=37, strength=3.0):
    height = fbm(size, size, [(32, 32, 1.0), (64, 64, 0.55), (128, 128, 0.3)], seed)
    lo, hi = min(height), max(height)
    height = [(h - lo) / max(hi - lo, 1e-6) for h in height]
    nx, ny, nz = [0.0] * (size * size), [0.0] * (size * size), [0.0] * (size * size)
    for y in range(size):
        up = ((y - 1) % size) * size
        down = ((y + 1) % size) * size
        row = y * size
        for x in range(size):
            left = (x - 1) % size
            right = (x + 1) % size
            dx = (height[row + right] - height[row + left]) * strength
            dy = (height[down + x] - height[up + x]) * strength
            inv = 1.0 / math.sqrt(dx * dx + dy * dy + 1.0)
            index = row + x
            nx[index] = -dx * inv * 0.5 + 0.5
            ny[index] = -dy * inv * 0.5 + 0.5
            nz[index] = inv * 0.5 + 0.5
    return size, size, to_bytes([nx, ny, nz])


GENERATORS = {"T_SG_Macro": macro_map, "T_SG_Grunge": grunge_map, "T_SG_DetailNormal": detail_normal_map}


def ensure_maps(folder, log=print):
    """Writes every missing map into folder; returns {name: png path}."""
    os.makedirs(folder, exist_ok=True)
    paths = {}
    for name in MAPS:
        path = os.path.join(folder, name + ".png")
        if not os.path.exists(path):
            width, height, pixels = GENERATORS[name]()
            write_png_rgb(path, width, height, pixels)
            log(f"generated {name}")
        paths[name] = path
    return paths


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print("usage: shared_maps.py <output folder>", file=sys.stderr)
        sys.exit(2)
    ensure_maps(sys.argv[1])
