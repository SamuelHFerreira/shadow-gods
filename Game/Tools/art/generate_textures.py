#!/usr/bin/env python3
"""Procedural, tileable PBR texture generator for Shadow Gods (Emberfall Vale and Galeport material sets).

Usage:
  python3 generate_textures.py --out <dir> [--size 2048] [--only Name1,Name2] [--previews]
                               [--jobs N] [--seed S] [--no-qa-gate]
  python3 generate_textures.py --qa <dir> [--report-dir <dir>] [--previews] [--jobs N]
  python3 generate_textures.py --selftest

Only numpy, scipy and Pillow are used. Output is deterministic for a given --seed: every material
draws from its own random stream (seeded from the seed and the material name), so --only and
--jobs never change a material's pixels. --size must be a power of two (256..4096); the layout of
every material is defined in centimetres, so a small --size is a faithful low-resolution preview
of the full-size result (fine detail is simply band-limited away).

Per-continent sets: every textures/<continent>.py next to this file is imported after the built-in
catalogue and adds its own sets with register_set(Spec(...)), so a continent's team never edits
this file. The built-in sets and their order stay as they are; the extra sets follow them.

Per material <Name> the output folder receives:
  T_<Name>_BC.png   base colour, sRGB, RGB 8-bit (for metals the metallic pixels hold F0)
  T_<Name>_N.png    tangent-space normal map, RGB 8-bit, DirectX / Unreal convention (see below)
  T_<Name>_ORM.png  linear RGB 8-bit: R = ambient occlusion, G = roughness, B = metallic
  T_<Name>_H.png    linear 16-bit greyscale height, 0..1 over the set's own relief (the span in
                    centimetres is in the manifest as heightSpanCm), for height-based blending
plus manifest.json (name, tileCm, category, family, description, heightSpanCm), the QA report
_qa/qa_report.md and _qa/qa_report.json, and, with --previews, _previews/<Name>.jpg (the four
maps, an engine-like lit render seen from 1 m, 5 m and 20 m, and a luminance histogram against the
set's band) and _previews/contact_sheet.jpg.

Calibration and QA:
  Every material belongs to a family (standard, dark, bright) with a luminance floor and ceiling,
  and declares its own targets (sRGB luma p5 / p50 / p95 of the dielectric pixels) and QA bands
  (p50 band, roughness p50 band, normal slope p50 / p95 limits, metal F0 value band). After the
  material function runs, a monotone, chroma-preserving luminance remap moves the base colour onto
  its targets (calibrate_albedo), so palettes stay authored in the material while the values land
  in a physically plausible range. Each run then measures every set (luminance percentiles, black
  and white clipping, roughness histogram, normal slope distribution, luminance energy per
  frequency band, F0 of metal pixels, seams), writes the report and exits non-zero when a set
  leaves its band (at --size 1024 and up, where the bands are meaningful; --no-qa-gate turns the
  gate off). --qa <dir> measures an existing folder of PNGs (for example a backup) the same way
  and fails the same way.

Normal map convention (DirectX / Unreal, "green down"):
  With image row index r increasing downward, column index c increasing to the right and the
  height field H(r, c) (centimetres; slopes use the physical pixel size), the stored normal is
      n = normalize(-dH/dc, -dH/dr, 1)   ->   RGB = round((n * 0.5 + 0.5) * 255)
  so a raised bump has a bright red right edge, a bright green BOTTOM edge and a dark green top
  edge. Import into Unreal as a Normal map with "Flip Green Channel" off. `--selftest` renders a
  synthetic dome and asserts exactly this (green > 128 below the apex, < 128 above it, red > 128
  right of it), and checks that every primitive tiles, that the calibration hits its targets and
  that the 16-bit height round-trips.
  Before the derivative the height is low-passed (0.75 px) so sub-pixel detail stays out of the
  normals; a macro term adds the relief that survives the mips, and the slope is soft-clamped
  (50 degrees by default) so no set turns into normal noise.

Tiling: all noise is synthesised in the frequency domain on a periodic grid, Voronoi/instance
lookups use wrap-around cell indices and torus distances, row layouts wrap in both directions,
and every blur/derivative uses wrap-around boundaries, so all maps repeat seamlessly.
"""
import argparse
import importlib.util
import json
import math
import os
import re
import sys
import tempfile
import time
import zlib
from concurrent.futures import ProcessPoolExecutor, as_completed

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import fft as sfft
from scipy import ndimage
from scipy.interpolate import PchipInterpolator
from scipy.special import ndtr

# Run as a script, this module is __main__ (__mp_main__ in a spawned worker). Register it under its
# own name too, so `from generate_textures import ...` in a textures/ module gets this module
# rather than a second copy with its own catalogue.
sys.modules.setdefault('generate_textures', sys.modules[__name__])

F32 = np.float32
FFT_WORKERS = 2
GENERATOR = "shadow-gods generate_textures.py v2 (procedural, calibrated, numpy/scipy/Pillow)"
TAU = 2.0 * math.pi


# --------------------------------------------------------------------------------------- helpers

def sstep(e0, e1, x):
    """Smoothstep from e0 to e1 (e0 > e1 gives a falling edge). Keeps float32."""
    t = np.clip((x - e0) * (1.0 / (e1 - e0)), 0.0, 1.0).astype(F32, copy=False)
    return t * t * (3.0 - 2.0 * t)


def lerp(a, b, t):
    return a + (b - a) * t


def hexrgb(h):
    h = h.lstrip('#')
    return np.array([int(h[i:i + 2], 16) for i in (0, 2, 4)], F32) / 255.0


def palette(hexes):
    return np.stack([hexrgb(h) for h in hexes]).astype(F32)


def ramp(t, stops):
    """Map a scalar field through a colour ramp [(pos, '#rrggbb'), ...] (sRGB)."""
    pos = np.array([p for p, _ in stops], np.float64)
    cols = np.stack([hexrgb(col) for _, col in stops])
    out = np.empty(np.shape(t) + (3,), F32)
    for k in range(3):
        out[..., k] = np.interp(t, pos, cols[:, k])
    return out


def mixc(base, col, t):
    """Blend an RGB image toward a colour (hex string, RGB triple or RGB image) by t (H x W)."""
    if isinstance(col, str):
        col = hexrgb(col)
    return base + (col - base) * np.asarray(t, F32)[..., None]


def shade(rgb, f):
    return rgb * np.asarray(f, F32)[..., None]


def luma(rgb):
    return rgb @ np.array([0.2126, 0.7152, 0.0722], F32)


def saturate(rgb, s):
    lum = luma(rgb)[..., None]
    return lum + (rgb - lum) * s


def terrace(x, step, hard=3.0):
    """Soft terracing (layered ledges) of a height-like field."""
    q = x / step
    k = np.floor(q)
    f = q - k
    return (k + f ** hard) * step


def hash01(a, b=0.0):
    """Cheap deterministic per-element pseudo random in [0, 1) from float inputs."""
    s = np.sin(a * 12.9898 + b * 78.233) * 43758.5453
    return (s - np.floor(s)).astype(F32)


def cavity_shade(alb, cav, gain=1.4, cap=0.15):
    """Darken the base colour in cavities by at most `cap` (15 %): the rest of the occlusion lives in
    ORM.R, which only indirect light receives, so the normal map still reads under direct light."""
    return shade(alb, 1.0 - cap * np.clip(np.asarray(cav, F32) * gain, 0.0, 1.0))


def _pow2ceil(x):
    return 1 << max(0, int(math.ceil(math.log2(max(1.0, x)))))


# ------------------------------------------------------------------------------ generation context

class Ctx:
    """Per-material generation context: size, tile scale, random stream and tileable primitives.

    All lengths given to primitives are in centimetres of world space (tile = self.T cm)."""

    def __init__(self, name, size, tile_cm, seed):
        self.name = name
        self.N = int(size)
        self.T = float(tile_cm)
        self.px = self.T / self.N                     # centimetres per pixel
        self.rng = np.random.default_rng([int(seed), zlib.crc32(name.encode('utf-8'))])
        n = ((np.arange(self.N, dtype=np.float64) + 0.5) / self.N).astype(F32)
        self.x = n[None, :]                           # tile coordinates in [0, 1)
        self.y = n[:, None]
        self._kg = {}

    # ---- spectral (periodic) noise -------------------------------------------------------------
    def _kgrid(self, C):
        if C not in self._kg:
            ky = (np.fft.fftfreq(C, 1.0 / C)).astype(F32)[:, None]
            kx = (np.fft.rfftfreq(C, 1.0 / C)).astype(F32)[None, :]
            self._kg[C] = (kx, ky)
        return self._kg[C]

    def noise(self, lam_max, lam_min=None, beta=1.0, aniso=(1.0, 1.0)):
        """Zero-mean, unit-std periodic band noise with wavelengths lam_max..lam_min (cm).

        beta is the spectral amplitude exponent (amplitude ~ f^-beta: 1 rough, 2 smooth fBm).
        aniso=(ax, ay) stretches features ax times along x and ay times along y.
        The random coefficients are drawn on a canonical grid that does not depend on the output
        size, so every --size shows the same pattern."""
        if lam_min is None:
            lam_min = lam_max / 2.0
        f_lo = self.T / lam_max
        f_hi = self.T / lam_min
        ax, ay = aniso
        kmax = 1.5 * f_hi / min(ax, ay)
        C = int(min(2048, max(16, _pow2ceil(2.0 * kmax + 2.0))))
        white = self.rng.standard_normal((C, C), dtype=F32)
        W = sfft.rfft2(white, workers=FFT_WORKERS)
        kx, ky = self._kgrid(C)
        f = np.sqrt((kx * ax) ** 2 + (ky * ay) ** 2)
        f[0, 0] = 1.0
        A = f ** (-beta) * sstep(0.5 * f_lo, f_lo, f) * (1.0 - sstep(f_hi, 1.5 * f_hi, f))
        A[0, 0] = 0.0
        S = (W * A).astype(np.complex64)
        P = (S.real ** 2 + S.imag ** 2)
        wcol = np.full(P.shape[1], 2.0, np.float64)
        wcol[0] = 1.0
        wcol[-1] = 1.0
        var = float((P.astype(np.float64) * wcol).sum()) / float(C) ** 4
        std = math.sqrt(max(var, 1e-30))
        N = self.N
        M = min(C, N)
        h = M // 2
        SN = np.zeros((N, N // 2 + 1), np.complex64)
        SN[:h, :h] = S[:h, :h]
        SN[N - h + 1:, :h] = S[C - h + 1:, :h]
        out = sfft.irfft2(SN, s=(N, N), workers=FFT_WORKERS)
        return (out * F32((N * N) / (C * C) / std)).astype(F32)

    def unoise(self, lam_max, lam_min=None, beta=1.0, aniso=(1.0, 1.0)):
        """Band noise remapped to a uniform distribution in (0, 1) (thresholds = coverage)."""
        return ndtr(self.noise(lam_max, lam_min, beta, aniso)).astype(F32)

    def ridged(self, lam_max, lam_min=None, beta=1.0, aniso=(1.0, 1.0)):
        """Ridged noise in [0, 1]: 1 on the zero crossings of band noise (sharp crest lines)."""
        n = self.noise(lam_max, lam_min, beta, aniso)
        return np.clip(1.0 - np.abs(n) / 2.5, 0.0, 1.0).astype(F32)

    def noise1d(self, lam_max, lam_min=None, beta=1.0):
        """Periodic 1-D unit-std band noise with N samples across the tile."""
        if lam_min is None:
            lam_min = lam_max / 2.0
        f_lo = self.T / lam_max
        f_hi = self.T / lam_min
        C = int(min(65536, max(16, _pow2ceil(3.0 * f_hi + 2.0))))
        white = self.rng.standard_normal(C)
        W = np.fft.rfft(white)
        k = np.fft.rfftfreq(C, 1.0 / C)
        k[0] = 1.0
        A = k ** (-beta) * sstep(0.5 * f_lo, f_lo, k) * (1.0 - sstep(f_hi, 1.5 * f_hi, k))
        A[0] = 0.0
        S = W * A
        wv = np.full(S.shape[0], 2.0)
        wv[0] = 1.0
        wv[-1] = 1.0
        std = math.sqrt(max(float((np.abs(S) ** 2 * wv).sum()) / C ** 2, 1e-30))
        N = self.N
        M = min(C, N)
        SN = np.zeros(N // 2 + 1, np.complex128)
        SN[:M // 2] = S[:M // 2]
        out = np.fft.irfft(SN, n=N) * (N / C) / std
        return out.astype(F32)

    # ---- filtering / sampling --------------------------------------------------------------------
    def blur(self, a, sigma_cm):
        """Wrap-around Gaussian blur, sigma in cm."""
        s = sigma_cm / self.px
        if s < 0.3:
            return a
        if s <= 3.0:
            return ndimage.gaussian_filter(a, s, mode='wrap', truncate=3.5).astype(F32)
        N = self.N
        key = ('blur', N)
        if key not in self._kg:
            fy = np.fft.fftfreq(N).astype(F32)[:, None]
            fx = np.fft.rfftfreq(N).astype(F32)[None, :]
            self._kg[key] = fx * fx + fy * fy
        r2 = self._kg[key]
        F = sfft.rfft2(a, workers=FFT_WORKERS)
        F *= np.exp(F32(-2.0 * math.pi ** 2 * s * s) * r2)
        return sfft.irfft2(F, s=a.shape, workers=FFT_WORKERS).astype(F32)

    def warp(self, a, dx, dy, order=1):
        """Resample field a at (x + dx, y + dy); dx, dy in tile units; wraps around."""
        N = self.N
        r = np.arange(N, dtype=F32)[:, None] + np.asarray(dy, F32) * N
        cc = np.arange(N, dtype=F32)[None, :] + np.asarray(dx, F32) * N
        r, cc = np.broadcast_arrays(r, cc)
        return ndimage.map_coordinates(a, [r, cc], order=order, mode='grid-wrap',
                                       output=F32, prefilter=order > 1)

    def sample(self, field, X, Y):
        """Nearest-pixel lookup of an N x N field at tile coordinates X, Y (any shape)."""
        N = self.N
        r = np.floor(np.asarray(Y) * N).astype(np.int64) % N
        cc = np.floor(np.asarray(X) * N).astype(np.int64) % N
        return field[r, cc]

    def torus(self, d):
        """Wrap a tile-unit difference into [-0.5, 0.5)."""
        return (d + 0.5) % 1.0 - 0.5

    def warp2(self, a, lam_cm, amp_cm, beta=1.8, order=1):
        """Two-level domain warp (q = fbm(p); r = fbm(p + q); a(p + r)), amplitude in cm. Large
        amplitudes (5-15 % of the tile) break the regularity of grids and cells; keep amp_cm under
        about lam_cm / 10, or the displacement folds and the field turns to noise."""
        s = F32(amp_cm / self.T)
        qx = self.noise(lam_cm, lam_cm / 2.5, beta)
        qy = self.noise(lam_cm, lam_cm / 2.5, beta)
        rx = self.warp(self.noise(lam_cm, lam_cm / 2.5, beta), qx * s, qy * s)
        ry = self.warp(self.noise(lam_cm, lam_cm / 2.5, beta), qx * s, qy * s)
        return self.warp(a, rx * s, ry * s, order=order)

    def drip(self, seed, length_cm):
        """Run-off streaks: every seed value runs down the tile (increasing row index) and fades
        over length_cm; wraps, so a streak leaving the bottom edge continues at the top."""
        out = np.array(seed, F32, copy=True)
        d = F32(math.exp(-self.px / max(float(length_cm), 1e-3)))
        for _ in range(2):                                # the second pass carries across the wrap
            prev = out[-1].copy()
            for r in range(self.N):
                np.maximum(out[r], prev * d, out=out[r])
                prev = out[r]
        return out

    # ---- cellular -------------------------------------------------------------------------------
    def _cells(self, cells):
        gx, gy = (cells, cells) if np.isscalar(cells) else cells
        gx, gy = int(gx), int(gy)
        if self.N % gx or self.N % gy:
            raise ValueError('cell counts must divide the texture size (use powers of two)')
        return gx, gy

    def voronoi(self, cells, jitter=0.9, warp=None, metric=(1.0, 1.0), reach=None, edge=True, relax=0):
        """Wrap-around Voronoi on a jittered (gx x gy) grid.

        Returns dict with f1 (distance to nearest point), f2, edge (exact distance to the nearest
        cell border, Quilez bisector method), id (cell index gy*gx), mx/my (vector from the pixel
        to its cell point). Distances are in tile units scaled by `metric` (x, y).
        relax > 0 applies that many Lloyd iterations (on a coarse grid) to even out cell sizes."""
        gx, gy = self._cells(cells)
        N = self.N
        csx, csy = N // gx, N // gy
        sh4 = (gy, csy, gx, csx)
        rng = self.rng
        jx = (0.5 + (rng.random((gy, gx), dtype=F32) - 0.5) * jitter).astype(F32)
        jy = (0.5 + (rng.random((gy, gx), dtype=F32) - 0.5) * jitter).astype(F32)
        lx = ((np.arange(csx, dtype=F32) + 0.5) / csx).reshape(1, 1, 1, csx)
        ly = ((np.arange(csy, dtype=F32) + 0.5) / csy).reshape(1, csy, 1, 1)
        extra_r = 0
        if warp is not None:
            lx = lx + (np.asarray(warp[0], F32) * gx).reshape(sh4)
            ly = ly + (np.asarray(warp[1], F32) * gy).reshape(sh4)
            extra_r = int(math.ceil(max(float(np.abs(warp[0]).max()) * gx,
                                        float(np.abs(warp[1]).max()) * gy)))
        sx, sy = metric
        cw, ch = sx / gx, sy / gy
        ii0 = np.arange(gy)[:, None]
        jj0 = np.arange(gx)[None, :]
        for _ in range(relax):
            # Lloyd step: move each point to the centroid of its cell, sampled on a coarse grid
            q = 8
            clx = ((np.arange(q, dtype=F32) + 0.5) / q).reshape(1, 1, 1, q)
            cly = ((np.arange(q, dtype=F32) + 0.5) / q).reshape(1, q, 1, 1)
            cb = np.full((gy, q, gx, q), np.inf, F32)
            cid_b = np.zeros((gy, q, gx, q), np.int64)
            cmx = np.zeros((gy, q, gx, q), F32)
            cmy = np.zeros((gy, q, gx, q), F32)
            for di in (-1, 0, 1):
                for dj in (-1, 0, 1):
                    Jx = np.roll(jx, (-di, -dj), axis=(0, 1)).reshape(gy, 1, gx, 1)
                    Jy = np.roll(jy, (-di, -dj), axis=(0, 1)).reshape(gy, 1, gx, 1)
                    ddx = ((dj + Jx) - clx) * F32(cw)
                    ddy = ((di + Jy) - cly) * F32(ch)
                    d2 = ddx * ddx + ddy * ddy
                    cidn = (((ii0 + di) % gy) * gx + (jj0 + dj) % gx).reshape(gy, 1, gx, 1)
                    u_ = d2 < cb
                    np.copyto(cb, d2, where=u_)
                    np.copyto(cid_b, cidn, where=u_)
                    np.copyto(cmx, ddx, where=u_)
                    np.copyto(cmy, ddy, where=u_)
            cnt = np.bincount(cid_b.ravel(), minlength=gx * gy).astype(np.float64)
            sxm = np.bincount(cid_b.ravel(), weights=-cmx.ravel(), minlength=gx * gy)
            sym = np.bincount(cid_b.ravel(), weights=-cmy.ravel(), minlength=gx * gy)
            ok = cnt > 0
            mvx = np.where(ok, sxm / np.maximum(cnt, 1), 0.0).reshape(gy, gx) / cw
            mvy = np.where(ok, sym / np.maximum(cnt, 1), 0.0).reshape(gy, gx) / ch
            jx = np.clip(jx + mvx, 0.02, 0.98).astype(F32)
            jy = np.clip(jy + mvy, 0.02, 0.98).astype(F32)
        if reach is None:
            big = max(cw, ch)
            rx = max(1, int(math.ceil(1.2 * big / cw - 0.2))) + extra_r
            ry = max(1, int(math.ceil(1.2 * big / ch - 0.2))) + extra_r
        else:
            rx = ry = int(reach)
        ii = np.arange(gy)[:, None]
        jj = np.arange(gx)[None, :]
        offs = [(di, dj) for di in range(-ry, ry + 1) for dj in range(-rx, rx + 1)]

        def neighbour(di, dj):
            Jx = np.roll(jx, (-di, -dj), axis=(0, 1)).reshape(gy, 1, gx, 1)
            Jy = np.roll(jy, (-di, -dj), axis=(0, 1)).reshape(gy, 1, gx, 1)
            dx = ((dj + Jx) - lx) * F32(cw)
            dy = ((di + Jy) - ly) * F32(ch)
            cid = (((ii + di) % gy) * gx + (jj + dj) % gx).astype(np.int32).reshape(gy, 1, gx, 1)
            return dx, dy, cid

        best = np.full(sh4, np.inf, F32)
        second = np.full(sh4, np.inf, F32)
        bid = np.zeros(sh4, np.int32)
        mx = np.zeros(sh4, F32)
        my = np.zeros(sh4, F32)
        for di, dj in offs:
            dx, dy, cid = neighbour(di, dj)
            d2 = dx * dx + dy * dy
            upd = d2 < best
            np.copyto(second, np.where(upd, best, np.minimum(second, d2)))
            np.copyto(best, d2, where=upd)
            np.copyto(bid, cid, where=upd)
            np.copyto(mx, dx, where=upd)
            np.copyto(my, dy, where=upd)
        out = {'f1': np.sqrt(best).reshape(N, N), 'f2': np.sqrt(second).reshape(N, N),
               'id': bid.reshape(N, N), 'mx': mx.reshape(N, N), 'my': my.reshape(N, N),
               'n': gx * gy, 'px': ((jj + jx) / gx).ravel(), 'py': ((ii + jy) / gy).ravel()}
        if edge:
            e = np.full(sh4, np.inf, F32)
            for di, dj in offs:
                dx, dy, cid = neighbour(di, dj)
                ex = dx - mx
                ey = dy - my
                L = np.sqrt(ex * ex + ey * ey)
                val = (dx * dx + dy * dy - best) / (2.0 * L + 1e-12)
                val = np.where(L > 1e-7, val, np.inf)
                np.minimum(e, val, out=e)
            out['edge'] = e.reshape(N, N)
        return out

    def scatter(self, cells, shape, layers=1, length=(1.0, 1.0), aspect=(0.5, 0.5), angle=None,
                spread=0.0, density=1.0, z=(0.0, 0.0), zstep=0.0, zfield=None, jitter=1.0,
                extra=None, fields=None, vpad=0.0):
        """Scatter shaped instances on jittered grids and composite them by height (max).

        One instance per cell per layer. `shape(u, v, I)` gets coordinates in units of the
        instance half-length (u along the instance axis), and I = per-instance attributes
        (asp, len [cm], z, r0..r2 and `extra`) plus per-pixel `fields`; it returns
        (height_cm, coverage_bool). The visible instance is the highest one (z + height).
        `angle` is None (random), a scalar, or an N x N field sampled at the instance point;
        `density` may also be an N x N field. Returns dict(h, mask, id, u, v, inst)."""
        gx, gy = self._cells(cells)
        N, T, rng = self.N, self.T, self.rng
        csx, csy = N // gx, N // gy
        sh4 = (gy, csy, gx, csx)
        lx = ((np.arange(csx, dtype=F32) + 0.5) / csx).reshape(1, 1, 1, csx)
        ly = ((np.arange(csy, dtype=F32) + 0.5) / csy).reshape(1, csy, 1, 1)
        pf = {k: np.asarray(val, F32).reshape(sh4) for k, val in (fields or {}).items()}
        pf['px'] = F32(self.px)
        best = np.full(sh4, -np.inf, F32)
        bid = np.full(sh4, -1, np.int32)
        bu = np.zeros(sh4, F32)
        bv = np.zeros(sh4, F32)
        ii = np.arange(gy)[:, None]
        jj = np.arange(gx)[None, :]
        inst = {}
        for L in range(layers):
            jx = (0.5 + (rng.random((gy, gx), dtype=F32) - 0.5) * jitter).astype(F32)
            jy = (0.5 + (rng.random((gy, gx), dtype=F32) - 0.5) * jitter).astype(F32)
            X = ((jj + jx) / gx).astype(F32)
            Y = ((ii + jy) / gy).astype(F32)
            hl = rng.uniform(length[0], length[1], (gy, gx)).astype(F32)
            asp = rng.uniform(aspect[0], aspect[1], (gy, gx)).astype(F32)
            if angle is None:
                ang = rng.uniform(0.0, TAU, (gy, gx))
            elif np.isscalar(angle):
                ang = angle + rng.normal(0.0, 1.0, (gy, gx)) * spread
            else:
                ang = self.sample(angle, X, Y) + rng.normal(0.0, 1.0, (gy, gx)) * spread
            ang = ang.astype(F32)
            dens = density if np.isscalar(density) else self.sample(density, X, Y)
            alive = rng.random((gy, gx)) < dens
            zz = (rng.uniform(z[0], z[1], (gy, gx)) + L * zstep).astype(F32)
            if zfield is not None:
                zz = zz + self.sample(zfield, X, Y).astype(F32)
            rr = rng.random((3, gy, gx), dtype=F32)
            a = {'asp': asp, 'len': hl, 'z': zz, 'r0': rr[0], 'r1': rr[1], 'r2': rr[2]}
            if extra is not None:
                a.update({k: np.asarray(val, F32) for k, val in extra(rng, (gy, gx)).items()})
            ids = (L * gy * gx + ii * gx + jj).astype(np.int32)
            for k, val in list(a.items()) + [('X', X), ('Y', Y), ('ang', ang),
                                             ('layer', np.full((gy, gx), L, F32)),
                                             ('alive', alive.astype(F32))]:
                inst.setdefault(k, []).append(np.asarray(val, F32).ravel())
            if not alive.any():
                continue
            hl_t = hl / F32(T)
            cosA, sinA = np.cos(ang), np.sin(ang)
            vmax = asp + F32(vpad)
            ext_x = hl_t * (np.abs(cosA) + vmax * np.abs(sinA)) * gx
            ext_y = hl_t * (np.abs(sinA) + vmax * np.abs(cosA)) * gy
            rx = max(0, int(math.ceil(float(ext_x[alive].max()) + 0.5 * jitter - 0.5 - 1e-6)))
            ry = max(0, int(math.ceil(float(ext_y[alive].max()) + 0.5 * jitter - 0.5 - 1e-6)))
            cu = (cosA / hl_t).astype(F32)
            su = (sinA / hl_t).astype(F32)
            a['alive'] = alive
            a['ids'] = ids
            for di in range(-ry, ry + 1):
                for dj in range(-rx, rx + 1):
                    def R(arr):
                        return np.roll(arr, (-di, -dj), axis=(0, 1)).reshape(gy, 1, gx, 1)
                    dx = (lx - (dj + R(jx))) * F32(1.0 / gx)
                    dy = (ly - (di + R(jy))) * F32(1.0 / gy)
                    cR, sR = R(cu), R(su)
                    u = dx * cR + dy * sR
                    v = dy * cR - dx * sR
                    I = {k: R(val) for k, val in a.items() if k not in ('alive', 'ids')}
                    I.update(pf)
                    h, cov = shape(u, v, I)
                    upd = cov & R(a['alive']) & ((h + I['z']) > best)
                    np.copyto(best, h + I['z'], where=upd)
                    np.copyto(bid, R(ids), where=upd)
                    np.copyto(bu, u, where=upd)
                    np.copyto(bv, v, where=upd)
        inst = {k: np.concatenate(val) for k, val in inst.items()}
        mask = (bid >= 0).reshape(N, N)
        return {'h': best.reshape(N, N), 'mask': mask, 'id': np.maximum(bid, 0).reshape(N, N),
                'u': bu.reshape(N, N), 'v': bv.reshape(N, N), 'inst': inst}

    def stamp(self, out, cx, cy, rad_cm, fn, combine=np.maximum):
        """Evaluate fn(dx_cm, dy_cm) in a wrap-around window around (cx, cy) [tile units] and
        combine it into `out` in place. Used for sparse features (nails, knots)."""
        N = self.N
        rp = int(math.ceil(rad_cm / self.px)) + 1
        cxp, cyp = cx * N - 0.5, cy * N - 0.5
        c0, r0 = int(math.floor(cxp)) - rp, int(math.floor(cyp)) - rp
        cols = np.arange(c0, c0 + 2 * rp + 2)
        rows = np.arange(r0, r0 + 2 * rp + 2)
        dx = ((cols - cxp) * self.px).astype(F32)[None, :]
        dy = ((rows - cyp) * self.px).astype(F32)[:, None]
        ix = np.ix_(rows % N, cols % N)
        out[ix] = combine(out[ix], fn(dx, dy))

    # ---- derived maps ---------------------------------------------------------------------------
    def ao(self, H, radii_cm=(0.5, 2.0, 6.0), strength=1.0, weights=None):
        """Multi-scale cavity occlusion from the height field (cm), wrap-aware."""
        weights = weights or [1.0] * len(radii_cm)
        occ = np.zeros_like(H)
        for r, w in zip(radii_cm, weights):
            d = np.maximum(self.blur(H, r) - H, 0.0) / F32(r)
            occ += np.arctan(d * 1.5) * F32(w * 2.0 / math.pi)
        occ /= F32(sum(weights))
        return np.clip(1.0 - strength * occ, 0.0, 1.0).astype(F32)


class Rows:
    """Wrap-around running-bond layout: K rows of random height, each split into blocks of random
    width with a random horizontal offset. Optional splitting of blocks into irregular courses."""

    def __init__(self, c, row_cm, block_cm, split=0.0):
        rng, T = c.rng, c.T
        self.T = T
        K = max(1, int(round(T / (0.5 * (row_cm[0] + row_cm[1])))))
        hs = rng.uniform(row_cm[0], row_cm[1], K)
        self.hs = hs / hs.sum()
        self.ye = np.concatenate([[0.0], np.cumsum(self.hs)])
        self.ye[-1] = 1.0
        self.K = K
        self.yoff = rng.random()                       # rows do not start at the tile edge
        starts, widths, brow, offs = [], [], [], []
        for k in range(K):
            ws, tot = [], 0.0
            while tot < 1.0 - 1e-9:
                w = rng.uniform(block_cm[0], block_cm[1]) / T
                ws.append(w)
                tot += w
            ws = np.array(ws) / tot
            starts.append(k + np.concatenate([[0.0], np.cumsum(ws)[:-1]]))
            widths.append(ws)
            brow.append(np.full(len(ws), k))
            offs.append(rng.random())
        self.gstart = np.concatenate(starts)
        self.width = np.concatenate(widths)
        self.brow = np.concatenate(brow)
        self.off = np.array(offs)
        nb = len(self.width)
        self.nb = nb
        self.split = rng.random(nb) < split
        self.sp = rng.uniform(0.38, 0.62, nb)
        self.ub = rng.uniform(0.3, 0.7, nb)
        self.nid = nb * 3

    def row_top(self, row):
        """Tile y coordinate of the top edge of row index `row`."""
        return self.ye[row] + self.yoff

    def eval(self, xw, yw):
        T = self.T
        xw, yw = np.broadcast_arrays(np.asarray(xw, np.float64), np.asarray(yw, np.float64))
        yw = (yw - self.yoff) % 1.0
        row = np.clip(np.searchsorted(self.ye, yw, side='right') - 1, 0, self.K - 1)
        v = (yw - self.ye[row]) / self.hs[row]
        xr = (xw - self.off[row]) % 1.0
        b = np.clip(np.searchsorted(self.gstart, row + xr, side='right') - 1, 0, self.nb - 1)
        u = (xr - (self.gstart[b] - row)) / self.width[b]
        u = np.clip(u, 0.0, 1.0)
        w = self.width[b] * T
        h = self.hs[row] * T
        sub = np.zeros(u.shape, np.int64)
        if self.split.any():
            spl = self.split[b]
            sp = self.sp[b]
            lower = spl & (v >= sp)
            upper = spl & ~lower
            ub = self.ub[b]
            right = lower & (u >= ub)
            left = lower & ~right
            v = np.where(upper, v / sp, np.where(lower, (v - sp) / (1.0 - sp), v))
            h = np.where(upper, h * sp, np.where(lower, h * (1.0 - sp), h))
            u2 = np.where(left, u / ub, np.where(right, (u - ub) / (1.0 - ub), u))
            w = np.where(left, w * ub, np.where(right, w * (1.0 - ub), w))
            u = u2
            sub = np.where(left, 1, np.where(right, 2, 0))
        side = np.minimum(u * w, (1.0 - u) * w)
        ed = np.minimum(side, np.minimum(v * h, (1.0 - v) * h))
        return {'id': (b * 3 + sub).astype(np.int32), 'b': b.astype(np.int32),
                'row': row.astype(np.int32), 'u': u.astype(F32), 'v': v.astype(F32),
                'w': w.astype(F32), 'h': h.astype(F32), 'side': side.astype(F32),
                'ed': ed.astype(F32)}


# ---------------------------------------------------------------------------------------- shapes
# Shape functions for Ctx.scatter: (u, v) in instance half-length units, u along the main axis.

def shp_pebble(u, v, I):
    r2 = u * u + (v / I['asp']) ** 2
    if 'pn' in I:
        r2 = r2 * (1.0 + 0.3 * I['pn'] * I['rough'])
    cov = r2 < 1.0
    h = I['hh'] * I['len'] * np.sqrt(np.maximum(1.0 - r2, 0.0))
    return h, cov


def shp_blade(u, v, I):
    t = (u + 1.0) * 0.5                              # 0 at the base, 1 at the tip
    vb = v - I['bend'] * (t * t)
    w = I['asp'] * (1.0 - t * t) + 1e-4
    q = vb / w
    cov = (np.abs(u) < 1.0) & (np.abs(q) < 1.0)
    h = I['th'] * np.sqrt(np.maximum(1.0 - q * q, 0.0)) + I['lift'] * (1.0 - t)
    return h, cov


def shp_leaf(u, v, I):
    t = np.clip((u + 1.0) * 0.5, 0.0, 1.0)           # 0 at the stalk, 1 at the tip
    prof = np.sqrt(np.maximum(np.sin(np.pi * t), 0.0)) * (1.2 - 0.4 * t)
    lob = 1.0 + I['lobe'] * np.cos(t * I['nlob'] * TAU)
    w = I['asp'] * prof * lob + 1e-4
    if 'pn' in I:
        w = w * (1.0 + 0.12 * I['pn'])
    q = v / w
    aq = np.abs(q)
    cov = (np.abs(u) < 1.0) & (aq < 1.0)
    vein = np.abs((t * I['nv'] - aq * 0.7) % 1.0 - 0.5)
    h = (I['cup'] * aq * aq + I['fold'] * aq
         - 0.04 * np.exp(-(aq / 0.07) ** 2) - 0.015 * (vein < 0.06)
         - I['curl'] * (1.0 - t))
    return h, cov


def shp_splinter(u, v, I):
    w = I['asp'] * (1.0 - np.abs(u) ** 1.5) + 1e-4
    if 'pn' in I:
        w = w * (1.0 + 0.35 * I['pn'])
    q = v / w
    cov = (np.abs(u) < 1.0) & (np.abs(q) < 1.0)
    h = I['hh'] * np.sqrt(np.maximum(1.0 - q * q, 0.0)) * (1.0 - 0.3 * np.abs(u))
    return h, cov


def shp_chunk(u, v, I):
    va = np.abs(v) / I['asp']
    r = np.maximum(np.maximum(np.abs(u), va), (np.abs(u) + va) / 1.35)
    if 'pn' in I:
        r = r + 0.18 * I['pn']
    cov = r < 1.0
    h = I['hh'] * np.sqrt(np.maximum(1.0 - r ** 4, 0.0))
    return h, cov


def shp_line(u, v, I):
    """Thin anti-aliased line (scratch); 'height' is the line intensity 0..1."""
    w = I['wcm'] * np.sqrt(np.maximum(1.0 - u * u, 0.0)) + 1e-5
    d = np.abs(v) * I['len']
    inten = np.clip((w + 0.5 * I['px'] - d) / I['px'], 0.0, 1.0)
    cov = (np.abs(u) < 1.0) & (inten > 0.0)
    return inten * I['str'], cov


def shp_pit(u, v, I):
    r2 = u * u + (v / I['asp']) ** 2
    cov = r2 < 1.69
    h = np.where(r2 < 1.0, -I['dep'] * np.maximum(1.0 - r2, 0.0) ** 0.7, I['dep'] * 0.25 * (1.69 - r2) / 0.69)
    return h, cov


def shp_spray(u, v, I):
    """Conifer spray: a twig along u with needles leaving it at an angle toward the tip."""
    av = np.abs(v)
    m = I['slope']
    uu = u - av / m
    s = uu * I['nk'] + 0.5 * (v < 0)
    f = s - np.floor(s) - 0.5
    dperp = np.abs(f) / I['nk'] * (m / np.sqrt(1.0 + m * m))
    t = np.clip((uu + 1.0) * 0.5, 0.0, 1.0)
    nl = I['asp'] * (1.0 - 0.55 * t) * (0.75 + 0.5 * hash01(np.floor(s), I['r0']))
    wn = I['nw'] * np.maximum(1.0 - av / nl, 0.0) + 1e-5
    needle = (av < nl) & (uu > -1.0) & (uu < 1.0) & (dperp < wn)
    twig = (np.abs(u) < 1.0) & (av < I['tw'])
    cov = needle | twig
    hn = I['th'] * (1.0 - 0.6 * av / nl) * np.sqrt(np.maximum(1.0 - (dperp / wn) ** 2, 0.0))
    h = np.where(twig, I['th'] * 1.2, hn) - 0.5 * I['th'] * t
    return h, cov


def shp_tuft(u, v, I):
    """Fur clump: strands converging from a wide root (u=-1) to the clump tip (u=+1)."""
    t = (u + 1.0) * 0.5
    tc = np.clip(t, 0.0, 1.0)
    vb = v - I['bend'] * tc * tc
    W = I['asp'] * (1.0 - tc ** 1.5) * (1.0 + 0.25 * (1.0 - tc)) + 1e-4
    s = vb / W
    cov0 = (np.abs(u) < 1.0) & (np.abs(s) < 1.0)
    a = (s + 1.0) * 0.5 * I['ns']
    k = np.floor(a)
    sf = a - k - 0.5
    tip = 0.45 + 0.55 * hash01(k, I['r1'])
    cov = cov0 & (t < tip)
    prof = np.sqrt(np.maximum(1.0 - 4.0 * sf * sf, 0.0))
    h = I['th'] * (0.55 + 0.45 * np.sqrt(np.maximum(1.0 - s * s, 0.0))) * (0.4 + 0.6 * prof) \
        * (1.0 - 0.45 * t)
    return h, cov


# -------------------------------------------------------------------------------------- materials
# Each material function takes a Ctx and returns dict(height [cm], albedo [sRGB float HxWx3],
# rough, metal (array or scalar), ao (optional), nstrength (optional normal multiplier),
# nblur (optional height pre-blur in cm used only for the normal map)).

def m_ground_mud(c):
    T, rng = c.T, c.rng
    H = c.noise(260, 10, beta=1.9) * 2.0
    clods = c.ridged(30, 5, beta=1.3)
    H += c.noise(30, 4, beta=1.5) * 0.5 + clods * 0.5
    H += c.noise(4, 0.8, beta=1.4) * 0.05 + c.noise(1.0, 0.25) * 0.008
    # a pair of cart ruts meandering along V, fading in and out
    mean = c.noise1d(200, 50, beta=1.6) * F32(9.0 / T)
    x0 = rng.random()
    fade = sstep(-1.2, 0.2, c.noise1d(260, 70))[:, None]
    for k, xo in enumerate((0.0, 130.0 / T)):
        d = c.torus(c.x - x0 - xo - mean[:, None]) * T + c.noise(20, 4) * 1.2
        wdt = 7.0 + 1.5 * k
        rut = -3.6 * np.exp(-(d / wdt) ** 2) + 1.1 * np.exp(-((np.abs(d) - 1.7 * wdt) / (0.7 * wdt)) ** 2)
        H += rut * fade
    pn = c.noise(3.0, 0.8)
    prints = c.scatter(16, shp_print, layers=2, length=(3.5, 6.0), aspect=(0.6, 0.85), density=0.4,
                       extra=lambda r, s: {'dep': r.uniform(0.5, 1.1, s), 'curve': r.uniform(0.0, 1.0, s)})
    ph = np.where(prints['mask'], prints['h'], 0.0) * sstep(0.2, 0.7, c.unoise(90, 20))
    H += c.blur(c.warp(ph, c.noise(4, 1) * F32(0.4 / T), c.noise(4, 1) * F32(0.4 / T)), 0.25)
    # half-buried stones and grit
    stones = c.scatter(32, shp_pebble, layers=2, length=(0.6, 2.4), aspect=(0.55, 0.95), density=0.14,
                       z=(-1.1, -0.3), fields={'pn': pn},
                       extra=lambda r, s: {'hh': r.uniform(0.6, 0.9, s), 'rough': r.uniform(0.3, 1.0, s)})
    grit = c.scatter(128, shp_pebble, layers=1, length=(0.15, 0.45), aspect=(0.6, 1.0), density=0.22,
                     z=(-0.25, -0.05), fields={'pn': pn},
                     extra=lambda r, s: {'hh': r.uniform(0.6, 0.9, s), 'rough': r.uniform(0.3, 1.0, s)})
    Hs = c.blur(H, 2.5)
    st_h = np.where(stones['mask'], Hs + stones['h'], -np.inf)
    gr_h = np.where(grit['mask'], Hs + grit['h'], -np.inf)
    is_st = st_h > H
    H = np.where(is_st, st_h, H)
    is_gr = (gr_h > H) & ~is_st
    H = np.where(is_gr, gr_h, H)
    # standing water in the lowest hollows (relative to the surrounding ground)
    Hb = c.blur(H, 20.0)
    rel = H - Hb
    lvl = Hb + F32(float(np.percentile(rel[::4, ::4], 7)))
    water = sstep(0.06, -0.06, H - lvl)
    shore = sstep(1.2, 0.0, H - lvl)
    H = np.maximum(H, lvl + c.noise(30, 6) * 0.01)
    wet = np.clip(shore * 0.8 + 0.35 * c.unoise(80, 12, beta=1.3) - 0.1 + sstep(0.5, -1.0, rel) * 0.3, 0.0, 1.0)
    # colour: drier crusty ridges, dark wet lows
    tone = c.unoise(160, 6, beta=1.1)
    mud = ramp(tone, [(0.0, '#2a221c'), (0.45, '#372c23'), (0.8, '#43372b'), (1.0, '#4b3f32')])
    ridge = sstep(0.1, 1.2, H - c.blur(H, 6.0))
    mud = mixc(mud, '#55483a', ridge * 0.5)
    mud = mixc(mud, '#3b3731', sstep(0.4, 0.9, c.unoise(25, 2, beta=1.0)) * 0.35)    # grey silt film
    mud = shade(mud, 1.0 + 0.07 * c.noise(2.0, 0.3, beta=1.0))
    mud = shade(mud, 1.0 - 0.3 * wet)
    spal = palette(['#57524b', '#4b4742', '#5e5549', '#45423f', '#625b50', '#504a44'])
    inst = stones['inst']
    scol = spal[(inst['r0'] * len(spal)).astype(int) % len(spal)] * (0.8 + 0.35 * inst['r1'])[:, None]
    srgb = scol[stones['id']]
    srgb = shade(srgb, 1.0 + 0.12 * c.noise(1.5, 0.25))
    film = np.clip(sstep(1.0, 0.0, st_h - Hs) * 0.85 + 0.25 * c.unoise(6, 1), 0.0, 1.0)
    srgb = lerp(srgb, mud, film[..., None] * 0.8)
    srgb = shade(srgb, 1.0 - 0.25 * wet)
    gcol = shade(mixc(mud, '#5a5248', 0.6), 0.85 + 0.3 * hash01(grit['id'].astype(F32)))
    alb = np.where(is_st[..., None], srgb, np.where(is_gr[..., None], gcol, mud))
    alb = lerp(alb, shade(alb, 0.78), water[..., None])
    rough = 0.9 - 0.55 * wet + 0.04 * c.noise(5, 0.5)
    rough = np.where(is_st, 0.7 - 0.3 * wet, rough)
    rough = lerp(rough, 0.04 + 0.03 * c.unoise(8, 2), water)
    ao = c.ao(H, (0.4, 1.5, 5.0), 0.9)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.9, nmacro=0.6)


def m_ground_autumngrass(c):
    """Autumn meadow. The value structure is built from the large scale down: tussocks (20-70 cm),
    lodged swathes and colour patches (0.5-2 m) and rare bald patches carry most of the contrast;
    single blades vary by only a few percent, so the set still reads at 5-20 m instead of mipping
    down to a flat carpet, and their sub-centimetre relief stays out of the normals (nblur)."""
    rng = c.rng
    clump = c.unoise(70, 18, beta=1.4)                                 # tussocks
    bald = sstep(0.1, 0.03, c.unoise(90, 25, beta=1.6))                # bare-soil patches
    swathe = sstep(0.55, 0.82, c.unoise(200, 45, beta=1.7))           # lodged, flattened grass
    patch = c.unoise(160, 35, beta=1.5)                               # colour patches
    soil_h = c.noise(80, 1.0, beta=1.4) * 0.5 + (clump - 0.5) * 1.6
    flow = c.noise(240, 60, beta=2.0) * 1.4 + F32(rng.uniform(0, TAU))
    cover = c.unoise(170, 10, beta=1.2)
    dens = (0.6 + 0.4 * sstep(0.15, 0.6, cover)) * (1.0 - 0.85 * bald)
    nlay = 16
    blades = c.scatter(64, shp_blade, layers=nlay, length=(2.6, 5.4), aspect=(0.055, 0.095),
                       angle=flow, spread=0.55, density=dens, zstep=0.3, z=(0.0, 0.3), vpad=0.18,
                       zfield=(clump - 0.5) * 3.0 * (1.0 - swathe * 0.7),
                       extra=lambda r, s: {'bend': (r.random(s) - 0.5) * 0.35,
                                           'th': r.uniform(0.08, 0.16, s),
                                           'lift': r.uniform(0.0, 0.5, s)})
    top = nlay * 0.3
    pn = c.noise(2.5, 0.6)
    leaves = c.scatter(32, shp_leaf, layers=2, length=(3.0, 5.2), aspect=(0.42, 0.62),
                       density=0.08 + 0.14 * c.unoise(120, 20) + 0.3 * bald, z=(top * 0.35, top + 0.6),
                       fields={'pn': pn}, extra=_leaf_extra)
    H = soil_h.copy()
    # the under-layer is dead grass and soil, close to the blades' colour (not a dark void)
    alb = ramp(c.unoise(30, 2.0), [(0, '#5e4630'), (0.6, '#6a5036'), (1, '#74593c')])
    alb = lerp(alb, ramp(c.unoise(20, 2.0), [(0, '#4e3c2c'), (1, '#5c4634')]), bald[..., None])
    alb = shade(alb, 0.95 + 0.08 * c.unoise(4, 0.5))
    rough = np.full(H.shape, 0.93, F32)
    bi = blades['inst']
    # hue from the patch field (straw / ochre / rust / olive), only a little jitter per blade
    hue = np.clip(c.sample(patch, bi['X'], bi['Y']) * 0.85 + bi['r0'] * 0.25 - 0.05, 0, 1)
    bcol = ramp(hue, [(0.0, '#6a4a2e'), (0.2, '#7e5332'), (0.4, '#8f6a3e'), (0.58, '#8a5534'),
                      (0.75, '#7c4a2c'), (0.88, '#94804f'), (1.0, '#6f6a3e')])
    bcol = bcol * (0.93 + 0.14 * bi['r1'])[:, None]
    bcol = bcol * (0.88 + 0.12 * bi['layer'] / (nlay - 1))[:, None]
    tuss = c.sample(clump, bi['X'], bi['Y'])
    bcol = bcol * (0.8 + 0.4 * tuss)[:, None]                          # tussock tops catch the light
    lodged = c.sample(swathe, bi['X'], bi['Y'])
    bcol = lerp(bcol, bcol * 1.15, lodged[:, None])                     # lodged blades: lighter
    m = blades['mask']
    t = (blades['u'] + 1.0) * 0.5
    edge = np.abs(blades['v']) / (bi['asp'][blades['id']] * (1.0 - t * t) + 1e-3)
    bc = bcol[blades['id']] * (0.86 + 0.2 * t)[..., None] * (1.0 - 0.08 * np.clip(edge, 0, 1) ** 2)[..., None]
    # the scatter stacks layers 0.3 cm apart; keep only 30 % of that in the relief, so blade edges
    # are not 0.3 cm cliffs one pixel wide (the tussock lift stays whole)
    hb = blades['h'] - F32(0.3 * 0.7) * bi['layer'][blades['id']]
    H = np.where(m, np.maximum(H, hb), H)
    alb = np.where(m[..., None], bc, alb)
    rough = np.where(m, 0.8 + 0.06 * bi['r2'][blades['id']] - 0.06 * swathe, rough)
    lh = leaves['h'] - F32(top * 0.6)
    lm = leaves['mask'] & (lh > H)
    lc = _leaf_colours(c, leaves, ['#7a3a20', '#6a2e22', '#8a5628', '#6a4628', '#86643a', '#5c3a24'])
    H = np.where(lm, lh, H)
    alb = np.where(lm[..., None], lc, alb)
    rough = np.where(lm, 0.68, rough)
    alb = shade(alb, 0.93 + 0.14 * c.unoise(300, 60, beta=1.4))     # broad brightness swell
    alb = saturate(alb, 0.88)
    ao = c.ao(H, (0.4, 1.5, 6.0), 0.8)
    alb = cavity_shade(alb, 1.0 - ao, 1.2, 0.12)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.45, nblur=0.3, nmacro=1.2)


def _leaf_extra(r, s):
    lobed = r.random(s) < 0.45
    return {'lobe': np.where(lobed, r.uniform(0.15, 0.3, s), r.uniform(0.0, 0.05, s)),
            'nlob': np.where(lobed, r.uniform(2.5, 4.0, s), r.uniform(5.0, 8.0, s)),
            'nv': r.uniform(5.0, 8.0, s), 'cup': r.uniform(-0.1, 0.35, s),
            'fold': r.uniform(0.0, 0.25, s), 'curl': r.uniform(0.0, 0.3, s)}


def _leaf_colours(c, sc, hexes, decay=0.35):
    """Per-leaf colours with veins, darker midrib and browned (decayed) edges."""
    inst = sc['inst']
    pal = palette(hexes)
    n = len(pal)
    k = (inst['r0'] * n).astype(int) % n
    k2 = (k + 1) % n
    col = lerp(pal[k], pal[k2], (inst['r2'] * 0.5)[:, None]) * (0.75 + 0.35 * inst['r1'])[:, None]
    base = col[sc['id']]
    u, v = sc['u'], sc['v']
    t = np.clip((u + 1.0) * 0.5, 0, 1)
    asp = inst['asp'][sc['id']]
    aq = np.clip(np.abs(v) / (asp * np.sqrt(np.maximum(np.sin(np.pi * t), 1e-3)) * (1.2 - 0.4 * t)), 0, 1)
    nv = inst['nv'][sc['id']] if 'nv' in inst else 6.0
    vein = np.abs((t * nv - aq * 0.7) % 1.0 - 0.5)
    lines = np.maximum(np.exp(-(aq / 0.06) ** 2), sstep(0.07, 0.02, vein) * 0.6)
    base = shade(base, 1.0 - 0.28 * lines)
    brown = sstep(0.55, 1.0, aq) * (0.4 + 0.6 * c.unoise(3, 0.6))
    base = lerp(base, shade(base, 0.55), (brown * decay)[..., None])
    base = shade(base, 0.9 + 0.2 * c.unoise(1.2, 0.25))
    return base


def m_ground_cobble(c):
    T, rng = c.T, c.rng
    wx = c.noise(40, 10, beta=2.0) * F32(0.011)
    wy = c.noise(40, 10, beta=2.0) * F32(0.011)
    vo = c.voronoi(16, jitter=1.0, warp=(wx, wy), relax=1)
    cid, n = vo['id'], vo['n']
    gap = 0.8 + 0.6 * c.unoise(15, 4)
    e = vo['edge'] * T - gap + c.noise(6, 2.0, beta=2.0) * 0.25
    R = rng.uniform(5.0, 8.0, n).astype(F32)[cid]
    p = np.clip(e / R, 0, 1)
    prof = np.sqrt(np.maximum(1.0 - (1.0 - p) ** 2, 0.0))
    flat = rng.uniform(0.78, 0.97, n).astype(F32)[cid]
    prof = np.minimum(prof, flat + (prof - flat) * 0.3)          # traffic-flattened tops
    sh = rng.uniform(2.6, 4.0, n).astype(F32)[cid]
    tx = rng.normal(0, 0.05, n).astype(F32)[cid]
    ty = rng.normal(0, 0.05, n).astype(F32)[cid]
    tilt = -(vo['mx'] * tx + vo['my'] * ty) * T
    chips = sstep(0.86, 0.94, c.unoise(6, 2.0)) * sstep(0.35, 0.0, p) * 0.6
    surf = c.noise(8, 1.0, beta=2.0) * 0.12 + c.noise(1.5, 0.3, beta=1.5) * 0.012
    Hst = sh * prof - 1.0 + tilt + surf * p - chips
    Hmud = -0.45 + c.noise(30, 2, beta=1.6) * 0.25 + c.noise(1.0, 0.25) * 0.02
    pn = c.noise(1.0, 0.25)
    grit = c.scatter(128, shp_pebble, layers=2, length=(0.15, 0.55), aspect=(0.55, 1.0), density=0.35,
                     z=(-0.25, 0.0), fields={'pn': pn},
                     extra=lambda r, s: {'hh': r.uniform(0.5, 0.8, s), 'rough': r.uniform(0.3, 1.0, s)})
    gh = np.where(grit['mask'], Hmud + grit['h'], -np.inf)
    is_gr = gh > Hmud
    Hmud = np.where(is_gr, gh, Hmud)
    is_st = Hst > Hmud
    H = np.maximum(Hst, Hmud)
    ao = c.ao(H, (0.5, 1.6, 5.0), 1.0)
    spal = palette(['#5b5852', '#4f4b46', '#5f574b', '#474a4d', '#5a5247', '#43403c', '#635c50', '#514e49'])
    pick = rng.integers(0, len(spal), n)
    val = rng.uniform(0.8, 1.12, n).astype(F32)
    scol = (spal[pick] * val[:, None])[cid]
    scol = shade(scol, 1.0 + 0.07 * c.noise(5, 0.6, beta=1.4) + 0.04 * c.noise(0.8, 0.15))
    speck = sstep(0.8, 0.92, c.unoise(0.5, 0.12))
    scol = mixc(scol, '#6e6961', speck * 0.3)
    mudc = ramp(c.unoise(30, 3), [(0, '#211a15'), (1, '#30261e')])
    dirt = np.clip((1.0 - p) ** 2 * 0.9 + 0.25 * (c.unoise(80, 6, beta=1.0) - 0.5), 0, 1)
    scol = lerp(scol, shade(mudc, 1.3), dirt[..., None] * 0.8)
    polish = sstep(0.8, 1.0, prof) * (1.0 - dirt)
    scol = shade(scol, 1.0 + 0.1 * polish)
    film = sstep(0.35, 0.95, c.unoise(150, 10, beta=1.0))
    scol = lerp(scol, shade(mudc, 1.45), film[..., None] * 0.3)
    gcol = ramp(hash01(grit['id'].astype(F32)), [(0, '#3e3a35'), (1, '#5a554c')])
    mudc = np.where(is_gr[..., None], gcol, mudc)
    alb = np.where(is_st[..., None], scol, mudc)
    alb = cavity_shade(alb, 1.0 - ao, 1.3)
    damp = c.unoise(160, 8, beta=1.0)
    alb = shade(alb, 1.0 - 0.12 * sstep(0.5, 0.9, damp))                # damp patches read at range
    rough = np.where(is_st, 0.8 + 0.05 * c.noise(3, 0.4) - 0.1 * polish, 0.9)
    rough = rough - 0.14 * sstep(0.5, 0.9, damp)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.7, nmacro=0.5)


def m_ground_scorched(c):
    T, rng = c.T, c.rng
    H = c.noise(260, 10, beta=1.9) * 1.6 + c.noise(30, 3, beta=1.5) * 0.25
    wx = c.noise(40, 8) * F32(0.008)
    wy = c.noise(40, 8) * F32(0.008)
    vo = c.voronoi(16, jitter=1.0, warp=(wx, wy), relax=1)
    ed = vo['edge'] * T + c.noise(3, 0.6, beta=1.4) * 0.25
    cw = 0.35 + 0.65 * c.unoise(40, 6) ** 1.5
    crack = sstep(cw + 0.35, cw * 0.4, ed)
    curl = sstep(6.0, 0.0, ed) * 0.6
    vo2 = c.voronoi(64, jitter=1.0, warp=(wx, wy), relax=1)
    m2 = sstep(0.45, 0.7, c.unoise(40, 4, beta=1.0))
    crack2 = sstep(0.25, 0.04, vo2['edge'] * T + c.noise(2, 0.4) * 0.1) * m2
    cell_h = rng.normal(0, 0.35, vo['n']).astype(F32)[vo['id']]
    Hp = H + cell_h + curl - crack * 2.2 - crack2 * 0.6
    Hp += c.noise(6, 0.6, beta=1.4) * 0.1 + c.noise(1.0, 0.2) * 0.012
    # ash settles in the cracks and hollows; char coats the raised crust
    lowness = c.blur(Hp, 6.0) - Hp
    ashm = np.clip(0.6 * c.unoise(110, 6, beta=1.0) + sstep(0.0, 1.2, lowness) * 0.6 - 0.05, 0, 1)
    ash = sstep(0.3, 0.7, ashm)
    H = lerp(Hp, np.maximum(Hp, c.blur(Hp, 2.0) + 0.1) + c.noise(3, 0.4) * 0.05, ash * 0.85)
    charm = c.unoise(70, 3, beta=1.0) * 0.7 + sstep(-0.3, 1.0, Hp - c.blur(Hp, 10.0)) * 0.4
    char = sstep(0.45, 0.85, charm) * (1.0 - ash)
    pn = c.noise(1.5, 0.3)
    chunks = c.scatter(32, shp_chunk, layers=1, length=(0.8, 2.6), aspect=(0.4, 0.9), density=0.18,
                       z=(-0.6, -0.1), fields={'pn': pn}, extra=lambda r, s: {'hh': r.uniform(0.5, 1.2, s)})
    bone = c.scatter(8, shp_splinter, layers=2, length=(3.0, 9.0), aspect=(0.1, 0.22), density=0.2,
                     z=(-0.7, -0.2), fields={'pn': c.noise(6, 2.0) * 0.4},
                     extra=lambda r, s: {'hh': r.uniform(0.8, 1.6, s)})
    Hs = c.blur(H, 2.0)
    ch = np.where(chunks['mask'], Hs + chunks['h'], -np.inf)
    bh = np.where(bone['mask'], Hs + bone['h'], -np.inf)
    is_ch = ch > H
    H = np.where(is_ch, ch, H)
    is_bn = bh > H
    H = np.where(is_bn, bh, H)
    ao = c.ao(H, (0.4, 1.5, 5.0), 1.0)
    earth = ramp(c.unoise(110, 8, beta=1.2), [(0, '#2e2925'), (0.5, '#3a342e'), (1, '#463e36')])
    ashc = ramp(c.unoise(6, 0.6), [(0, '#585550'), (0.5, '#67645f'), (1, '#77736d')])
    alb = lerp(earth, ashc, (ash * 0.9)[..., None])
    alb = mixc(alb, '#5a5650', curl * (1.0 - ash) * 0.35)           # ash-dusted curled rims
    charc = ramp(c.unoise(4, 0.5), [(0, '#1b1918'), (1, '#2a2624')])
    alb = lerp(alb, charc, (char * 0.8)[..., None])
    rust = sstep(0.8, 0.95, c.unoise(40, 4, beta=1.0)) * (1 - ash) * (1 - char)
    alb = mixc(alb, '#4a3326', rust * 0.35)
    alb = shade(alb, 1.0 + 0.08 * c.noise(2.5, 0.25))
    alb = shade(alb, 1.0 - 0.4 * np.clip(crack * (1.0 - 0.6 * ash) + crack2 * 0.6, 0, 1))
    cc = ramp(hash01(chunks['id'].astype(F32)), [(0, '#191716'), (1, '#2b2724')])
    cc = shade(cc, 1.0 + 0.15 * c.noise(0.6, 0.15))
    alb = np.where(is_ch[..., None], cc, alb)
    bi = bone['inst']
    bcol = ramp(bi['r0'], [(0, '#857b68'), (0.5, '#958b77'), (1, '#a1967f')])[bone['id']]
    bcol = mixc(bcol, '#4a423a', np.clip(sstep(0.55, 0.95, c.unoise(1.5, 0.3)) + 0.4 * char, 0, 1) * 0.55)
    alb = np.where(is_bn[..., None], bcol, alb)
    alb = cavity_shade(alb, 1.0 - ao, 1.2)
    rough = 0.9 + 0.06 * ash - 0.08 * char
    rough = np.where(is_ch, 0.7, np.where(is_bn, 0.66, rough))
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.75, nmacro=0.5)


def _root_field(c, n_roots, rad=(1.8, 4.5)):
    """Long, gently curving, partly buried tileable roots.

    Returns (height cm with -inf off-root, axial coordinate in cm for bark texturing)."""
    rng, T = c.rng, c.T
    H = np.full((c.N, c.N), -np.inf, F32)
    A = np.zeros((c.N, c.N), F32)
    for k in range(n_roots):
        horiz = k % 2 == 0
        along = c.x if horiz else c.y
        across = c.y if horiz else c.x
        c0 = rng.random()
        path = c.noise1d(rng.uniform(150, 300), 40, beta=2.0) * F32(rng.uniform(8, 16) / T)
        slope = np.gradient(np.concatenate([path[-1:], path, path[:1]]))[1:-1] * c.N
        r0 = rng.uniform(*rad)
        thick = r0 * (0.7 + 0.3 * np.tanh(c.noise1d(120, 30)))
        bury = np.clip(0.2 + 0.55 * c.noise1d(150, 40, beta=1.5), 0.0, 1.2)
        if horiz:
            pth, slp, th, bu = path[None, :], slope[None, :], thick[None, :], bury[None, :]
        else:
            pth, slp, th, bu = path[:, None], slope[:, None], thick[:, None], bury[:, None]
        sd = c.torus(across - c0 - pth) * T / np.sqrt(1.0 + slp * slp)
        q = np.abs(sd) / th
        hr = th * (np.sqrt(np.maximum(1.0 - q * q, 0.0)) - bu)
        hr = np.where((q < 1.0) & (hr > 0), hr, -np.inf).astype(F32)
        upd = hr > H
        H = np.where(upd, hr, H)
        A = np.where(upd, (along * T + k * 37.0).astype(F32), A)
    return H, A


def m_ground_forestfloor(c):
    soil = c.noise(120, 1.5, beta=1.6) * 1.2 + c.noise(1.2, 0.3) * 0.02
    pn = c.noise(2.0, 0.4)
    litter = sstep(0.1, 0.7, c.unoise(90, 8, beta=1.2))
    needles = c.scatter(64, shp_blade, layers=7, length=(1.0, 2.2), aspect=(0.035, 0.05),
                        density=0.45 + 0.5 * litter, zstep=0.08, vpad=0.1,
                        extra=lambda r, s: {'bend': (r.random(s) - 0.5) * 0.2, 'th': np.full(s, 0.06),
                                            'lift': np.zeros(s)})
    leaves = c.scatter(32, shp_leaf, layers=7, length=(2.0, 4.4), aspect=(0.38, 0.65),
                       density=0.5 + 0.45 * litter, z=(0.0, 0.5), zstep=0.2, fields={'pn': pn}, extra=_leaf_extra)
    twigs = c.scatter(8, shp_blade, layers=2, length=(6.0, 16.0), aspect=(0.012, 0.022), density=0.5,
                      z=(0.2, 0.9), vpad=0.1,
                      extra=lambda r, s: {'bend': (r.random(s) - 0.5) * 0.15, 'th': r.uniform(0.2, 0.4, s),
                                          'lift': np.zeros(s)})
    Hs = c.blur(soil, 3.0)
    H = soil.copy()
    alb = ramp(c.unoise(20, 2), [(0, '#2a2119'), (1, '#372b20')])
    rough = np.full(H.shape, 0.92, F32)

    def put(mask, hh, col, r):
        nonlocal H, alb, rough
        m = mask & (hh > H)
        H = np.where(m, hh, H)
        alb = np.where(m[..., None], col, alb)
        rough = np.where(m, r, rough)
        return m

    ni = needles['inst']
    ncol = ramp(ni['r0'], [(0, '#3d2a1d'), (0.4, '#5a3a25'), (0.75, '#6a462a'), (1, '#4e3d2a')])
    ncol = ncol * (0.82 + 0.18 * ni['layer'] / 6.0)[:, None]
    put(needles['mask'], Hs + needles['h'], ncol[needles['id']] * (0.8 + 0.25 * (needles['u'] + 1) * 0.5)[..., None],
        0.7)
    lc = _leaf_colours(c, leaves, ['#4b3626', '#3c2b1f', '#58402c', '#2e231b', '#64492d', '#4a3020', '#55402a'],
                       decay=0.6)
    lc = shade(lc, (0.8 + 0.2 * np.minimum(leaves['inst']['layer'][leaves['id']] / 4.0, 1.0)))
    put(leaves['mask'], Hs + leaves['h'], lc, 0.72)
    tc = ramp(hash01(twigs['id'].astype(F32)), [(0, '#2c241e'), (1, '#463a30')])
    put(twigs['mask'], Hs + twigs['h'], tc, 0.8)
    roots, ra = _root_field(c, 4)
    rm = np.isfinite(roots)
    bark = c.noise(3, 0.4, beta=1.0, aniso=(1, 1))
    ridges = 0.5 + 0.5 * np.sin(ra * 2.2 + bark * 1.5)
    rcol = ramp(np.clip(0.35 + 0.3 * bark + 0.3 * ridges * 0.5, 0, 1),
                [(0, '#2a2119'), (0.5, '#3a2f26'), (1, '#4c4034')])
    rcol = shade(rcol, 0.75 + 0.35 * sstep(0.0, 3.0, roots))
    rmoss = sstep(0.55, 0.8, c.unoise(30, 3, beta=1.0)) * sstep(0.5, 2.5, roots)
    rcol = mixc(rcol, '#2c3520', rmoss * 0.7)
    put(rm, Hs + roots + np.where(rm, bark * 0.08, 0.0), rcol, 0.8)
    # moss cushions in damp hollows and creeping over roots
    mm = np.clip(0.75 * c.unoise(90, 4, beta=1.0) + 0.35 * sstep(0.0, -1.5, soil - c.blur(soil, 20.0)), 0, 1)
    mm = sstep(0.48, 0.72, mm)
    mossh = c.blur(mm, 1.5) * 1.6 + (c.noise(0.8, 0.2) * 0.2 + c.noise(4, 0.8) * 0.25) * mm
    mcol = ramp(c.unoise(3, 0.3), [(0, '#1e2416'), (0.4, '#28301c'), (0.8, '#333c22'), (1, '#3f4628')])
    mcol = mixc(mcol, '#3a3a24', sstep(0.4, 0.9, c.unoise(30, 3)) * 0.4)
    mcol = shade(mcol, 0.7 + 0.4 * sstep(0.0, 1.0, mm))
    put((mm > 0.02) & (Hs + mossh - 0.5 > H), Hs + mossh - 0.5, mcol, 0.96)
    alb = shade(alb, 0.78 + 0.44 * c.unoise(70, 14, beta=1.4))          # damp dark / dry light litter
    ao = c.ao(H, (0.4, 1.5, 5.0), 1.0)
    alb = cavity_shade(alb, 1.0 - ao, 1.2)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.5, nblur=0.15, nmacro=0.7)


def m_stone_masonry(c):
    T, rng = c.T, c.rng
    wx = c.noise(70, 15) * F32(0.004)
    wy = c.noise(70, 15) * F32(0.004)
    lay = Rows(c, row_cm=(26.0, 44.0), block_cm=(30.0, 85.0), split=0.25)
    g = lay.eval(c.x + wx, c.y + wy)
    bid = g['id']
    n = lay.nid
    joint = 0.9 + 0.8 * c.unoise(30, 6)
    bites = sstep(0.84, 0.97, c.unoise(16, 4, beta=1.6)) * 2.2
    e = g['ed'] - joint + c.noise(12, 3, beta=1.6) * 0.8 - bites
    R = rng.uniform(1.5, 3.5, n).astype(F32)[bid]
    p = np.clip(e / R, 0, 1)
    prof = np.sqrt(np.maximum(1.0 - (1.0 - p) ** 2, 0.0))
    uu, vv = g['u'] * 2 - 1, g['v'] * 2 - 1
    bulge = (1.0 - uu ** 4) * (1.0 - vv ** 4) * rng.uniform(0.4, 1.6, n).astype(F32)[bid]
    tilt = ((g['u'] - 0.5) * g['w'] * rng.normal(0, 0.012, n).astype(F32)[bid]
            + (g['v'] - 0.5) * g['h'] * rng.normal(0, 0.02, n).astype(F32)[bid])
    fv = c.voronoi(16, jitter=1.0, relax=1, edge=False)
    fax = rng.normal(0, 0.12, fv['n']).astype(F32)[fv['id']]
    fay = rng.normal(0, 0.12, fv['n']).astype(F32)[fv['id']]
    pitch = c.blur(-(fv['mx'] * fax + fv['my'] * fay) * T, 0.5)
    chisel = (pitch * 0.6 + c.ridged(14, 2.5, beta=1.4) * 0.3 + c.noise(5, 0.8, beta=1.5) * 0.15
              + c.noise(1.0, 0.25) * 0.012)
    Hb = 2.8 * prof + (bulge + tilt + chisel) * prof - 2.8
    Hm = -2.4 + c.noise(6, 0.5, beta=1.4) * 0.15 + c.noise(0.8, 0.2) * 0.015
    is_b = Hb > Hm
    H = np.maximum(Hb, Hm)
    ao = c.ao(H, (0.5, 1.8, 6.0), 1.0)
    cav = 1.0 - ao
    spal = palette(['#5b554d', '#55504a', '#615a4f', '#57504a', '#524d47', '#5e584f', '#56514a', '#58524c'])
    pick = rng.integers(0, len(spal), n)
    val = rng.uniform(0.9, 1.1, n).astype(F32)
    bc = (spal[pick] * val[:, None])[bid]
    bc = shade(bc, 1.0 + 0.08 * c.noise(20, 3.0, beta=1.4) + 0.02 * c.noise(1.0, 0.2))
    edgew = sstep(0.0, 0.4, p) * sstep(1.0, 0.5, p)
    bc = saturate(shade(bc, 1.0 + 0.3 * edgew), 1.0 - 0.2 * edgew[..., None])   # worn arrises
    streak = c.unoise(50, 2.5, aniso=(1, 9))
    grime = sstep(0.55, 0.9, streak) * (0.4 + 0.6 * np.exp(-g['v'] * 2.5)) * sstep(0.25, 0.7, c.unoise(150, 20))
    bc = shade(bc, 1.0 - 0.3 * grime)
    mortar = ramp(c.unoise(10, 1), [(0, '#4e4a42'), (1, '#5c574e')])
    alb = np.where(is_b[..., None], bc, mortar)
    alb = cavity_shade(alb, cav)
    moss = sstep(0.3, 0.6, cav + 0.55 * (c.unoise(30, 2, beta=1.0) - 0.5)) * sstep(0.3, 0.75, c.unoise(120, 15))
    mcol = ramp(c.unoise(2, 0.3), [(0, '#3e4628'), (0.5, '#4a5430'), (1, '#566038')])
    alb = lerp(alb, mcol, (moss * 0.8)[..., None])
    H = H + moss * (0.2 + 0.12 * c.noise(0.8, 0.2))
    rough = np.where(is_b, 0.82 + 0.05 * c.noise(5, 0.5), 0.9)
    rough = lerp(rough, 0.95, moss) - 0.15 * edgew
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.6, nmacro=0.5)


def m_stone_rock(c):
    T, rng = c.T, c.rng
    wx = c.noise(40, 10) * F32(0.005)
    wy = c.noise(40, 10) * F32(0.005)
    vo = c.voronoi(8, jitter=1.0, warp=(wx, wy), relax=1)
    n = vo['n']
    ax = rng.normal(0, 0.3, n).astype(F32)[vo['id']]
    ay = rng.normal(0, 0.3, n).astype(F32)[vo['id']]
    off = rng.normal(0, 2.0, n).astype(F32)[vo['id']]
    facets = c.warp2(c.blur(-(vo['mx'] * ax + vo['my'] * ay) * T + off, 0.5), 260, 22)
    vo2 = c.voronoi(16, jitter=1.0, warp=(wx, wy), relax=1)
    ax2 = rng.normal(0, 0.22, vo2['n']).astype(F32)[vo2['id']]
    ay2 = rng.normal(0, 0.22, vo2['n']).astype(F32)[vo2['id']]
    off2 = rng.normal(0, 0.6, vo2['n']).astype(F32)[vo2['id']]
    facets2 = c.warp2(c.blur(-(vo2['mx'] * ax2 + vo2['my'] * ay2) * T + off2, 0.4), 140, 11)
    big = c.noise(300, 12, beta=2.0) * 5.0
    rid = c.ridged(60, 6, beta=1.5) * 2.5
    frac = sstep(1.0, 0.0, vo['edge'] * T + c.noise(4, 0.8) * 0.4) * sstep(0.3, 0.6, c.unoise(80, 10))
    det = (c.noise(15, 1.5, beta=1.4) * 0.6 + c.ridged(5, 0.8, beta=1.2) * 0.3
           + c.noise(1.2, 0.25) * 0.015)
    H = big + rid + facets * 0.55 + facets2 * 0.35 - frac * 1.2 + det
    ao = c.ao(H, (0.6, 2.5, 8.0), 1.0)
    cav = 1.0 - ao
    hi = sstep(-0.3, 1.5, H - c.blur(H, 8.0))
    tone = c.unoise(180, 10, beta=1.2)
    alb = ramp(tone, [(0, '#48494a'), (0.35, '#525049'), (0.7, '#58504a'), (1, '#4d4741')])
    alb = shade(alb, 1.0 + 0.1 * c.noise(25, 4, beta=1.4) + 0.025 * c.noise(1.2, 0.2))
    grain = sstep(0.75, 0.9, c.unoise(0.6, 0.15))
    alb = mixc(alb, '#6c6861', grain * 0.12)
    alb = mixc(alb, '#6e6961', hi * 0.35)
    alb = shade(alb, 1.0 - 0.25 * frac)
    alb = cavity_shade(alb, cav, 1.5)
    # crusty lichen: clusters of small spots, denser on exposed highs
    cluster = sstep(0.45, 0.8, c.unoise(90, 15, beta=1.3) * 0.75 + hi * 0.35)
    spots = sstep(0.62, 0.7, c.unoise(3, 0.4, beta=1.0))
    lich = spots * cluster
    alb = mixc(alb, '#676a5b', lich * 0.6)
    lich2 = sstep(0.88, 0.94, c.unoise(2.5, 0.4)) * sstep(0.55, 0.8, c.unoise(120, 30))
    alb = mixc(alb, '#71553a', lich2 * 0.45)
    moss = sstep(0.3, 0.6, cav + 0.5 * (c.unoise(40, 3, beta=1.0) - 0.5)) * sstep(0.4, 0.75, c.unoise(150, 20))
    alb = mixc(alb, '#46502c', moss * 0.6)
    H = H + (lich * 0.03 + moss * 0.15)
    rough = 0.84 + 0.04 * c.noise(6, 0.5) + 0.06 * lich + 0.08 * moss - 0.08 * hi
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.34, nmacro=0.25)


def m_wood_planks(c):
    T, rng = c.T, c.rng
    lay = Rows(c, row_cm=(17.0, 24.0), block_cm=(70.0, 170.0))
    g = lay.eval(c.x, c.y)
    bid = g['id']
    n = lay.nid
    gap = 0.3 + 0.12 * c.unoise(30, 5)
    e = g['ed'] - gap + c.noise(6, 1.5, beta=1.5) * 0.06
    p = np.clip(e / 0.8, 0, 1)
    prof = np.sqrt(np.maximum(1.0 - (1.0 - p) ** 2, 0.0))
    off = rng.normal(0, 0.18, n).astype(F32)[bid]
    cup = (2 * g['v'] - 1) ** 2 * rng.uniform(0.05, 0.3, n).astype(F32)[bid]
    tcm = g['v'] * g['h']
    scm = g['u'] * g['w']
    # flat-sawn grain: rings are nested arches around a pith line that lies beside the board
    spacing = rng.uniform(0.55, 1.0, n).astype(F32)[bid]
    pith_t = rng.uniform(-25, -4, n).astype(F32) * np.where(rng.random(n) < 0.5, 1, -1)
    pith_t = np.where(pith_t > 0, pith_t + 24, pith_t).astype(F32)[bid]
    s0 = rng.uniform(0.2, 0.8, n).astype(F32)[bid] * g['w']
    stretch = rng.uniform(0.02, 0.06, n).astype(F32)[bid]
    wob = c.noise(90, 8, beta=1.6, aniso=(8, 1)) * 1.2 + c.noise(20, 2, aniso=(10, 1)) * 0.2
    kb = np.zeros_like(tcm)
    kcore = np.zeros_like(tcm)
    kring = np.zeros_like(tcm)
    kcount = 0
    for _ in range(60):
        if kcount >= 9:
            break
        kx, ky = rng.random(), rng.random()
        info = lay.eval(np.array([kx]), np.array([ky]))
        if not (0.25 < info['v'][0] < 0.75):
            continue
        kcount += 1
        r = rng.uniform(0.5, 1.5)
        dx = c.torus(c.x - kx) * T
        dy = c.torus(c.y - ky) * T
        same = (bid == info['id'][0])
        kb += same * (2.6 * r) * np.exp(-((dx / (3.5 * r)) ** 2 + (dy / (1.5 * r)) ** 2)) * np.sign(dy + 1e-3)
        dk = np.sqrt((dx / 1.15) ** 2 + dy ** 2) / r
        kcore = np.maximum(kcore, same * sstep(1.1, 0.8, dk))
        kring = np.maximum(kring, same * sstep(2.2, 1.0, dk) * (0.5 + 0.5 * np.cos(dk * 9.0)))
    rad = np.sqrt((tcm - pith_t + wob + kb) ** 2 + (stretch * (scm - s0)) ** 2)
    phase = rad / spacing
    # band-limit the rings: fade their contrast where they get close to the pixel pitch
    gy_, gx_ = np.gradient(phase)
    freq = np.sqrt(gx_ * gx_ + gy_ * gy_)
    aa = np.clip(1.0 - (freq / 0.3) ** 2, 0.0, 1.0)
    ring = 0.5 + 0.5 * np.cos(TAU * phase) * aa
    late = ring ** 4
    fib = c.noise(4, 0.3, aniso=(30, 1))
    rc = c.ridged(4, 0.8, aniso=(40, 1))
    checks = sstep(0.955, 0.99, rc) * sstep(0.55, 0.75, c.unoise(60, 15))
    H = (prof * 1.5 - 1.5 + (off + cup) * prof + late * 0.08 + fib * 0.025 - checks * 0.3
         - kcore * 0.08 + c.noise(30, 3, beta=1.5) * 0.04)
    nails = np.full(H.shape, 99.0, F32)
    halo = np.zeros(H.shape, F32)
    for k in range(lay.K):
        yc0, hh = lay.row_top(k), lay.hs[k]
        for jx in (0.125, 0.375, 0.625, 0.875):
            for vv in (0.28, 0.72):
                cx = jx + rng.normal(0, 0.003)
                cy = yc0 + hh * (vv + rng.normal(0, 0.03))
                info = lay.eval(np.array([cx]), np.array([cy]))
                if info['side'][0] < 2.0 or rng.random() < 0.15:
                    continue
                c.stamp(nails, cx, cy, 1.0, lambda dx, dy: np.sqrt(dx * dx + dy * dy), np.minimum)
                c.stamp(halo, cx, cy, 3.0, lambda dx, dy: np.exp(-(dx * dx * 2.0 + dy * dy * 0.5) / 1.5),
                        np.maximum)
    head = sstep(0.5, 0.38, nails)
    dent = sstep(1.0, 0.45, nails) * (1 - head)
    H = H - dent * 0.07 + head * 0.02
    pal = palette(['#3e2e22', '#4a3829', '#35281e', '#4f4236', '#463a30', '#3b3027'])
    pick = rng.integers(0, len(pal), n)
    val = rng.uniform(0.88, 1.1, n).astype(F32)
    alb = (pal[pick] * val[:, None])[bid]
    weather = np.clip(c.unoise(60, 2, beta=1.0, aniso=(10, 1)) * 0.7 + rng.random(n).astype(F32)[bid] * 0.4
                      - 0.15, 0, 1)
    alb = mixc(alb, '#56514a', weather * 0.45)
    alb = shade(alb, (1.0 - 0.28 * late) * (1.0 + 0.08 * fib))
    alb = shade(alb, 1.0 - 0.25 * kring)
    alb = shade(alb, 1.0 - 0.45 * kcore)
    alb = shade(alb, 1.0 - 0.4 * checks)
    alb = shade(alb, 1.0 - 0.2 * sstep(1.4, 0.0, e))
    alb = shade(alb, 1.0 - 0.45 * sstep(0.05, -0.05, e))             # the gap: deep, dirty wood, not black
    alb = mixc(alb, '#5a3a26', halo * 0.4)
    alb = mixc(alb, '#4a4440', head)
    grime = sstep(0.5, 0.9, c.unoise(60, 3, beta=1.0))
    alb = shade(alb, 1.0 - 0.15 * grime)
    rough = 0.8 + 0.06 * late - 0.05 * weather + 0.08 * (1 - p) + 0.04 * grime
    rough = lerp(rough, 0.55, head)
    ao = c.ao(H, (0.3, 1.0, 3.0), 1.0)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.7, nmacro=0.5)


def m_wood_bark(c):
    T = c.T
    wx = c.noise(90, 10, beta=1.8, aniso=(1, 2)) * F32(0.03)
    wy = c.noise(60, 15, beta=1.8) * F32(0.008)
    vo = c.voronoi((16, 4), jitter=0.95, warp=(wx, wy), metric=(1.0, 0.25), relax=1)
    ed = vo['edge'] * T                                    # ~horizontal cm to the nearest furrow
    fw = 0.4 + 0.6 * c.unoise(25, 5)
    plate = sstep(fw * 0.2, fw + 1.6, ed + c.noise(8, 2, beta=1.5) * 0.35)
    crest = sstep(0.0, 4.0, ed)
    # horizontal fissures break the plates into stacked blocks
    vo2 = c.voronoi((8, 16), jitter=0.9, warp=(wx, wy), metric=(1.0, 2.0), edge=False)
    blocks = sstep(0.05, 0.7, (vo2['f2'] - vo2['f1']) * T)
    hcr = c.ridged(10, 1.8, beta=1.2, aniso=(5, 1))
    hcrack = np.maximum(sstep(0.95, 0.985, hcr) * sstep(0.5, 0.7, c.unoise(25, 5)) * 0.6,
                        (1.0 - blocks) * sstep(0.3, 0.55, c.unoise(30, 6))) * plate
    fib = c.noise(6, 0.3, beta=1.1, aniso=(1, 12))
    strands = c.ridged(4, 0.5, beta=1.0, aniso=(1, 8))
    strands = c.warp(strands, wx * 0.5, wy * 0.5)
    flake = terrace(c.noise(12, 1.0, beta=1.6) * 1.5 + crest, 0.6, 4.0) * 0.25
    H = (3.6 * plate ** 0.7 + 1.2 * crest + plate * (flake + fib * 0.08 + strands * 0.22)
         - hcrack * 1.3 + c.noise(100, 20, beta=1.8) * 0.8)
    ao = c.ao(H, (0.4, 1.5, 5.0), 1.1)
    t = np.clip(0.05 + 0.95 * sstep(0.05, 0.6, plate) * (0.65 + 0.35 * crest), 0, 1)
    alb = ramp(t, [(0, '#241b15'), (0.25, '#2c231c'), (0.55, '#382e26'), (0.8, '#433a31'), (1, '#4e453c')])
    alb = shade(alb, 1.0 + 0.08 * fib + 0.08 * c.noise(15, 1.5, beta=1.2) + 0.05 * flake / 0.25
                + 0.12 * (strands - 0.6) * plate)
    top = crest * plate
    alb = mixc(alb, '#57524a', top * 0.3 * sstep(0.2, 0.8, c.unoise(60, 3, beta=1.0)))
    alg = sstep(0.45, 0.85, c.unoise(70, 4, beta=1.0)) * plate * (1.0 - 0.6 * crest)
    alb = mixc(alb, '#343a2b', alg * 0.35)
    lich = sstep(0.86, 0.93, c.unoise(2.5, 0.4) * 0.7 + crest * 0.3) * plate
    alb = mixc(alb, '#66675a', lich * 0.55)
    alb = shade(alb, 1.0 - 0.35 * hcrack)
    alb = cavity_shade(alb, 1.0 - ao)
    rough = 0.9 + 0.05 * (1.0 - ao) - 0.04 * top
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.3, nmacro=0.35)


def m_roof_slate(c):
    rng = c.rng
    lay = Rows(c, row_cm=(14.0, 16.5), block_cm=(18.0, 30.0))
    g = lay.eval(c.x, c.y)
    yup = lay.row_top(g['row']) - 1e-5
    gu = lay.eval(c.x, yup)
    n = lay.nid
    ext = rng.uniform(0.2, 2.4, n).astype(F32)
    chip = rng.uniform(0.0, 3.0, n).astype(F32)
    jag = np.abs(c.noise(3.0, 0.8)) * 0.25 + np.clip(c.noise(7, 2.0) - 0.9, 0, None) * 1.5
    over = ext[gu['id']] - jag - chip[gu['id']] * sstep(3.5, 0.0, gu['side'])
    d = g['v'] * g['h']
    gap = 0.3
    covered = (d < over) & (gu['side'] > gap)
    off = rng.normal(0, 0.12, n).astype(F32)
    tlt = rng.normal(0, 0.02, n).astype(F32)
    s = 1.3
    hO = s * d / g['h'] + off[g['id']] + tlt[g['id']] * (g['u'] - 0.5) * g['w']
    hO = np.where(g['side'] < gap, hO - 0.8, hO - 0.5 * sstep(gap + 0.4, gap, g['side']))
    hU = (s * (gu['h'] + d) / gu['h'] + off[gu['id']] + tlt[gu['id']] * (gu['u'] - 0.5) * gu['w']
          - 0.35 * sstep(0.6, 0.0, over - d))
    sid = np.where(covered, gu['id'], g['id'])
    sv = np.where(covered, (gu['h'] + d) / gu['h'], d / g['h'])          # 0 top .. ~1 bottom of the slate
    # cleavage: a few flat steps per slate along slightly tilted lines across it (where layers
    # flaked off), instead of terraced noise, which read as contour lines
    su = np.where(covered, gu['u'], g['u'])
    clev = np.zeros(sv.shape, F32)
    cn = c.noise(5, 1.0) * 0.012
    for _ in range(4):
        pos = rng.uniform(0.12, 0.95, n).astype(F32)[sid]
        tl = rng.normal(0, 0.15, n).astype(F32)[sid]
        hk = (rng.uniform(0.03, 0.08, n) * np.where(rng.random(n) < 0.5, 1, -1) * (rng.random(n) < 0.8)).astype(F32)
        clev += sstep(-0.006, 0.006, sv - pos - tl * (su - 0.5) + cn) * hk[sid]
    H = np.where(covered, hU, hO) + clev + c.noise(3, 0.3, beta=1.2) * 0.03 + c.noise(0.6, 0.15) * 0.005
    ao = c.ao(H, (0.3, 1.0, 3.5), 1.0)
    cav = 1.0 - ao
    spal = palette(['#3a3d42', '#33363a', '#403b40', '#3b3f3c', '#45464a', '#2e3033', '#38393c'])
    pick = rng.integers(0, len(spal), n)
    val = rng.uniform(0.82, 1.15, n).astype(F32)
    alb = (spal[pick] * val[:, None])[sid]
    alb = shade(alb, 1.0 + 0.07 * c.noise(10, 1) + 0.03 * c.noise(1, 0.2) + 0.08 * (sv - 0.5))
    edge_band = np.where(covered, sstep(0.8, 0.0, over - d), 0.0)
    alb = mixc(alb, '#55575a', edge_band * 0.45)
    weather = sstep(0.4, 0.85, c.unoise(40, 3, beta=1.0))
    alb = mixc(alb, '#4e4f4c', weather * 0.3)
    alb = cavity_shade(alb, cav, 1.6)
    lpn = c.noise(1.0, 0.25)
    lichen = c.scatter(32, shp_pebble, layers=1, length=(0.4, 1.6), aspect=(0.7, 1.0),
                       density=0.12 * sstep(0.3, 0.7, c.unoise(80, 15)), fields={'pn': lpn},
                       extra=lambda r_, s_: {'hh': np.full(s_, 0.02), 'rough': np.ones(s_)})
    lich = lichen['mask'].astype(F32)
    lcol = ramp(hash01(lichen['id'].astype(F32)), [(0, '#55584e'), (0.6, '#5f6155'), (1, '#625d4b')])
    lich = lich * (0.35 + 0.4 * c.unoise(0.6, 0.15))
    alb = lerp(alb, lcol, (lich * 0.8)[..., None])
    moss = np.clip(sstep(0.15, 0.45, cav) * 0.9 + edge_band * 0.3, 0, 1)
    moss = moss * sstep(0.35, 0.7, c.unoise(100, 6, beta=1.0)) * sstep(0.2, 0.55, c.unoise(3, 0.4) + moss * 0.4)
    mcol = ramp(c.unoise(1.5, 0.3), [(0, '#333d22'), (0.5, '#3e4a28'), (1, '#4a562e')])
    alb = lerp(alb, mcol, (moss * 0.85)[..., None])
    H = H + moss * (0.2 + 0.1 * c.noise(0.6, 0.15)) + lich * 0.02
    rough = 0.62 + 0.06 * c.noise(8, 1) + 0.1 * weather + 0.3 * moss + 0.25 * lich
    return dict(height=H, albedo=alb, rough=np.clip(rough, 0, 0.98), metal=0.0, ao=ao, nstrength=0.58, nmacro=0.4)


def m_roof_thatch(c):
    rng = c.rng
    lay = Rows(c, row_cm=(18.0, 24.0), block_cm=(22.0, 36.0))
    lean = c.noise(80, 15) * F32(0.006)
    g = lay.eval(c.x + lean, c.y)
    gu = lay.eval(c.x + lean, lay.row_top(g['row']) - 1e-5)
    n = lay.nid
    flow = F32(math.pi / 2) + c.noise(60, 12, beta=1.8) * 0.12
    straw = c.scatter((128, 8), shp_blade, layers=9, length=(7.0, 12.0), aspect=(0.012, 0.02), angle=flow,
                      spread=0.06, zstep=0.12, z=(0.0, 0.1), vpad=0.05,
                      extra=lambda r, s_: {'bend': (r.random(s_) - 0.5) * 0.06, 'th': r.uniform(0.12, 0.2, s_),
                                           'lift': np.zeros(s_)})
    sm = straw['mask']
    si = straw['inst']
    # the course above ends in ragged straw butts: each visible straw hangs down by its own amount
    hang = np.where(sm, hash01(straw['id'].astype(F32), 3.1) * 3.5, 0.0)
    over = (2.0 + c.noise1d(12, 3)[None, :] * 0.8 + rng.normal(0, 0.5, n).astype(F32)[gu['id']] + hang)
    d = g['v'] * g['h']
    covered = d < over
    bul = rng.uniform(0.6, 1.4, n).astype(F32)
    s = 5.0
    hO = s * np.sqrt(np.clip(d / g['h'], 0, 1)) + bul[g['id']] * np.sin(np.pi * g['u']) ** 0.7
    ends = sstep(3.0, 0.0, over - d)                                   # 1 at the butt ends
    hU = s * 1.02 + bul[gu['id']] * np.sin(np.pi * gu['u']) ** 0.7 - 0.8 * ends
    sag = c.noise(90, 15, beta=1.6) * 1.2
    base = np.where(covered, hU, hO) + sag
    # keep 30 % of the 0.12 cm layer stacking in the relief (one-pixel cliffs otherwise)
    sh = straw['h'] - F32(0.12 * 0.7) * si['layer'][straw['id']]
    H = base + np.where(sm, sh, -0.2) + c.noise(2, 0.4, aniso=(1, 8)) * 0.05
    ao = c.ao(H, (0.3, 1.2, 4.0), 1.0)
    cav = 1.0 - ao
    t = (straw['u'] + 1.0) * 0.5
    # value lives in the courses and the weathering patches; single straws vary only a little
    scol = ramp(np.clip(0.4 + 0.2 * si['r0'], 0, 1),
                [(0, '#3a3229'), (0.3, '#4c4235'), (0.6, '#5f5342'), (0.85, '#6d604c'), (1, '#7b6b51')])
    scol = scol * (0.9 + 0.1 * si['layer'] / 8.0)[:, None]
    alb = scol[straw['id']] * (0.95 + 0.06 * np.sin(np.pi * np.clip(t, 0, 1)))[..., None]
    alb = shade(alb, 1.0 - 0.08 * (np.abs(straw['v']) / (si['asp'][straw['id']] + 1e-4)) ** 2)
    alb = np.where(sm[..., None], alb, hexrgb('#4a3f31'))
    course = np.where(covered, gu['id'], g['id'])                     # one bundle (22-36 cm) of a course
    alb = shade(alb, 1.0 + 0.13 * rng.uniform(-1, 1, n).astype(F32)[course])
    butt = np.where(covered, ends, 0.0)
    alb = shade(alb, 1.0 - 0.3 * butt)                                # weathered, greyer cut ends
    alb = saturate(alb, 1.0 - 0.3 * butt[..., None])
    fresh = sstep(0.75, 0.92, c.unoise(90, 20, beta=1.5, aniso=(1, 2.5)))   # lighter re-thatched patches
    alb = mixc(alb, '#7e6a48', fresh * 0.2)
    rot = sstep(0.5, 0.9, c.unoise(110, 20, beta=1.4, aniso=(1, 2.5)))
    alb = shade(alb, 1.0 - 0.12 * rot)
    alg = sstep(0.5, 0.85, c.unoise(60, 10, beta=1.3, aniso=(1, 2))) * (0.4 + 0.6 * butt)
    alb = mixc(alb, '#4a5034', alg * 0.35)
    alb = cavity_shade(alb, cav)
    rough = 0.88 + 0.06 * cav + 0.03 * alg
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.32, nblur=0.15, nmacro=0.55)


def m_plaster_daub(c):
    T, rng = c.T, c.rng
    H = (c.noise(140, 5, beta=1.9) * 0.55 + c.noise(25, 3, aniso=(2.5, 1)) * 0.14
         + c.noise(4, 0.4, beta=1.3) * 0.04 + c.noise(0.7, 0.15) * 0.006)
    # the plaster comes off in angular flakes, clustered where the wall is most weathered
    fw = c.noise(10, 3) * F32(0.004)
    flakes = c.voronoi(32, jitter=1.0, warp=(fw, c.noise(10, 3) * F32(0.004)), relax=1)
    # smaller, rarer clusters: big blotches read as a cow pattern on whole house walls
    region = c.unoise(70, 12, beta=1.6)
    prob = sstep(0.86, 0.99, c.sample(region, flakes['px'], flakes['py'])) * 0.35
    lost = (rng.random(flakes['n']) < prob)[flakes['id']]
    fe = flakes['edge'] * T + c.noise(2, 0.4) * 0.25
    hole = np.where(lost, sstep(0.0, 0.4, fe), 0.0)
    near = np.where(~lost, sstep(1.2, 0.0, fe), 0.0) * sstep(0.3, 0.6, c.blur(lost.astype(F32), 4.0))
    rim = near
    wx = c.noise(30, 8) * F32(0.005)
    wy = c.noise(30, 8) * F32(0.005)
    vo = c.voronoi(8, warp=(wx, wy), relax=1)
    cr = sstep(0.22, 0.03, vo['edge'] * T + c.noise(2, 0.4) * 0.06) * sstep(0.4, 0.6, c.unoise(40, 6))
    vo2 = c.voronoi(32, warp=(wx * 0.4, wy * 0.4), relax=1)
    cr2 = sstep(0.12, 0.02, vo2['edge'] * T) * sstep(0.55, 0.75, c.unoise(40, 6))
    crack = np.clip(cr + cr2 * 0.6 + rim * 0.6, 0, 1)
    Hp = H - crack * 0.3
    straw = c.scatter(64, shp_blade, layers=3, length=(0.6, 1.8), aspect=(0.03, 0.06), density=0.5,
                      extra=lambda r, s: {'bend': (r.random(s) - 0.5) * 0.3, 'th': np.full(s, 0.05),
                                          'lift': np.zeros(s)})
    Hd = -1.0 + c.noise(12, 0.6, beta=1.4) * 0.22 + c.noise(1.0, 0.2) * 0.02
    Hd = np.where(straw['mask'], np.maximum(Hd, Hd + straw['h']), Hd)
    H = lerp(Hp, Hd, hole)
    ao = c.ao(H, (0.3, 1.2, 4.0), 1.0)
    cav = 1.0 - ao
    alb = ramp(c.unoise(60, 4, beta=1.2), [(0, '#665f55'), (0.5, '#736b5f'), (1, '#80786b')])
    alb = shade(alb, 1.0 + 0.05 * c.noise(8, 0.8) + 0.03 * c.noise(1.0, 0.2))
    lime = sstep(0.55, 0.85, c.unoise(40, 3, beta=1.0))
    alb = mixc(alb, '#857e71', lime * 0.3)
    streak = c.unoise(40, 2.5, aniso=(1, 10))
    stain = sstep(0.55, 0.9, streak) * sstep(0.3, 0.8, c.unoise(120, 10, beta=1.2))
    alb = mixc(alb, '#5a5246', stain * 0.3)
    blot = sstep(0.5, 0.9, c.unoise(30, 2, beta=1.0))
    alb = mixc(alb, '#655d50', blot * 0.15)
    soot = sstep(0.55, 0.95, c.unoise(100, 8, beta=1.2))
    alb = mixc(alb, '#4a4642', soot * 0.18)
    alb = mixc(alb, '#655b4e', sstep(0.4, 0.9, region) * 0.2)           # damp, dirtier where it flakes
    daub = ramp(c.unoise(6, 0.6), [(0, '#5a4a38'), (1, '#6a5842')])
    sc = ramp(hash01(straw['id'].astype(F32)), [(0, '#5e4f37'), (1, '#6e5d40')])
    daub = np.where(straw['mask'][..., None], sc, daub)
    alb = lerp(alb, daub, hole[..., None])
    alb = shade(alb, 1.0 - 0.35 * np.clip(crack, 0, 1))
    alb = cavity_shade(alb, cav)
    rough = 0.88 + 0.06 * hole - 0.03 * lime + 0.04 * stain
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.8, nmacro=0.4)


def m_metal_darksteel(c):
    """Blackened steel as two layers: a dielectric black oxide (metallic 0, sRGB 45-60, roughness
    0.5-0.65) over bright steel (metallic 1, F0 about sRGB 165, roughness 0.25-0.35) that shows
    through where the oxide is rubbed off: the rims of the hammer dimples, scratches and broad worn
    patches. Metal pixels carry F0, never an albedo-dark grey."""
    T = c.T
    wx = c.noise(20, 5) * F32(0.004)
    wy = c.noise(20, 5) * F32(0.004)
    vo1 = c.voronoi(16, jitter=0.9, warp=(wx, wy), edge=False, relax=1)
    vo2 = c.voronoi(32, jitter=0.9, warp=(wx, wy), edge=False, relax=1)
    ham = 0.008 * (vo1['f1'] * T) ** 2 + 0.009 * (vo2['f1'] * T) ** 2
    ham = c.blur(ham, 0.15)
    H = ham + c.noise(80, 10, beta=2.0) * 0.06 + c.noise(4, 0.4, beta=1.5) * 0.0015
    dings = c.scatter(32, shp_pit, layers=1, length=(0.08, 0.3), aspect=(0.4, 1.0), density=0.12,
                      extra=lambda r, s: {'dep': r.uniform(0.01, 0.03, s)})
    dh = np.where(dings['mask'], dings['h'], 0.0)
    scr_extra = lambda r, s: {'wcm': r.uniform(0.005, 0.025, s), 'str': r.uniform(0.25, 1.0, s)}
    s1 = c.scatter(32, shp_line, layers=5, length=(0.4, 2.8), aspect=(0.01, 0.01), extra=scr_extra)
    s2 = c.scatter(32, shp_line, layers=3, length=(1.0, 3.0), aspect=(0.01, 0.01), angle=0.0, spread=0.1,
                   extra=scr_extra, density=0.6)
    s3 = c.scatter(16, shp_line, layers=1, length=(2.0, 6.0), aspect=(0.01, 0.01), density=0.3,
                   extra=lambda r, s: {'wcm': r.uniform(0.02, 0.05, s), 'str': np.ones(s)})
    scr = np.zeros_like(H)
    for sc in (s1, s2):
        scr = np.maximum(scr, np.where(sc['mask'], sc['h'], 0.0))
    deep = np.where(s3['mask'], s3['h'], 0.0)
    H = H - scr * 0.002 - deep * 0.012 + dh
    ao = c.ao(H, (0.1, 0.4, 1.5), 1.0)
    # where the oxide is rubbed through
    broad = np.clip(0.5 + 0.35 * c.noise(90, 6, beta=1.3), 0, 1)
    rub = sstep(0.86, 0.95, broad * 0.5 + c.unoise(6, 0.8, beta=1.0) * 0.55)
    zone = sstep(0.35, 0.75, c.unoise(25, 6, beta=1.4))                 # worn zones, 5-25 cm
    ridge = sstep(0.006, 0.022, ham - c.blur(ham, 0.8)) * (0.15 + 0.85 * zone) * (0.5 + 0.5 * broad)
    brush = sstep(0.7, 0.95, c.unoise(12, 0.4, beta=0.8, aniso=(10, 1))) * broad
    bare = np.maximum.reduce([rub, ridge, brush * 0.7, sstep(0.55, 1.0, scr) * zone, deep])
    metal = sstep(0.35, 0.65, bare)
    oxide = ramp(c.unoise(40, 2, beta=1.0), [(0, '#2d2e32'), (0.5, '#35363b'), (1, '#3d3e42')])
    tint = c.noise(60, 8, beta=1.4)
    oxide = mixc(oxide, '#2f3443', np.clip(tint, 0, 1) * 0.35)                  # blued
    oxide = mixc(oxide, '#3c352e', np.clip(-tint, 0, 1) * 0.3)                  # browned
    oxide = shade(oxide, 1.0 + 0.24 * (c.unoise(25, 5, beta=1.4) - 0.5))   # uneven blackening
    oxide = cavity_shade(oxide, 1.0 - ao, 2.0)
    steel = ramp(c.unoise(6, 0.5), [(0, '#a0a3a7'), (1, '#b2b5b9')])
    steel = shade(steel, 1.0 + 0.04 * c.noise(2, 0.2))
    alb = lerp(oxide, steel, metal[..., None])
    rough_ox = 0.57 + 0.05 * c.noise(20, 1.0) + 0.03 * c.noise(2, 0.3)
    rough_st = 0.3 + 0.05 * c.noise(4, 0.4) - 0.08 * np.maximum(scr, deep)
    rough = lerp(rough_ox, rough_st, metal)
    return dict(height=H, albedo=alb, rough=np.clip(rough, 0.15, 0.8), metal=metal, ao=ao, nstrength=1.0)


def m_metal_rustiron(c):
    T, rng = c.T, c.rng
    Hm = c.noise(60, 6, beta=2.0) * 0.06
    pits = c.scatter(64, shp_pit, layers=3, length=(0.06, 0.35), aspect=(0.6, 1.0),
                     density=0.25 + c.unoise(25, 3, beta=1.2) * 0.6,
                     extra=lambda r_, s: {'dep': r_.uniform(0.03, 0.1, s)})
    ph = np.where(pits['mask'], pits['h'], 0.0)
    # rust everywhere except worn bare patches; broad-band noise gives ragged corrosion fronts
    bare_n = 0.65 * c.unoise(30, 0.3, beta=0.8) + 0.35 * c.unoise(100, 15, beta=1.5)
    bare = sstep(0.68, 0.74, bare_n)
    rust = 1.0 - bare
    thickn = c.unoise(20, 0.8, beta=1.1)
    heavy = sstep(0.35, 0.75, thickn) * rust
    wx = c.noise(8, 2) * F32(0.004)
    wy = c.noise(8, 2) * F32(0.004)
    vo = c.voronoi(32, jitter=0.9, warp=(wx, wy), relax=1)
    fe = vo['edge'] * T
    nf = vo['n']
    missing = ((rng.random(nf) < 0.3)[vo['id']]) & (heavy > 0.4)
    flake_lift = sstep(0.5, 0.0, fe) * 0.06 * heavy
    blister = np.maximum(c.noise(1.2, 0.4, beta=1.2), 0.0) * 0.02
    crust = (c.noise(2.0, 0.12, beta=0.9) * 0.025 + c.noise(8, 1, beta=1.5) * 0.03 + blister) * rust
    thick = rust * 0.04 + heavy * 0.08
    thick = np.where(missing, thick * 0.35, thick + flake_lift)
    H = Hm + thick + crust + ph * (0.4 + 0.6 * rust)
    ao = c.ao(H, (0.06, 0.25, 1.0), 1.0)
    cav = 1.0 - ao
    grain = c.noise(0.8, 0.1, beta=0.8)
    tone = np.clip(c.unoise(12, 2.0, beta=1.3) * 0.4 + (1.0 - heavy) * 0.3 + 0.04 * grain
                   + 0.06 * hash01(vo['id'].astype(F32)) + 0.35 * (c.unoise(40, 8, beta=1.4) - 0.5) + 0.05, 0, 1)
    rc = ramp(tone, [(0, '#24160f'), (0.25, '#371f15'), (0.5, '#4b2a1a'), (0.75, '#5e341d'), (1, '#6e4023')])
    ochre = sstep(0.72, 0.95, c.unoise(15, 1.0, beta=1.0, aniso=(1, 3)))
    rc = mixc(rc, '#665032', ochre * 0.35)
    rc = cavity_shade(rc, np.clip(cav + (ph < -0.02) * 0.4, 0, 1))
    rc = shade(rc, 1.0 - 0.25 * missing)
    front = sstep(0.62, 0.68, bare_n) * rust
    metc = ramp(c.unoise(6, 0.6), [(0, '#8e8a85'), (0.5, '#99958f'), (1, '#a4a09a')])   # bare iron F0
    metc = shade(metc, 1.0 - 0.08 * np.clip(sstep(0.4, 0.8, c.unoise(3, 0.3)) + cav, 0, 1))
    alb = lerp(metc, rc, rust[..., None])
    alb = shade(alb, 1.0 - 0.2 * front)
    metal = np.clip(bare * 1.1 - 0.05, 0.0, 1.0)
    rough = lerp(0.4 + 0.08 * c.noise(4, 0.4), 0.86 + 0.06 * c.noise(2, 0.3) + 0.04 * grain, rust)
    return dict(height=H, albedo=alb, rough=rough, metal=metal, ao=ao, nstrength=0.8, nmacro=0.4)


def m_leather_worn(c):
    T = c.T
    wx = c.noise(3, 0.6) * F32(0.002)
    wy = c.noise(3, 0.6) * F32(0.002)
    vo = c.voronoi(256, jitter=1.0, warp=(wx, wy), relax=1)
    peb = sstep(0.0, 0.09, vo['edge'] * T)
    pebv = hash01(vo['id'].astype(F32))
    vo2 = c.voronoi(32, jitter=1.0, warp=(wx * 4, wy * 4), relax=1)
    wr = sstep(0.06, 0.0, vo2['edge'] * T + c.noise(1.0, 0.2) * 0.02) * sstep(0.45, 0.7, c.unoise(12, 2))
    flex = c.noise(60, 15, beta=2.0) * 0.6 + F32(c.rng.uniform(0, math.pi))
    cextra = lambda r, s: {'wcm': r.uniform(0.1, 0.25, s), 'str': r.uniform(0.4, 1.0, s)}
    zone = c.unoise(30, 8, beta=1.5)
    cr1 = c.scatter(16, shp_crease, layers=3, length=(1.2, 3.0), aspect=(0.02, 0.02), angle=flex, spread=0.3,
                    density=sstep(0.35, 0.75, zone) * 0.8, extra=cextra)
    cr2 = c.scatter(32, shp_crease, layers=2, length=(0.5, 1.4), aspect=(0.02, 0.02), angle=flex, spread=0.5,
                    density=0.25 + 0.4 * zone, extra=lambda r, s: {'wcm': r.uniform(0.05, 0.12, s),
                                                                  'str': r.uniform(0.3, 0.8, s)})
    crease = np.maximum(np.where(cr1['mask'], cr1['h'], 0.0), np.where(cr2['mask'], cr2['h'], 0.0) * 0.7)
    crease = c.warp(crease, c.noise(10, 3, beta=1.5) * F32(0.25 / T), c.noise(10, 3, beta=1.5) * F32(0.25 / T))
    crease = c.blur(crease, 0.04)
    cbl = c.blur(crease, 0.25)
    scuff = sstep(0.55, 0.85, c.unoise(25, 1.5, beta=1.0) * 0.8 + cbl * 0.3)
    grain_amp = 0.03 * (1.0 - 0.7 * scuff)
    H = (c.noise(40, 4, beta=1.8) * 0.12 + (peb * (0.8 + 0.4 * pebv)) * grain_amp - wr * 0.015
         - crease ** 1.5 * 0.09 + c.blur(crease, 0.6) * 0.03 + c.noise(0.5, 0.1) * 0.002)
    ao = c.ao(H, (0.05, 0.2, 0.8), 1.0)
    cav = 1.0 - ao
    alb = ramp(c.unoise(40, 4, beta=1.5), [(0, '#301f15'), (0.5, '#3a271a'), (1, '#442e20')])
    alb = shade(alb, 1.0 + 0.05 * c.noise(4, 0.4) + 0.06 * (peb - 0.6) + 0.04 * (pebv - 0.5))
    alb = mixc(alb, '#5f4330', scuff * 0.3 * (0.6 + 0.4 * c.unoise(1.0, 0.2)))
    alb = shade(alb, 1.0 - 0.3 * np.clip(crease, 0, 1))
    alb = cavity_shade(alb, cav)
    oil = sstep(0.55, 0.9, c.unoise(50, 6, beta=1.2))
    alb = shade(alb, 1.0 - 0.15 * oil)
    # burnish: raised, handled areas get lighter and smoother
    burn = sstep(0.0, 0.025, c.blur(H, 0.3) - c.blur(H, 3.0)) * sstep(0.35, 0.75, c.unoise(20, 4, beta=1.3))
    alb = mixc(alb, '#6e4c30', burn * 0.35)
    rough = 0.55 - 0.05 * peb + 0.2 * scuff + 0.06 * crease - 0.08 * oil + 0.04 * c.noise(5, 0.5) - 0.12 * burn
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.8, nmacro=0.4)


def _weave(c, pitch_cm, twill=0, tw=0.42, slub=0.1, wobble=0.15):
    """Plain (twill=0) or k/1 twill (twill=k) weave with threads pitch_cm apart in both directions.

    Returns h (relief in thread radii, about -0.6..1.5), on_warp (pixel shows a warp thread), tid
    (thread index) and vis (0..1, how well this --size resolves the threads: the weave fades out
    below about 2.5 pixels per thread instead of aliasing into moire)."""
    nth = max(8, int(round(c.T / pitch_cm)))
    vis = float(np.clip((c.N / nth - 2.4) / 1.6, 0.0, 1.0))
    X = c.x * nth + c.noise(40 * pitch_cm, 6 * pitch_cm) * F32(wobble)
    Y = c.y * nth + c.noise(40 * pitch_cm, 6 * pitch_cm) * F32(wobble)
    i = np.floor(X)
    a = X - i - 0.5
    j = np.floor(Y)
    b = Y - j - 0.5
    k = twill if twill else 1
    P = k + 1

    def over(ii, jj):                       # +1 where the warp crosses over the weft
        return np.where(np.mod(ii + jj, P) < k, 1.0, -1.0).astype(F32)

    fy = Y - j
    fx = X - i
    sm = lambda t: t * t * (3.0 - 2.0 * t)
    up_y = fy >= 0.5
    zw = np.where(up_y, lerp(over(i, j), over(i, j + 1), sm(fy - 0.5)), lerp(over(i, j - 1), over(i, j), sm(fy + 0.5)))
    up_x = fx >= 0.5
    zf = -np.where(up_x, lerp(over(i, j), over(i + 1, j), sm(fx - 0.5)), lerp(over(i - 1, j), over(i, j), sm(fx + 0.5)))
    nthr = nth
    rw = c.rng.random(nthr).astype(F32)
    rf = c.rng.random(nthr).astype(F32)
    ii = i.astype(np.int64) % nthr
    jj = j.astype(np.int64) % nthr
    sw = c.noise(30 * pitch_cm, 4 * pitch_cm, aniso=(1, 6))
    sf = c.noise(30 * pitch_cm, 4 * pitch_cm, aniso=(6, 1))
    tww = tw * (1.0 + slub * sw + 0.5 * slub * (rw[ii] - 0.5))
    twf = tw * (1.0 + slub * sf + 0.5 * slub * (rf[jj] - 0.5))
    qa = a / tww
    qb = b / twf
    secw = np.sqrt(np.maximum(1.0 - qa * qa, 0.0))
    secf = np.sqrt(np.maximum(1.0 - qb * qb, 0.0))
    Hw = np.where(np.abs(qa) < 1, zw * 0.45 + secw, -1.0)
    Hf = np.where(np.abs(qb) < 1, zf * 0.45 + secf, -1.0)
    on_w = Hw >= Hf
    h = np.maximum(np.maximum(Hw, Hf), -0.6).astype(F32)
    tid = np.where(on_w, ii, jj + 100000)
    return {'h': h, 'on_warp': on_w, 'tid': tid, 'vis': vis, 'slub': np.where(on_w, sw, sf)}


def _cloth(c, wv, radius_cm, base_hex, mottle=0.07, fuzz=0.0):
    """Shared finish of the woven sets: thread relief at radius_cm, value mostly from low-frequency
    mottling (5-25 cm) with only +-2 % per thread, a capped cavity between threads."""
    vis = wv['vis']
    h = wv['h']
    mott = c.unoise(25, 4, beta=1.3)
    big = c.unoise(60, 15, beta=1.6)
    H = (h * radius_cm * vis + c.noise(20, 3, beta=1.6) * 0.04 + (mott - 0.5) * 0.02)
    if fuzz:
        H = c.blur(H, fuzz)                                        # fulled / felted
    alb = np.broadcast_to(hexrgb(base_hex), H.shape + (3,)).astype(F32)
    alb = shade(alb, 1.0 + mottle * 2.0 * (mott - 0.5) + mottle * (big - 0.5))
    hue = c.noise(40, 8, beta=1.5)
    alb = mixc(alb, shade(alb, 1.0) * np.array([1.03, 1.0, 0.95], F32), np.clip(hue, 0, 1) * 0.6)
    alb = shade(alb, 1.0 + vis * (0.02 * (hash01(wv['tid'].astype(F32)) - 0.5) * 2.0
                                  + 0.03 * np.clip(h - 0.6, -1.0, 1.0) + 0.02 * wv['slub']))
    ao = c.ao(H, (radius_cm * 1.5, radius_cm * 5.0, 2.0), 1.0)
    alb = cavity_shade(alb, 1.0 - ao, 1.0, 0.1)
    return H, alb, ao


def m_cloth_wool(c):
    """Homespun plain-weave wool, 10 threads per cm (0.1 cm pitch), lightly fulled, a light warm
    neutral for tinting. The weave is a fine relief and a +-2 % value ripple; what reads at range is
    the mottling of the dyed and fulled cloth."""
    wv = _weave(c, 0.1, twill=0, tw=0.44, slub=0.12)
    H, alb, ao = _cloth(c, wv, 0.012, '#8e887d', mottle=0.07, fuzz=0.012)
    rough = 0.9 + 0.04 * (1.0 - ao) + 0.02 * c.noise(10, 2)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.0, nmax=40.0)


def m_cloth_linen(c):
    """Fine linen: plain weave, 20 threads per cm (0.05 cm pitch), with linen's irregular slubs
    (thick and thin threads), unbleached flax colour, low-frequency mottling."""
    wv = _weave(c, 0.05, twill=0, tw=0.4, slub=0.3, wobble=0.2)
    H, alb, ao = _cloth(c, wv, 0.006, '#b4a78f', mottle=0.05)
    streak = c.noise(6, 0.6, aniso=(1, 12)) * 0.5 + c.noise(6, 0.6, aniso=(12, 1)) * 0.5
    alb = shade(alb, 1.0 + 0.05 * streak)                              # thick and thin yarns
    rough = 0.86 + 0.05 * (1.0 - ao) + 0.02 * c.noise(8, 1)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.0, nmax=40.0)


def m_cloth_twill(c):
    """Canvas twill (drill): 2/1 twill, 14 threads per cm (0.07 cm pitch), the diagonal wale reads up
    close; greige for tinting (coats, trousers, bags, aprons)."""
    wv = _weave(c, 0.07, twill=2, tw=0.45, slub=0.08)
    H, alb, ao = _cloth(c, wv, 0.01, '#958e7e', mottle=0.06)
    rough = 0.88 + 0.04 * (1.0 - ao) + 0.02 * c.noise(10, 2)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.0, nmax=40.0)


def m_bone_aged(c):
    T = c.T
    H = c.noise(40, 3, beta=2.0) * 0.3 + c.noise(6, 0.5, beta=1.5) * 0.02 + c.noise(4, 0.3, aniso=(6, 1)) * 0.01
    pores = c.scatter(128, shp_pit, layers=2, length=(0.025, 0.08), aspect=(0.5, 1.0), density=0.35,
                      extra=lambda r, s: {'dep': r.uniform(0.015, 0.04, s)})
    foram = c.scatter(16, shp_pit, layers=1, length=(0.1, 0.3), aspect=(0.5, 0.9), density=0.25,
                      extra=lambda r, s: {'dep': r.uniform(0.06, 0.12, s)})
    ph = np.where(pores['mask'], pores['h'], 0.0) + np.where(foram['mask'], foram['h'], 0.0)
    wx = c.noise(20, 5) * F32(0.006)
    wy = c.noise(20, 5) * F32(0.006)
    vo = c.voronoi((4, 16), jitter=1.0, warp=(wx, wy), metric=(1.0, 0.25), relax=1)
    cr = sstep(0.045, 0.0, vo['edge'] * T + c.noise(1, 0.2) * 0.01) * sstep(0.45, 0.62, c.unoise(15, 3))
    vo2 = c.voronoi(8, jitter=1.0, warp=(wx, wy), relax=1)
    cr2 = sstep(0.03, 0.0, vo2['edge'] * T) * sstep(0.6, 0.75, c.unoise(15, 3))
    crack = np.clip(cr + cr2, 0, 1)
    H = H + ph - crack * 0.03 + c.noise(0.4, 0.08) * 0.0015
    ao = c.ao(H, (0.04, 0.15, 0.6), 1.0)
    cav = 1.0 - ao
    alb = ramp(c.unoise(30, 4, beta=1.5), [(0, '#766b56'), (0.4, '#827761'), (0.75, '#8d826b'), (1, '#958a72')])
    alb = shade(alb, 1.0 + 0.04 * c.noise(3, 0.3, aniso=(6, 1)) + 0.03 * c.noise(0.6, 0.12))
    brown = sstep(0.45, 0.95, c.unoise(25, 1.5, beta=1.0, aniso=(3, 1)))
    alb = mixc(alb, '#6b5c45', brown * 0.22)
    dirt = sstep(0.55, 0.95, c.unoise(8, 0.6, beta=1.0))
    alb = mixc(alb, '#5b4f3f', dirt * 0.18)
    alb = shade(alb, 1.0 - 0.3 * np.clip(crack + (ph < -0.01) * 0.5, 0, 1))
    alb = cavity_shade(alb, cav, 1.8)
    rough = 0.56 + 0.06 * c.noise(6, 0.6) + 0.12 * dirt + 0.1 * cav
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.0)


def m_fur_coarse(c):
    """Coarse fur in large locks (5-7 cm) that follow a flow field. The value comes from the locks
    and from grizzled patches; single strands vary only a little and their relief is softened
    before the normals, so the fur keeps its lock structure at range instead of reading as stucco."""
    flow = F32(math.pi / 2) + c.noise(30, 8, beta=2.0) * 0.5
    patch = c.unoise(30, 8, beta=1.4)
    nl = 10
    tufts = c.scatter(16, shp_tuft, layers=nl, length=(2.4, 3.6), aspect=(0.16, 0.26), angle=flow, spread=0.15,
                      zstep=0.08, z=(0.0, 0.08), vpad=0.05,
                      extra=lambda r, s: {'bend': (r.random(s) - 0.5) * 0.25, 'th': r.uniform(0.15, 0.25, s),
                                          'ns': r.uniform(9, 15, s)})
    m = tufts['mask']
    ti = tufts['inst']
    tid = tufts['id']
    th = tufts['h'] - F32(0.08 * 0.6) * ti['layer'][tid]
    H = np.where(m, th, -0.1) + c.noise(15, 3, beta=1.6) * 0.15
    t = np.clip((tufts['u'] + 1.0) * 0.5, 0, 1)
    k = np.floor((tufts['v'] / (ti['asp'][tid] + 1e-4) + 1.0) * 0.5 * ti['ns'][tid])
    sv = hash01(k, ti['r2'][tid])
    mtone = c.sample(patch, ti['X'], ti['Y'])[tid]
    grizzle = (sv > 0.8) & (mtone > 0.55)
    root = ramp(np.clip(ti['r0'][tid] * 0.3 + mtone * 0.7, 0, 1), [(0, '#2e231b'), (0.5, '#3a2c21'), (1, '#463627')])
    tipc = ramp(np.clip(ti['r1'][tid] * 0.3 + mtone * 0.7, 0, 1), [(0, '#4e3c2c'), (0.6, '#5e4934'), (1, '#6a543c')])
    alb = lerp(root, tipc, (t ** 1.2)[..., None])
    alb = shade(alb, 0.93 + 0.12 * sv)
    alb = np.where(grizzle[..., None], mixc(alb, '#8a8072', t * 0.6), alb)
    alb = shade(alb, 0.82 + 0.18 * ti['layer'][tid] / (nl - 1))
    alb = np.where(m[..., None], alb, hexrgb('#2a2018'))
    ao = c.ao(H, (0.1, 0.4, 1.5), 1.0)
    alb = cavity_shade(alb, 1.0 - ao)
    rough = np.where(m, 0.7 + 0.1 * t, 0.9)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.55, nblur=0.06, nmacro=1.0)


def m_foliage_autumn(c):
    pn = c.noise(3.0, 0.8)
    nl = 9
    leaves = c.scatter(32, shp_leaf, layers=nl, length=(3.2, 5.6), aspect=(0.4, 0.62), zstep=0.4, z=(0.0, 0.4),
                       fields={'pn': pn * 0.5}, extra=_leaf_extra)
    clump = c.noise(60, 12, beta=1.6) * 2.5
    m = leaves['mask']
    li = leaves['inst']
    lh = leaves['h'] - F32(0.4 * 0.6) * li['layer'][leaves['id']]
    H = np.where(m, lh, -1.0) + clump
    lc = _leaf_colours(c, leaves, ['#5e2a17', '#4e1c1a', '#70401d', '#53331f', '#6a4c25', '#5a1f1c', '#66391c'],
                       decay=0.45)
    depth = 0.62 + 0.38 * li['layer'][leaves['id']] / (nl - 1)
    lc = shade(saturate(lc, 0.8), depth)
    alb = np.where(m[..., None], lc, hexrgb('#3a1e14'))
    alb = shade(alb, 0.85 + 0.3 * sstep(-2.5, 2.5, clump))             # sunlit tops of the clumps
    ao = c.ao(H, (0.4, 1.5, 5.0), 1.0)
    alb = cavity_shade(alb, 1.0 - ao)
    rough = np.where(m, 0.6 + 0.08 * li['r2'][leaves['id']], 0.9)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.4, nblur=0.1, nmacro=0.6)


def m_foliage_dark(c):
    nl = 16
    flow = c.noise(80, 20, beta=2.0) * 2.0
    sprays = c.scatter(16, shp_spray, layers=nl, length=(5.0, 8.5), aspect=(0.3, 0.42), angle=flow, spread=0.7,
                       zstep=0.25, z=(0.0, 0.3),
                       extra=lambda r, s: {'slope': r.uniform(0.9, 1.6, s), 'nk': r.uniform(6, 8.5, s),
                                           'nw': r.uniform(0.028, 0.04, s), 'tw': r.uniform(0.02, 0.03, s),
                                           'th': r.uniform(0.15, 0.25, s)})
    clump = c.noise(50, 12, beta=1.6) * 2.0
    m = sprays['mask']
    si = sprays['inst']
    sh = sprays['h'] - F32(0.25 * 0.7) * si['layer'][sprays['id']]
    H = np.where(m, sh, -1.5) + clump
    col = ramp(si['r0'], [(0, '#18211a'), (0.35, '#1f2b1c'), (0.7, '#283521'), (1, '#213029')])
    col = col * (0.8 + 0.4 * si['r1'])[:, None]
    depth = 0.66 + 0.34 * si['layer'] / (nl - 1)
    alb = (col * depth[:, None])[sprays['id']]
    tip = np.clip(np.abs(sprays['v']) / (si['asp'][sprays['id']] + 1e-4), 0, 1)
    alb = lerp(alb, alb * 1.35 + hexrgb('#0b0e06'), (tip * 0.35)[..., None])
    alb = np.where(m[..., None], alb, hexrgb('#1e2a1c'))
    alb = shade(alb, 0.8 + 0.4 * sstep(-2.0, 2.0, clump))              # branch clumps: lit tops, shaded gaps
    alb = shade(alb, 0.92 + 0.16 * c.unoise(80, 10, beta=1.2))
    ao = c.ao(H, (0.3, 1.2, 4.0), 1.0)
    alb = cavity_shade(alb, 1.0 - ao)
    rough = np.where(m, 0.68, 0.9)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.21, nblur=0.12, nmacro=0.35)


def shp_print(u, v, I):
    """Hoof / boot print: an oval dent with a pushed-up rim (negative height inside)."""
    uu = u + 0.25 * (v / I['asp']) ** 2 * I['curve']          # slightly kidney / hoof shaped
    r2 = uu * uu + (v / I['asp']) ** 2
    cov = r2 < 2.0
    inner = -I['dep'] * sstep(1.0, 0.55, r2)
    rim = I['dep'] * 0.25 * np.exp(-((r2 - 1.15) / 0.35) ** 2)
    return inner + rim, cov


def shp_crease(u, v, I):
    """Soft tapered groove (crease / wrinkle); 'height' is groove intensity 0..1."""
    w = I['wcm'] * np.sqrt(np.maximum(1.0 - u * u, 0.0)) + 1e-4
    q = np.abs(v) * I['len'] / w
    cov = (np.abs(u) < 1.0) & (q < 1.0)
    return (1.0 - q * q) * I['str'], cov


# --------------------------------------------------------------------- Galeport and character sets

def m_limestone_ashlar(c):
    """Dressed pale limestone ashlar (Galeport walls and quays): 32-45 cm courses of 45-110 cm
    blocks, 0.6-0.9 cm flush lime joints, rounded and chipped arrises, claw-tool striations at a
    random angle per block inside a smooth drafted margin, shell pits, soft solution pitting and
    grey run-off streaks below the joints."""
    rng = c.rng
    wx = c.noise(150, 40) * F32(0.0015)
    wy = c.noise(150, 40) * F32(0.0015)
    lay = Rows(c, row_cm=(32.0, 45.0), block_cm=(45.0, 110.0), split=0.12)
    g = lay.eval(c.x + wx, c.y + wy)
    bid = g['id']
    n = lay.nid
    joint = 0.32 + 0.1 * c.unoise(30, 6)
    chips = sstep(0.88, 0.97, c.unoise(9, 2.5, beta=1.4)) * sstep(4.0, 1.0, g['ed']) * 1.6
    e = g['ed'] - joint + c.noise(10, 2.5, beta=1.6) * 0.12 - chips
    R = rng.uniform(1.5, 3.0, n).astype(F32)[bid]
    p = np.clip(e / R, 0, 1)
    prof = np.sqrt(np.maximum(1.0 - (1.0 - p) ** 2, 0.0))
    uu, vv = g['u'] * 2 - 1, g['v'] * 2 - 1
    bulge = (1.0 - uu ** 4) * (1.0 - vv ** 4) * rng.uniform(0.05, 0.3, n).astype(F32)[bid]
    tilt = ((g['u'] - 0.5) * g['w'] * rng.normal(0, 0.003, n).astype(F32)[bid]
            + (g['v'] - 0.5) * g['h'] * rng.normal(0, 0.004, n).astype(F32)[bid])
    # claw-tool striations, one direction per block, fading where the pixel cannot resolve them
    ang = np.radians(rng.uniform(45.0, 95.0, n)).astype(F32)[bid]
    pitch = rng.uniform(0.5, 0.8, n).astype(F32)[bid]
    lu = (g['u'] - 0.5) * g['w']
    lv = (g['v'] - 0.5) * g['h']
    s = lu * np.cos(ang) + lv * np.sin(ang) + c.noise(6, 1.5) * 0.08
    vis = float(np.clip((0.5 / c.px - 2.5) / 2.0, 0.0, 1.0))
    stri = (0.5 + 0.5 * np.cos(TAU * (s / pitch + rng.random(n).astype(F32)[bid]))) ** 3
    tool = stri * 0.03 * vis * sstep(2.0, 4.0, g['ed']) * (0.6 + 0.4 * c.unoise(20, 4))
    pn = c.noise(1.0, 0.25)
    shells = c.scatter(64, shp_pit, layers=1, length=(0.05, 0.2), aspect=(0.5, 1.0), density=0.1,
                       extra=lambda r_, s_: {'dep': r_.uniform(0.04, 0.12, s_)})
    ph = np.where(shells['mask'], shells['h'], 0.0)
    sol = c.warp2(c.unoise(20, 2.5, beta=1.3), 200, 15)
    pitting = sstep(0.62, 0.9, sol) * 0.12
    Hb = (1.2 * prof + (bulge + tilt + tool + c.noise(5, 0.6, beta=1.5) * 0.03 + pn * 0.004) * prof
          - pitting * prof - 1.2)
    Hm = -0.18 + c.noise(4, 0.5, beta=1.4) * 0.03
    is_b = Hb > Hm
    H = np.maximum(Hb, Hm) + ph
    ao = c.ao(H, (0.3, 1.2, 4.0), 1.0)
    cav = 1.0 - ao
    stone = ramp(c.unoise(90, 8, beta=1.4), [(0, '#b9ad95'), (0.5, '#c9bfa9'), (1, '#ddd5c3')])
    stone = shade(stone, 1.0 + 0.08 * rng.uniform(-1, 1, n).astype(F32)[bid] + 0.02 * c.noise(3, 0.4))
    ochre = (rng.random(n) < 0.03).astype(F32)[bid]
    band = 0.5 + 0.5 * np.sin(TAU * lv / rng.uniform(4, 9, n).astype(F32)[bid] + c.noise(20, 4) * 1.5)
    stone = mixc(stone, '#b39a6c', ochre * (0.25 + 0.3 * band))
    fleck = sstep(0.86, 0.94, c.unoise(0.6, 0.15))
    stone = shade(stone, 1.0 - 0.06 * fleck)
    edgew = sstep(0.0, 0.4, p) * sstep(1.0, 0.5, p)
    stone = shade(stone, 1.0 + 0.06 * edgew)
    stone = shade(stone, 1.0 - 0.05 * pitting / 0.12)
    mortar = ramp(c.unoise(10, 1), [(0, '#aea592'), (1, '#b8af9c')])
    alb = np.where(is_b[..., None], stone, mortar)
    alb = shade(alb, 1.0 - 0.1 * sstep(0.5, 0.0, p) * is_b)           # the rounded arris turns away
    # sooty run-off below the joints (straight down, fading over 25-40 cm)
    seed = (~is_b).astype(F32) * sstep(0.55, 0.8, c.unoise(18, 3, beta=1.3))
    streak = c.drip(seed, 30.0) * sstep(0.3, 0.7, c.unoise(60, 12))
    alb = mixc(alb, '#8e8b84', streak * 0.28)
    alb = cavity_shade(alb, cav)
    rough = np.where(is_b, 0.77 + 0.03 * c.noise(8, 1) - 0.12 * edgew, 0.86) + 0.03 * streak
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.75, nmacro=0.5)


def m_limestone_natural(c):
    """Natural pale limestone (Galeport cliffs, quays, outcrops): blocks bounded by a few bedding
    planes and sub-vertical joints, rounded by weathering, vertical solution runnels (karren),
    pitting, pale grey and rare orange lichen on the tops, grey and dark algae run-off below the
    bedding planes."""
    T, rng = c.T, c.rng
    wx = c.noise(300, 80, beta=2.0) * F32(0.02)
    vo = c.voronoi((8, 2), jitter=0.9, warp=(wx, wx * 0.3), metric=(1.0, 0.18), relax=1)
    jd = vo['edge'] * T + c.noise(20, 4, beta=1.5) * 1.5                     # cm to a vertical joint
    jmask = sstep(0.35, 0.6, c.unoise(150, 40, beta=1.6))                    # joints open only in places
    th = []
    while sum(th) < T:
        th.append(rng.uniform(40.0, 110.0))
    th = np.array(th) * (T / sum(th))
    edges = np.concatenate([[0.0], np.cumsum(th)])
    yw = (c.y * T + c.noise(400, 100, beta=2.0) * 12.0) % T
    bi = np.clip(np.searchsorted(edges, yw, side='right') - 1, 0, len(th) - 1)
    bd = np.minimum(yw - edges[bi], edges[bi + 1] - yw)                     # cm to a bedding plane
    joint = np.maximum(sstep(2.2, 0.3, jd) * jmask, sstep(1.8, 0.2, bd + c.noise(15, 3) * 0.6))
    rnd = np.sqrt(np.clip(np.minimum(jd / np.maximum(jmask, 0.05), bd) / 12.0, 0, 1))
    lift = (rng.normal(0, 2.0, vo['n']).astype(F32)[vo['id']] * jmask
            + rng.normal(0, 2.0, len(th)).astype(F32)[bi])
    kar = c.ridged(30, 5, beta=1.3, aniso=(1, 8)) * sstep(0.35, 0.65, c.unoise(150, 30))
    pits = c.scatter(64, shp_pit, layers=2, length=(0.3, 1.4), aspect=(0.5, 1.0), density=0.18,
                     extra=lambda r_, s_: {'dep': r_.uniform(0.1, 0.4, s_)})
    ph = np.where(pits['mask'], pits['h'], 0.0)
    H = (c.noise(380, 30, beta=2.0) * 4.0 + rnd * 4.0 + lift * rnd - joint * 2.5 - kar * 1.0
         + c.noise(15, 1.5, beta=1.5) * 0.3 + c.noise(1.5, 0.3) * 0.02 + ph)
    ao = c.ao(H, (0.6, 2.5, 8.0), 1.0)
    cav = 1.0 - ao
    top = sstep(-0.2, 1.2, H - c.blur(H, 10.0))
    alb = ramp(c.unoise(160, 12, beta=1.3), [(0, '#b0a692'), (0.5, '#c2b7a2'), (1, '#d0c6b2')])
    alb = mixc(alb, '#b39a6c', np.clip(c.noise1d(90, 12, beta=1.3)[:, None], 0, 1) * 0.22)
    alb = shade(alb, 1.0 + 0.04 * rng.uniform(-1, 1, len(th)).astype(F32)[bi])
    alb = shade(alb, 1.0 + 0.05 * c.noise(20, 2, beta=1.3) + 0.04 * top)
    lich = sstep(0.62, 0.72, c.unoise(3, 0.5, beta=1.0)) * sstep(0.5, 0.8, c.unoise(90, 15) * 0.7 + top * 0.4)
    alb = mixc(alb, '#d6d5cc', lich * 0.45)
    orange = sstep(0.9, 0.95, c.unoise(2.5, 0.5)) * sstep(0.6, 0.85, c.unoise(120, 30))
    alb = mixc(alb, '#c08a4a', orange * 0.5)
    seed = joint * sstep(0.5, 0.8, c.unoise(25, 4, beta=1.3))
    streak = c.drip(seed, 60.0)
    alb = mixc(alb, '#8a867e', streak * 0.25)
    algae = c.drip(seed * sstep(0.6, 0.8, c.unoise(80, 20)), 120.0)
    alb = mixc(alb, '#6e6b65', algae * 0.15)
    alb = shade(alb, 1.0 - 0.1 * joint)
    alb = cavity_shade(alb, cav, 1.5)
    rough = 0.82 + 0.04 * c.noise(6, 0.5) + 0.05 * lich - 0.05 * top + 0.04 * streak
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.45, nmacro=0.4)


def m_plaster_whitewash(c):
    """Lime whitewash over render (Galeport houses): a two-coat base with trowel undulation, brush
    strokes in each coat, fine craquelure in the top coat, and thin streaks where the ochre-grey
    under-layer shows. Flaking and rising damp belong to the material (world Z), not to the tile."""
    H = c.noise(140, 5, beta=1.9) * 0.25
    s1 = c.noise(40, 2, beta=1.3, aniso=(6, 1))
    s2 = c.warp(c.noise(30, 2, beta=1.3, aniso=(1, 5)), c.noise(60, 15) * F32(0.01), c.noise(60, 15) * F32(0.01))
    H = H + s1 * 0.02 + s2 * 0.015 + c.noise(0.8, 0.2) * 0.003
    wx = c.noise(20, 5) * F32(0.003)
    wy = c.noise(20, 5) * F32(0.003)
    vo = c.voronoi(64, warp=(wx, wy), relax=1)
    crack = sstep(0.09, 0.01, vo['edge'] * c.T + c.noise(1.5, 0.3) * 0.02) * sstep(0.6, 0.75, c.unoise(60, 10))
    H = H - crack * 0.03
    ao = c.ao(H, (0.2, 0.8, 3.0), 1.0)
    alb = ramp(c.unoise(60, 6, beta=1.3), [(0, '#d6d0c1'), (0.5, '#dcd6c8'), (1, '#e3ded2')])
    alb = shade(alb, 1.0 + 0.015 * s1 + 0.01 * c.noise(4, 0.5))
    thin = sstep(0.78, 0.9, c.unoise(35, 3, beta=1.3, aniso=(1, 4)) * 0.7 + c.unoise(8, 1) * 0.35)
    alb = mixc(alb, '#b7ab92', thin * 0.55)
    alb = shade(alb, 1.0 - 0.12 * crack)
    alb = cavity_shade(alb, 1.0 - ao, 1.0, 0.08)
    rough = 0.9 + 0.03 * c.noise(10, 1) + 0.02 * thin
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.8)


def m_copper_verdigris(c):
    """Standing-seam copper roofing (Galeport roofs and domes): 48-58 cm sheets along V between
    rounded standing seams (about 2 cm high), cross welts every 90-120 cm, faint hammer dents and
    oil-canning. Three layers: dark brown copper oxide (dielectric), a pale green verdigris crust
    (dielectric, rough) thickest beside the seams and in run-off streaks below the welts, and bare
    copper (metallic 1, F0 about #d89a72) only on the worn seam crests."""
    T = c.T
    lay = Rows(c, row_cm=(48.0, 58.0), block_cm=(90.0, 120.0))
    g = lay.eval(c.y, c.x)                 # rows along x: each "row" is one vertical sheet
    across = g['v'] * g['h']
    ds = np.minimum(across, g['h'] - across)        # cm to the nearest standing seam
    dw = np.minimum(g['u'] * g['w'], (1.0 - g['u']) * g['w'])   # cm to the nearest cross welt
    seam = 2.0 * np.sqrt(np.maximum(1.0 - (ds / 1.0) ** 2, 0.0))
    seam = np.maximum(seam, 0.6 * sstep(1.6, 1.0, ds))
    welt = 0.35 * sstep(1.2, 0.2, dw)
    vo = c.voronoi(32, jitter=1.0, relax=1, edge=False)
    dents = -((vo['f1'] * T) ** 2) * 0.004 * sstep(0.4, 0.8, c.unoise(60, 15))
    can = np.sin(np.pi * np.clip(across / g['h'], 0, 1)) * c.noise(80, 20, beta=1.8) * 0.25
    H = seam + welt + dents + can + c.noise(10, 1.0, beta=1.5) * 0.01
    ao = c.ao(H, (0.4, 1.5, 5.0), 1.0)
    crest = sstep(1.55, 1.95, seam) * sstep(0.3, 0.6, c.unoise(30, 4))
    seed = sstep(0.8, 0.0, dw) * sstep(0.45, 0.75, c.unoise(12, 2, beta=1.2))
    streak = c.drip(seed, 70.0)
    near = sstep(8.0, 1.0, ds)
    young = sstep(0.68, 0.85, c.unoise(70, 10, beta=1.4, aniso=(1, 4)))     # younger, still dark copper
    verd = np.clip(0.62 + 0.35 * (c.unoise(50, 5, beta=1.3) - 0.5) + 0.3 * streak + 0.25 * near
                   + 0.12 * (c.unoise(8, 1) - 0.5) - 0.6 * young - 0.8 * crest, 0, 1)
    vmask = sstep(0.38, 0.6, verd)
    oxide = ramp(c.unoise(30, 3, beta=1.2), [(0, '#5a4a36'), (0.5, '#66523a'), (1, '#735c40')])
    verdc = ramp(np.clip(verd + 0.15 * c.noise(4, 0.6), 0, 1), [(0, '#6e927c'), (0.5, '#80a48e'), (1, '#a2c0ac')])
    verdc = shade(verdc, 1.0 - 0.12 * streak)                            # wetter, darker run-off lines
    copper = ramp(c.unoise(6, 0.8), [(0, '#d29470'), (1, '#e0a882')])
    alb = lerp(oxide, verdc, vmask[..., None])
    alb = cavity_shade(alb, 1.0 - ao)
    alb = lerp(alb, copper, crest[..., None])
    H = H + vmask * 0.02
    metal = crest
    rough = lerp(lerp(0.6 + 0.04 * c.noise(6, 1), 0.82 + 0.04 * c.noise(4, 0.6), vmask), 0.35, crest)
    return dict(height=H, albedo=alb, rough=rough, metal=metal, ao=ao, nstrength=0.8, nmax=45.0)


def m_metal_brass(c):
    """Polished brass (fittings, rails, the armillary): F0 #cfae6a-#ecd49a at roughness about 0.2
    with polishing lines, fine scratches and a few shallow dents; tarnish in soft domain-warped
    patches and fingerprint smudges (F0 down to about #8f7442, roughness 0.45-0.55); verdigris
    (dielectric) only in the deepest dents."""
    H = c.noise(30, 4, beta=2.0) * 0.01
    dents = c.scatter(16, shp_pit, layers=1, length=(0.3, 1.2), aspect=(0.5, 1.0), density=0.12,
                      extra=lambda r_, s_: {'dep': r_.uniform(0.01, 0.03, s_)})
    H = H + np.where(dents['mask'], dents['h'], 0.0)
    pol = c.noise(6, 0.1, beta=0.8, aniso=(40, 1))
    scr_extra = lambda r, s: {'wcm': r.uniform(0.004, 0.015, s), 'str': r.uniform(0.25, 1.0, s)}
    s1 = c.scatter(32, shp_line, layers=3, length=(0.4, 2.0), aspect=(0.01, 0.01), extra=scr_extra)
    s2 = c.scatter(32, shp_line, layers=2, length=(1.0, 3.0), aspect=(0.01, 0.01), angle=0.0, spread=0.08,
                   extra=scr_extra, density=0.6)
    scr = np.maximum(np.where(s1['mask'], s1['h'], 0.0), np.where(s2['mask'], s2['h'], 0.0))
    H = H - scr * 0.0015 + pol * 0.0004
    ao = c.ao(H, (0.1, 0.4, 1.5), 1.0)
    tarnish = sstep(0.68, 0.92, c.warp2(c.unoise(8, 2, beta=1.4), 60, 4)) * 0.6
    smudge = sstep(0.62, 0.85, c.unoise(3, 0.8, beta=1.2)) * sstep(0.4, 0.7, c.unoise(20, 5))
    verd = sstep(0.3, 0.55, 1.0 - ao) * sstep(0.4, 0.7, c.unoise(10, 2))
    brass = ramp(c.unoise(15, 2, beta=1.3), [(0, '#cfae6a'), (0.5, '#dcc07e'), (1, '#ecd49a')])
    brass = shade(brass, 1.0 + 0.03 * scr)
    tarn = ramp(c.unoise(6, 1), [(0, '#8f7442'), (1, '#a3884f')])
    alb = lerp(brass, tarn, (tarnish * 0.8 + smudge * 0.25)[..., None])
    alb = lerp(alb, hexrgb('#4f7d64'), verd[..., None])
    metal = 1.0 - verd
    rough = 0.2 + 0.04 * pol + 0.28 * tarnish + 0.12 * smudge - 0.05 * scr
    rough = lerp(rough, 0.8, verd)
    return dict(height=H, albedo=alb, rough=np.clip(rough, 0.1, 0.9), metal=metal, ao=ao, nstrength=1.0)


def m_canvas_sailcloth(c):
    """Sail and awning canvas: heavy plain-weave duck whose weave is finer than a pixel at this tile
    (so it is only a faint tooth), panel seams every 45-60 cm with double stitch rows, a tabling,
    stitched reinforcement patches, long bias wrinkles, tide-mark stains and mildew specks."""
    T, rng = c.T, c.rng
    lay = Rows(c, row_cm=(45.0, 58.0), block_cm=(300.0, 400.0))
    g = lay.eval(c.y, c.x)                                   # vertical panels
    across = g['v'] * g['h']
    ds = np.minimum(across, g['h'] - across)                 # cm to the nearest seam
    Ycm = c.y * T
    seamband = sstep(2.7, 2.3, ds)
    dash = sstep(0.62, 0.55, np.mod(Ycm + 0.2 * (across > g['h'] * 0.5), 0.55) / 0.55)
    stitch = (sstep(0.1, 0.03, np.abs(ds - 0.6)) + sstep(0.1, 0.03, np.abs(ds - 1.9))) * dash
    # reinforcement patches: a few stitched rectangles
    patch = np.zeros(seamband.shape, F32)
    pst = np.zeros(seamband.shape, F32)
    for _ in range(3):
        cx, cy = rng.random(), rng.random()
        hw, hh = rng.uniform(10, 18) / T, rng.uniform(10, 18) / T
        dx = np.abs(c.torus(c.x - cx))
        dy = np.abs(c.torus(c.y - cy))
        inside = sstep(0.002, -0.002, np.maximum(dx - hw, dy - hh))
        patch = np.maximum(patch, inside)
        edge = np.minimum(hw - dx, hh - dy) * T
        pst = np.maximum(pst, inside * sstep(0.12, 0.04, np.abs(edge - 1.0)) * sstep(0.62, 0.55, np.mod(
            (c.x + c.y) * T, 0.55) / 0.55))
    wrinkle = c.ridged(30, 8, beta=1.5, aniso=(1, 5))
    wrinkle = c.warp(wrinkle, c.noise(80, 20) * F32(0.03), c.noise(80, 20) * F32(0.01))
    H = (c.noise(90, 20, beta=1.8) * 0.15 + wrinkle * 0.08 * sstep(0.3, 0.7, c.unoise(100, 25))
         + seamband * 0.06 + patch * 0.05 + (stitch + pst) * 0.02 + c.noise(0.4, 0.1) * 0.002)
    ao = c.ao(H, (0.2, 0.8, 3.0), 1.0)
    alb = ramp(c.unoise(25, 4, beta=1.3), [(0, '#c8bc9f'), (0.5, '#d0c4a8'), (1, '#d8cdb3')])
    alb = shade(alb, 1.0 + 0.03 * (c.unoise(80, 20, beta=1.5) - 0.5) * 2.0 + 0.01 * c.noise(1.0, 0.2))
    alb = shade(alb, 1.0 - 0.04 * seamband - 0.03 * patch)
    alb = mixc(alb, '#e4dccb', np.clip(stitch + pst, 0, 1) * 0.6)
    st = c.unoise(40, 6, beta=1.3)
    tide = sstep(0.66, 0.7, st) * sstep(0.74, 0.7, st)
    alb = shade(alb, 1.0 - 0.05 * sstep(0.7, 0.8, st) - 0.12 * tide)
    mil = c.scatter(64, shp_pebble, layers=1, length=(0.05, 0.2), aspect=(0.6, 1.0),
                    density=0.5 * sstep(0.72, 0.9, c.unoise(60, 10)),
                    extra=lambda r_, s_: {'hh': np.full(s_, 0.01), 'rough': np.ones(s_)})
    alb = mixc(alb, '#8a8a76', mil['mask'].astype(F32) * 0.5)
    alb = cavity_shade(alb, 1.0 - ao, 1.0, 0.08)
    rough = 0.86 + 0.03 * c.noise(10, 1) - 0.04 * seamband
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.0)


def m_wood_hullplanks(c):
    """Tarred carvel hull planking (airship hulls): 18-26 cm strakes of long planks with butt
    joints, caulked seams (raised, fibrous oakum), treenail pairs every 90 cm, a tar coat (sRGB
    30-50, roughness 0.35-0.55) with drip runs, worn to grey wood on the strake arrises."""
    T, rng = c.T, c.rng
    lay = Rows(c, row_cm=(18.0, 26.0), block_cm=(140.0, 300.0))
    g = lay.eval(c.x, c.y)
    bid = g['id']
    n = lay.nid
    ed = g['ed']
    seam = sstep(0.55, 0.2, ed)                               # the caulked seam
    oak = (c.noise(3, 0.3, aniso=(8, 1)) * 0.5 + 0.5) * seam
    p = np.clip((ed - 0.3) / 1.6, 0, 1)
    prof = np.sqrt(np.maximum(1.0 - (1.0 - p) ** 2, 0.0))
    cup = (2 * g['v'] - 1) ** 2 * rng.uniform(0.02, 0.12, n).astype(F32)[bid]
    grain = c.noise(40, 1.0, beta=1.3, aniso=(30, 1))
    Hp = prof * 0.5 - 0.5 + (cup + rng.normal(0, 0.06, n).astype(F32)[bid]) * prof + grain * 0.01
    H = np.maximum(Hp, -0.42 + oak * 0.12)
    nails = np.full(H.shape, 99.0, F32)
    for k in range(lay.K):
        y0, hh = lay.row_top(k), lay.hs[k]
        x0 = rng.random()
        for j in range(int(round(T / 90.0))):
            for vv in (0.3, 0.7):
                cx = x0 + j * 90.0 / T + rng.normal(0, 0.002)
                cy = y0 + hh * vv
                c.stamp(nails, cx, cy, 1.6, lambda dx, dy: np.sqrt(dx * dx + dy * dy), np.minimum)
    head = sstep(1.3, 1.1, nails)
    H = H + head * 0.03 - sstep(1.45, 1.25, nails) * (1 - head) * 0.03
    seed = sstep(0.4, 0.0, np.abs(ed - 0.4)) * (g['v'] > 0.5) * sstep(0.55, 0.85, c.unoise(15, 2, beta=1.2))
    drips = c.drip(seed.astype(F32), 22.0) * sstep(0.25, 0.6, c.unoise(50, 10))
    H = H + drips * 0.04
    ao = c.ao(H, (0.3, 1.2, 4.0), 1.0)
    wear = sstep(1.2, 0.4, ed) * (1 - seam) * sstep(0.62, 0.85, c.unoise(30, 3, beta=1.2))
    tar = ramp(c.unoise(40, 3, beta=1.3), [(0, '#1c1814'), (0.5, '#241e18'), (1, '#2c241c')])
    tar = shade(tar, 1.0 + 0.08 * rng.uniform(-1, 1, n).astype(F32)[bid] + 0.04 * grain)
    alb = lerp(tar, ramp(c.unoise(3, 0.5), [(0, '#5e5446'), (1, '#6e6253')]), wear[..., None])
    alb = lerp(alb, ramp(c.unoise(1.5, 0.3), [(0, '#33291e'), (1, '#3e3226')]), seam[..., None])
    alb = mixc(alb, '#3a332c', head * 0.6)
    alb = shade(alb, 1.0 - 0.1 * drips)
    alb = cavity_shade(alb, 1.0 - ao)
    rough = 0.45 + 0.06 * c.noise(20, 2) - 0.1 * drips + 0.3 * wear + 0.4 * seam
    return dict(height=H, albedo=alb, rough=np.clip(rough, 0.2, 0.95), metal=0.0, ao=ao, nstrength=0.7)


def m_rope_hemp(c):
    """Three-strand right-laid hemp rope. U wraps once around the rope (the tile is the
    circumference of a 3.2 cm rope, 10 cm) and V runs along it; each strand makes one turn per
    10 cm, the yarns inside a strand twist the other way, with loose fibres. On a tube, U must be
    normalised to the circumference so the three strands wrap exactly once."""
    ph = 3.0 * (c.x + c.y)
    s = ph - np.floor(ph) - 0.5
    sid = np.mod(np.floor(ph), 3).astype(np.int64)
    prof = np.sqrt(np.maximum(1.0 - (2.0 * s) ** 2 * 0.92, 0.0))
    yarn = np.cos(TAU * 24.0 * (c.x - c.y) + c.noise(3, 0.6) * 0.6)
    yarnh = (0.5 + 0.5 * yarn) ** 2
    fib = c.scatter(64, shp_line, layers=2, length=(0.15, 0.5), aspect=(0.01, 0.01), angle=-math.pi / 4,
                    spread=0.35, density=0.5,
                    extra=lambda r_, s_: {'wcm': r_.uniform(0.004, 0.01, s_), 'str': r_.uniform(0.3, 1.0, s_)})
    fz = np.where(fib['mask'], fib['h'], 0.0)
    H = prof * 0.75 + yarnh * 0.06 * prof + fz * 0.01 + c.noise(1.0, 0.2) * 0.005
    ao = c.ao(H, (0.1, 0.3, 0.8), 1.0)
    strand_tone = np.array([1.0, 0.95, 1.04], F32)[sid]
    alb = ramp(c.unoise(4, 0.6, beta=1.2), [(0, '#8d7650'), (0.5, '#98815a'), (1, '#a28b62')])
    alb = shade(alb, strand_tone * (1.0 + 0.05 * yarn * prof) * (1.0 + 0.06 * fz))
    dirt = sstep(0.55, 0.9, c.unoise(6, 1.0, beta=1.2))
    alb = mixc(alb, '#6a5a40', dirt * 0.3)
    alb = cavity_shade(alb, 1.0 - ao, 1.4, 0.2)
    rough = 0.9 + 0.04 * (1.0 - ao)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.55, nmax=55.0)


def m_envelope_fabric(c):
    """Doped gasbag skin (airship envelopes). Assumes U along the envelope and V around it: gore
    seams every 90-120 cm around the circumference (raised 4 cm tapes, stitched), circumferential
    tapes every 200 cm over the rigid ribs, a pillow bulge between the tapes that reads at a
    distance (the tapes sit in the valleys: the rib shadows), the dope's satin sheen (roughness
    about 0.5), stitched repair patches, streaks below the tapes and teal stains near two valves."""
    T, rng = c.T, c.rng
    lay = Rows(c, row_cm=(90.0, 120.0), block_cm=(900.0, 1000.0))
    g = lay.eval(c.x, c.y)
    across = g['v'] * g['h']
    dg = np.minimum(across, g['h'] - across)                  # cm to the nearest gore seam
    ribx = np.mod(c.x * T + c.noise(300, 80, beta=2.0) * 2.0, 200.0)
    dr = np.minimum(ribx, 200.0 - ribx)                       # cm to the nearest rib tape
    bulge = np.sin(np.pi * np.clip(across / g['h'], 0, 1)) * np.sin(np.pi * np.clip(ribx / 200.0, 0, 1))
    tape_g = sstep(2.2, 1.8, dg)
    tape_r = sstep(2.7, 2.3, dr)
    stitch = (sstep(0.08, 0.02, np.abs(dg - 1.5)) * sstep(0.6, 0.5, np.mod(c.x * T, 0.6) / 0.6)
              + sstep(0.08, 0.02, np.abs(dr - 2.0)) * sstep(0.6, 0.5, np.mod(c.y * T, 0.6) / 0.6))
    patch = np.zeros(dg.shape, F32)
    pedge = np.zeros(dg.shape, F32)
    for _ in range(3):
        cx, cy = rng.random(), rng.random()
        hw, hh = rng.uniform(15, 30) / T, rng.uniform(15, 30) / T
        dx = np.abs(c.torus(c.x - cx))
        dy = np.abs(c.torus(c.y - cy))
        inside = sstep(0.0008, -0.0008, np.maximum(dx - hw, dy - hh))
        patch = np.maximum(patch, inside)
        pedge = np.maximum(pedge, inside * sstep(0.25, 0.08, np.abs(np.minimum(hw - dx, hh - dy) * T - 1.0)))
    H = (bulge * 1.8 + (tape_g + tape_r) * 0.08 + patch * 0.04 + pedge * 0.02 + stitch * 0.01
         + c.noise(60, 10, beta=1.7) * 0.04 + c.noise(2, 0.3) * 0.002)
    ao = c.ao(H, (0.5, 3.0, 15.0), 1.0)
    alb = ramp(c.unoise(80, 10, beta=1.4), [(0, '#bfab82'), (0.5, '#c8b48a'), (1, '#d2c096')])
    alb = shade(alb, 1.0 + 0.03 * c.noise(15, 2, beta=1.3))
    alb = shade(alb, 1.0 - 0.08 * (1.0 - bulge))                       # rib and seam shadows
    alb = mixc(alb, '#a8946c', np.clip(tape_g + tape_r, 0, 1) * 0.6)
    alb = mixc(alb, '#d8c8a0', patch * 0.4)
    seed = np.maximum(tape_g, tape_r * 0.5) * sstep(0.5, 0.8, c.unoise(15, 3, beta=1.3))
    streak = c.drip(seed, 40.0) * (1 - tape_g)
    alb = mixc(alb, '#9c8a62', streak * 0.3)
    for _ in range(2):
        vx, vy = rng.random(), rng.random()
        r = np.sqrt((c.torus(c.x - vx) * T) ** 2 + (c.torus(c.y - vy) * T) ** 2)
        teal = np.exp(-(r / rng.uniform(15, 30)) ** 2) * (0.6 + 0.4 * c.unoise(10, 2))
        alb = mixc(alb, '#5a8f86', teal * 0.35)
    alb = cavity_shade(alb, 1.0 - ao, 1.0, 0.1)
    rough = 0.5 + 0.04 * c.noise(30, 3) + 0.15 * (tape_g + tape_r) + 0.1 * streak
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.0, nmacro=1.0)


def m_rock_strata(c):
    """Layered mountain rock for distant ranges and cliffs, world-Z aligned (V = up): beds 15-120 cm
    thick, each with its own hue, value and hardness; hard beds stand 2-8 cm proud and soft beds
    recess under talus; near-vertical joints in the hard beds, vertical erosion runnels, lighter
    ledge tops and grey run-off below them."""
    T, rng = c.T, c.rng
    th = []
    while sum(th) < T:
        th.append(rng.uniform(15.0, 120.0))
    th = np.array(th) * (T / sum(th))
    edges = np.concatenate([[0.0], np.cumsum(th)])
    nb = len(th)
    yw = (c.y * T + c.noise(600, 150, beta=2.0) * 10.0 + c.noise(120, 30, beta=1.8) * 1.5) % T
    yw = np.broadcast_to(yw, (c.N, c.N))
    b = np.clip(np.searchsorted(edges, yw, side='right') - 1, 0, nb - 1)
    t = (yw - edges[b]) / th[b]                                     # 0 at the top of the bed, 1 at its foot
    hard = rng.random(nb)
    hard = np.where(rng.random(nb) < 0.5, hard * 0.4, 0.5 + hard * 0.5)
    proud = (hard * rng.uniform(2.0, 8.0, nb)).astype(F32)[b]
    hb = hard.astype(F32)[b]
    # beds bulge out from their foot to their top edge, soft beds are undercut
    shape_ = np.sin(np.pi * np.clip(t, 0, 1)) ** 0.5 * proud - (1.0 - hb) * sstep(0.6, 1.0, t) * 2.0
    wx = c.noise(200, 40) * F32(0.01)
    vo = c.voronoi((16, 2), jitter=0.9, warp=(wx, wx * 0.2), metric=(1.0, 0.15), relax=1)
    joint = sstep(1.6, 0.2, vo['edge'] * T + c.noise(10, 2) * 0.5) * (0.3 + 0.7 * hb)
    jlift = rng.normal(0, 1.5, vo['n']).astype(F32)[vo['id']] * hb
    run = c.ridged(45, 6, beta=1.3, aniso=(1, 10)) * sstep(0.3, 0.7, c.unoise(200, 40))
    tal = (1.0 - hb) * sstep(0.55, 1.0, t)
    H = (c.noise(600, 60, beta=2.0) * 6.0 + shape_ + jlift - joint * 3.0 - run * 1.2
         + c.noise(30, 2, beta=1.5) * 0.5 + c.noise(2, 0.4) * 0.03
         + tal * (c.noise(4, 0.8, beta=1.2) * 0.6))
    ao = c.ao(H, (0.8, 3.0, 10.0), 1.0)
    pal = palette(['#8b8173', '#9a8f7e', '#a89c88', '#b8ad9a', '#a88a5e', '#8e8e8a'])
    pick = rng.integers(0, len(pal), nb)
    val = rng.uniform(0.9, 1.1, nb).astype(F32)
    alb = (pal[pick] * val[:, None])[b]
    alb = shade(alb, 1.0 + 0.06 * c.noise(40, 4, beta=1.4) + 0.03 * c.noise(3, 0.5))
    ledge = sstep(0.12, 0.0, t) * hb
    alb = shade(alb, 1.0 + 0.1 * ledge)
    lich = sstep(0.75, 0.85, c.unoise(3, 0.5)) * sstep(0.2, 0.6, ledge + 0.2 * c.unoise(80, 20))
    alb = mixc(alb, '#9a9a74', lich * 0.45)
    streak = c.drip(ledge * sstep(0.5, 0.8, c.unoise(25, 4)), 80.0) * (1.0 - ledge)
    alb = mixc(alb, '#6a6458', streak * 0.28)
    alb = shade(alb, 1.0 - 0.2 * joint)
    alb = mixc(alb, '#8a8072', tal * 0.3)
    alb = cavity_shade(alb, 1.0 - ao, 1.4)
    rough = 0.85 + 0.04 * c.noise(10, 1) - 0.05 * ledge + 0.04 * tal
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.55, nmacro=0.8)


def m_snow_drift(c):
    """Wind-packed snow: broad drifts, wind ripples (about 10 cm wavelength, a few mm high) in
    patches, sastrugi scallops, blue-grey hollows, and a crust whose glints are rare roughness dips
    (to 0.35 on 2 % of the pixels). For the terrain and for the weather layer."""
    H = c.noise(300, 20, beta=2.0) * 4.0 + c.noise(30, 8, beta=1.5) * 0.6
    rip = c.ridged(14, 7, beta=1.0, aniso=(6, 1))
    rip = c.warp(rip, c.noise(120, 30) * F32(0.02), c.noise(120, 30) * F32(0.005))
    H = H + rip * 0.15 * sstep(0.3, 0.7, c.unoise(150, 30)) + c.noise(2, 0.3) * 0.01
    ao = c.ao(H, (0.5, 2.0, 8.0), 1.0)
    hollow = sstep(0.0, 1.5, c.blur(H, 15.0) - H)
    alb = lerp(np.broadcast_to(hexrgb('#dde3ea'), H.shape + (3,)), np.broadcast_to(hexrgb('#c9d2dc'), H.shape + (3,)),
               (hollow * 0.7)[..., None])
    alb = shade(alb, 1.0 + 0.015 * c.noise(20, 3) + 0.01 * c.noise(1, 0.2))
    glint = sstep(0.985, 0.995, c.unoise(0.5, 0.15))
    rough = 0.66 + 0.04 * c.noise(20, 2) - 0.3 * glint
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.38, nmacro=0.35)


def m_metal_chainmail(c):
    """European 4-in-1 mail: rings of 1.0 cm outer diameter and 0.15 cm wire, 16 across the 10 cm tile
    and 32 rows, each row leaning the opposite way so every ring passes through four neighbours.
    Steel rings (metallic 1, F0 about sRGB 170, polished crests), dark oxide (dielectric) where
    they overlap, dark padded cloth in the gaps. At range the mips should turn it into a sheen."""
    T = c.T
    ncol, nrow = 16, 32
    dx, dy = T / ncol, T / nrow
    R, rw = 0.425, 0.075
    th = math.radians(45.0)
    ct, st = math.cos(th), math.sin(th)
    X = np.broadcast_to(c.x * T, (c.N, c.N))
    Y = np.broadcast_to(c.y * T, (c.N, c.N))
    best = np.full((c.N, c.N), -1.0, F32)
    ring = np.full((c.N, c.N), -1, np.int64)
    wpos = np.zeros((c.N, c.N), F32)
    r0 = np.floor(Y / dy).astype(np.int64)
    for drow in range(-2, 3):
        r = r0 + drow
        par = np.mod(r, 2)
        cy = (r + 0.5) * dy
        xoff = 0.5 * dx * par
        c0 = np.floor((X - xoff) / dx).astype(np.int64)
        sgn = np.where(par == 0, 1.0, -1.0).astype(F32)
        for dcol in (-1, 0, 1):
            cc = c0 + dcol
            cx = (cc + 0.5) * dx + xoff
            ddx = (X - cx + T / 2) % T - T / 2
            ddy = (Y - cy + T / 2) % T - T / 2
            px = ddx / ct
            d = np.sqrt(px * px + ddy * ddy)
            w = d - R
            on = np.abs(w) < rw
            z = np.sqrt(np.maximum(rw * rw - w * w, 0.0)) + sgn * st * px * 0.6
            upd = on & (z > best)
            best = np.where(upd, z, best)
            ring = np.where(upd, np.mod(r, nrow) * ncol + np.mod(cc, ncol), ring)
            wpos = np.where(upd, w / rw, wpos)
    on = ring >= 0
    H = np.where(on, best, -0.35).astype(F32) + c.noise(1.0, 0.2) * 0.003
    ao = c.ao(H, (0.03, 0.1, 0.3), 1.0)
    crest = on & (np.abs(wpos) < 0.45)
    oxide = on & (ao < 0.62)
    rid = hash01(np.maximum(ring, 0).astype(F32))
    steel = ramp(rid, [(0, '#a5a8ac'), (1, '#b6b9bd')])
    steel = shade(steel, 1.0 + 0.04 * crest)
    cloth = ramp(c.unoise(2, 0.3), [(0, '#3a342c'), (1, '#443d33')])
    ox = ramp(c.unoise(1, 0.2), [(0, '#46433f'), (1, '#524e48')])
    alb = np.where(on[..., None], np.where(oxide[..., None], ox, steel), cloth)
    metal = (on & ~oxide).astype(F32)
    rough = np.where(on, np.where(oxide, 0.62, np.where(crest, 0.28, 0.42)), 0.9)
    return dict(height=H, albedo=alb, rough=rough, metal=metal, ao=ao, nstrength=1.0, nmax=60.0)


def m_skin_stylised(c):
    """Stylised skin for a subsurface material: a light-medium tone with soft, low-contrast colour
    zones (warmer, redder patches; faint cooler ones), sparse faint freckles, and pores and fine
    creases only in the normal map. No baked shading or dark creases: the subsurface profile adds
    the redness in creases and shadows. A neutral base for per-race tints."""
    H = c.noise(10, 2, beta=1.8) * 0.004
    pores = c.scatter(128, shp_pit, layers=2, length=(0.015, 0.035), aspect=(0.6, 1.0), density=0.45,
                      extra=lambda r_, s_: {'dep': r_.uniform(0.002, 0.005, s_)})
    crease = c.ridged(1.5, 0.25, beta=1.2, aniso=(1, 4))
    H = H + np.where(pores['mask'], pores['h'], 0.0) - sstep(0.85, 1.0, crease) * 0.003
    ao = c.ao(H, (0.02, 0.08, 0.3), 0.6)
    alb = np.broadcast_to(hexrgb('#c4927a'), H.shape + (3,)).astype(F32)
    red = c.unoise(8, 2, beta=1.5)
    alb = mixc(alb, '#c47f6c', sstep(0.45, 0.85, red) * 0.4)
    cool = c.unoise(12, 3, beta=1.5)
    alb = mixc(alb, '#b8968e', sstep(0.55, 0.9, cool) * 0.25)
    alb = shade(alb, 1.0 + 0.02 * c.noise(2, 0.3))
    frk = c.scatter(64, shp_pebble, layers=1, length=(0.04, 0.12), aspect=(0.6, 1.0),
                    density=0.35 * sstep(0.5, 0.8, c.unoise(15, 4)),
                    extra=lambda r_, s_: {'hh': np.full(s_, 0.01), 'rough': np.ones(s_)})
    alb = mixc(alb, '#a8705a', frk['mask'].astype(F32) * 0.2)
    oily = sstep(0.55, 0.85, c.unoise(10, 2))
    rough = 0.55 - 0.1 * oily + 0.03 * c.noise(2, 0.4)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.0)


def m_hair_strands(c):
    """Hair for helmet-hair meshes and cards: strands run along V in gentle waves; clumps (0.3-1 cm),
    wisps and single strands give strand-direction normals (the relief varies across the strands and
    hardly along them), so an anisotropic or hair shader gets the right highlight. A medium brown for
    tinting: lighter clump crowns, darker gaps between clumps."""
    wav = c.noise(20, 4, beta=1.8, aniso=(1, 6)) * F32(0.4 / c.T)
    clump = c.warp(c.noise(1.0, 0.3, beta=1.3, aniso=(1, 25)), wav, 0.0)
    strand = c.warp(c.noise(0.15, 0.03, beta=1.0, aniso=(1, 40)), wav, 0.0)
    H = clump * 0.05 + strand * 0.008 + c.noise(8, 2, beta=1.6, aniso=(1, 4)) * 0.1
    ao = c.ao(H, (0.05, 0.2, 0.8), 1.0)
    alb = ramp(c.unoise(10, 2, beta=1.4), [(0, '#70523a'), (0.5, '#7a5a3e'), (1, '#856346')])
    alb = shade(alb, 1.0 + 0.12 * np.tanh(clump) + 0.04 * strand)
    light = sstep(1.2, 2.2, c.warp(c.noise(0.4, 0.05, aniso=(1, 50)), wav, 0.0))
    alb = mixc(alb, '#a07a52', light * 0.4)
    alb = cavity_shade(alb, 1.0 - ao)
    rough = 0.4 + 0.04 * c.noise(5, 1) - 0.04 * np.tanh(clump)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.7, nmax=45.0)


def m_cloth_velvet(c):
    """Velvet: a dense cut pile, so the normal is almost flat. What shows is the pile: crushed patches
    (5-15 cm) where it lies another way and catches the light differently (value and roughness here,
    fuzz in the cloth shading model), and faint pressure marks. A neutral mid value for tints."""
    crush = c.warp2(c.unoise(12, 3, beta=1.4), 120, 4)
    lie = sstep(0.35, 0.7, crush)
    marks = c.ridged(20, 4, beta=1.4, aniso=(3, 1)) * sstep(0.5, 0.8, c.unoise(40, 10))
    H = crush * 0.01 + marks * 0.004 + c.noise(0.3, 0.06) * 0.001
    ao = c.ao(H, (0.1, 0.5, 2.0), 0.6)
    alb = ramp(c.unoise(50, 10, beta=1.5), [(0, '#736e69'), (0.5, '#7a7570'), (1, '#827c76')])
    alb = shade(alb, 1.0 + 0.06 * (lie - 0.5) * 2.0 + 0.03 * marks + 0.01 * c.noise(0.5, 0.1))
    rough = 0.8 - 0.08 * lie + 0.02 * c.noise(5, 1)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.0)


def m_glass_leaded(c):
    """Leaded window glass: diamond quarries (10 x 15 cm) in 1.2 cm lead cames, hand-made crown glass
    with waviness, seeds (bubbles) and the odd bullseye pane (a radial ripple), grime along the
    cames. The glass is dark and glossy (roughness about 0.06): an opaque window reads by its
    reflection, and the window master adds the interior. Lead is a dull dielectric grey (its oxide)."""
    T = c.T
    a = c.x * 6.0 + c.y * 4.0
    b = c.x * 6.0 - c.y * 4.0
    ga = math.sqrt((6.0 / T) ** 2 + (4.0 / T) ** 2)            # |grad a| per cm (same for b)
    da = np.abs(a - np.round(a)) / ga
    db = np.abs(b - np.round(b)) / ga
    dcm = np.minimum(da, db)
    came = sstep(0.68, 0.52, dcm)
    pa = np.floor(a)
    pb = np.floor(b)
    cxp = ((pa + 0.5) + (pb + 0.5)) / 12.0                       # pane centre (tile units)
    cyp = ((pa + 0.5) - (pb + 0.5)) / 8.0
    pid = np.round(np.mod(cxp, 1.0) * 24.0) * 100.0 + np.round(np.mod(cyp, 1.0) * 16.0)   # periodic id
    r = hash01(pid.astype(F32))
    r2 = hash01(pid.astype(F32), 7.3)
    rx = c.torus(c.x - cxp) * T
    ry = c.torus(c.y - cyp) * T
    rr = np.sqrt(rx * rx + ry * ry)
    bull = (r2 < 0.12).astype(F32)
    ripple = bull * np.exp(-rr / 3.5) * np.cos(rr * TAU / 1.3) * 0.12
    tilt = (r - 0.5) * 0.01 * rx + (r2 - 0.5) * 0.01 * ry
    glassH = c.noise(8, 2, beta=1.5) * 0.02 + tilt + ripple
    cameH = 0.35 * np.sqrt(np.maximum(1.0 - (dcm / 0.62) ** 2, 0.0))
    H = np.where(came > 0.5, np.maximum(glassH, cameH), glassH)
    seeds = c.scatter(64, shp_pit, layers=1, length=(0.03, 0.1), aspect=(0.5, 1.0), density=0.2,
                      extra=lambda r_, s_: {'dep': r_.uniform(0.005, 0.015, s_)})
    H = H + np.where(seeds['mask'] & (came < 0.5), seeds['h'], 0.0)
    ao = c.ao(H, (0.2, 0.6, 2.0), 1.0)
    tint = np.where(r < 0.15, 1, np.where(r < 0.3, 2, 0))
    gpal = palette(['#3a4743', '#4a4436', '#33453c'])
    glass = gpal[tint]
    glass = shade(glass, 1.0 + 0.06 * (r2 - 0.5) + 0.03 * c.noise(8, 2))
    lead = ramp(c.unoise(2, 0.3), [(0, '#4a4a4c'), (1, '#555557')])
    alb = lerp(glass, lead, came[..., None])
    grime = sstep(1.8, 0.6, dcm) * (1.0 - came) * sstep(0.3, 0.7, c.unoise(15, 3))
    alb = mixc(alb, '#5a564a', grime * 0.45)
    alb = mixc(alb, '#6a6a62', (seeds['mask'] & (came < 0.5)).astype(F32) * 0.3)
    rough = lerp(0.05 + 0.02 * c.unoise(10, 2) + 0.5 * grime, 0.55, came)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.0)


# ---------------------------------------------------------------------------------------- catalog

# Material families. Luminance is the sRGB-weighted luma (0..255) of the base colour, measured
# over the dielectric pixels (metallic < 0.5); metal pixels hold F0 and are judged separately.
#   floor / ceil   the calibration maps the darkest / brightest dielectric pixels onto these
#   p5 / p95       QA: lowest allowed luma p5, highest allowed luma p95
#   black / white  QA: largest allowed share of pixels darker than sRGB 30 / brighter than sRGB 240
FAMILIES = {
    'standard': dict(floor=36.0, ceil=232.0, p5=50.0, p95=220.0, black=0.005, white=0.002),
    'dark': dict(floor=31.0, ceil=215.0, p5=30.0, p95=200.0, black=0.01, white=0.002),
    'bright': dict(floor=70.0, ceil=242.0, p5=60.0, p95=240.0, black=0.002, white=0.01),
}
BLACK_LUMA = 30.0
WHITE_LUMA = 240.0
F0_P5_MIN = 135.0          # metal pixels: F0 value p5 (tarnish included) never below this
HI_BAND_MAX = 0.60         # share of luminance energy at wavelengths below tile/32
MID_BAND_MIN_FINE = 0.20   # fine-detail sets: share between tile/4 and tile/32
SEAM_MAX = 1.05


class Spec:
    """One catalogue entry: scale, family, calibration targets and QA bands.

    lum    (p5, p50, p95) sRGB luma targets of the dielectric pixels; None for p5 / p95 keeps the
           set's own contrast (a pure exposure change), limited by the family
    band   allowed range of the measured luma p50 (default lum p50 +- 10)
    rough  allowed range of the roughness median
    slope  largest allowed normal slope p50 and p95 (degrees)
    f0     allowed range of the F0 value (max channel, sRGB) median over the metal pixels
    fine   fine-detail set (grass, thatch, fur, needles, cloth): also needs mid-band energy
    sat    saturation factor applied after calibration (linear, around the luminance)"""

    def __init__(self, name, tile, cat, fn, desc, family='standard', lum=(None, 100.0, None), band=None,
                 rough=(0.0, 1.0), slope=(30.0, 55.0), f0=None, f0_target=None, fine=False, sat=1.0,
                 hi_max=HI_BAND_MAX):
        self.name, self.tile, self.cat, self.fn, self.desc = name, tile, cat, fn, desc
        self.family = family
        self.lum = lum
        self.band = band or (lum[1] - 10.0, lum[1] + 10.0)
        self.rough = rough
        self.slope = slope
        self.f0 = f0
        self.f0_target = f0_target or (0.5 * (f0[0] + f0[1]) if f0 else None)
        self.fine = fine
        self.sat = sat
        self.hi_max = hi_max                # override of HI_BAND_MAX where the tile is the structure


CATALOG = [
    Spec('Ground_Mud', 300, 'ground', m_ground_mud,
         'Wet brown mud with cart ruts, trampled prints, half-buried stones and still puddles (glossy where wet).',
         lum=(52, 85, 132), band=(75, 95), rough=(0.5, 0.92), slope=(22, 50)),
    Spec('Ground_AutumnGrass', 400, 'ground', m_ground_autumngrass,
         'Rust, ochre, straw and olive flattened autumn grass in clumps and swathes over brown soil, with fallen '
         'leaves; the Vale signature ground.',
         lum=(55, 98, 150), band=(88, 110), rough=(0.7, 0.93), slope=(25, 45), fine=True, sat=0.9),
    Spec('Ground_Cobble', 240, 'ground', m_ground_cobble,
         'Worn irregular cobblestones with mud in the joints; village square and road.',
         lum=(55, 104, 155), band=(92, 115), rough=(0.65, 0.9), slope=(22, 50)),
    Spec('Ground_Scorched', 300, 'ground', m_ground_scorched,
         'Ash-grey and charcoal cracked scorched earth with soot, charcoal chunks and bone fragments (battlefield).',
         family='dark', lum=(36, 74, 135), band=(64, 85), rough=(0.8, 0.97), slope=(22, 50)),
    Spec('Ground_ForestFloor', 300, 'ground', m_ground_forestfloor,
         'Moss cushions, roots, needles, twigs and decaying leaf litter (Thornhollow).',
         family='dark', lum=(38, 76, 125), band=(68, 86), rough=(0.7, 0.96), slope=(25, 50)),
    Spec('Stone_Masonry', 300, 'stone', m_stone_masonry,
         'Vale fieldstone: irregular rough-cut coursed blocks, recessed mortar, worn arrises, grime and crevice moss.',
         lum=(68, 118, 162), band=(108, 130), rough=(0.72, 0.9), slope=(20, 50)),
    Spec('Stone_Rock', 400, 'stone', m_stone_rock,
         'Natural rough rock with fractures, lichen and crevice moss (boulders, outcrops, gravestones).',
         lum=(64, 112, 160), band=(102, 125), rough=(0.72, 0.92), slope=(22, 50)),
    Spec('Wood_Planks', 200, 'wood', m_wood_planks,
         'Weathered planks with grain, gaps, knots, checks and rusty nail heads over joists.',
         lum=(56, 104, 150), band=(95, 120), rough=(0.68, 0.88), slope=(16, 45)),
    Spec('Wood_Bark', 150, 'wood', m_wood_bark,
         'Gnarled, deeply furrowed bark plates with algae and lichen.',
         family='dark', lum=(36, 76, 128), band=(66, 88), rough=(0.8, 0.97), slope=(30, 50)),
    Spec('Roof_Slate', 200, 'roof', m_roof_slate,
         'Overlapping dark slate in staggered rows, stepped cleavage, chipped edges, moss and lichen.',
         family='dark', lum=(42, 82, 122), band=(74, 92), rough=(0.55, 0.8), slope=(15, 40), sat=0.75),
    Spec('Roof_Thatch', 200, 'roof', m_roof_thatch,
         'Old weathered thatch: straw courses with ragged cut ends, rot, algae and lighter repairs.',
         lum=(54, 100, 150), band=(90, 112), rough=(0.8, 0.96), slope=(22, 45), fine=True),
    Spec('Plaster_Daub', 250, 'wall', m_plaster_daub,
         'Weathered limewashed wattle-and-daub with hairline cracks, water stains and small patches of exposed '
         'straw-clay daub.',
         lum=(100, 158, 200), band=(145, 170), rough=(0.82, 0.96), slope=(12, 35)),
    Spec('Metal_DarkSteel', 100, 'metal', m_metal_darksteel,
         'Blackened steel: a dielectric black oxide (metallic 0) worn through to bright steel (metallic 1, F0 '
         '140-180) on ridges, scratches and rubbed patches.',
         family='dark', lum=(None, 54, None), band=(44, 64), rough=(0.3, 0.7), slope=(6, 20), f0=(140, 180),
         f0_target=165),
    Spec('Metal_RustIron', 100, 'metal', m_metal_rustiron,
         'Heavily rusted, pitted iron with rust flakes; bare iron (metallic 1) only where the rust is worn off.',
         lum=(50, 86, 125), band=(78, 98), rough=(0.7, 0.95), slope=(22, 50), f0=(140, 180), f0_target=152,
         sat=0.85),
    Spec('Leather_Worn', 80, 'fabric', m_leather_worn,
         'Brown worn leather with pebble grain, creases, wrinkles, scuffs and burnished high points.',
         family='dark', lum=(40, 76, 112), band=(68, 88), rough=(0.45, 0.72), slope=(10, 30)),
    Spec('Cloth_Rough', 50, 'fabric', m_cloth_wool,
         'Plain-weave wool (homespun, 10 threads/cm), lightly fulled, with low-frequency mottling; a light '
         'neutral for tinting (cloaks, robes, coats, banners). The name is kept because the game uses it.',
         lum=(None, 134, None), band=(122, 146), rough=(0.8, 0.96), slope=(10, 25), fine=True),
    Spec('Cloth_Linen', 25, 'fabric', m_cloth_linen,
         'Fine linen: plain weave, 20 threads/cm, irregular slubs, unbleached flax colour, low-frequency mottling '
         '(shirts, hoods, bandages, sacking at a distance).',
         lum=(None, 168, None), band=(156, 180), rough=(0.8, 0.95), slope=(10, 25), fine=True),
    Spec('Cloth_Twill', 40, 'fabric', m_cloth_twill,
         'Canvas twill (drill): 2/1 twill, 14 threads/cm, greige for tinting (coats, trousers, bags, aprons).',
         lum=(None, 140, None), band=(128, 152), rough=(0.8, 0.95), slope=(10, 25), fine=True),
    Spec('Bone_Aged', 60, 'organic', m_bone_aged,
         'Yellowed aged bone with pores, foramina, hairline cracks and grime (undead).',
         lum=(105, 160, 196), band=(150, 172), rough=(0.5, 0.75), slope=(10, 30)),
    Spec('Fur_Coarse', 60, 'organic', m_fur_coarse,
         'Coarse brown fur in large directional locks with grizzled tips (beast-men).',
         family='dark', lum=(36, 72, 120), band=(62, 84), rough=(0.6, 0.86), slope=(22, 45), fine=True),
    Spec('Foliage_Autumn', 200, 'foliage', m_foliage_autumn,
         'Dense clump of rust, crimson and dark-orange autumn leaves for solid canopy blobs (no alpha).',
         family='dark', lum=(38, 74, 125), band=(62, 88), rough=(0.55, 0.8), slope=(25, 45)),
    Spec('Foliage_Dark', 200, 'foliage', m_foliage_dark,
         'Dark green conifer needle sprays in branch clumps for pine-like canopies (no alpha).',
         family='dark', lum=(32, 60, 102), band=(52, 72), rough=(0.6, 0.82), slope=(25, 45), fine=True),
    # Galeport, airships, mountains, weather and characters
    Spec('Limestone_PaleAshlar', 300, 'stone', m_limestone_ashlar,
         'Dressed pale limestone ashlar (Galeport walls, quays): 32-45 cm courses, flush lime joints, rounded '
         'chipped arrises, claw-tool striations in a drafted margin, shell pits, solution pitting, grey run-off.',
         family='bright', lum=(150, 192, 222), band=(182, 205), rough=(0.7, 0.86), slope=(14, 35)),
    Spec('Limestone_PaleNatural', 400, 'stone', m_limestone_natural,
         'Natural pale limestone (Galeport cliffs, quays, outcrops): weathered joint blocks, faint bedding, '
         'karren runnels, pitting, pale lichen, grey and algae run-off below the joints.',
         family='bright', lum=(122, 178, 216), band=(166, 192), rough=(0.72, 0.9), slope=(20, 45)),
    Spec('Plaster_Whitewash', 250, 'wall', m_plaster_whitewash,
         'Lime whitewash over render (Galeport houses): trowelled two-coat base, brush strokes, fine '
         'craquelure, thin streaks showing the ochre-grey under-layer.',
         family='bright', lum=(None, 212, None), band=(202, 222), rough=(0.84, 0.97), slope=(10, 25)),
    Spec('Copper_Verdigris', 200, 'roof', m_copper_verdigris,
         'Standing-seam copper roofing: brown oxide and pale green verdigris (dielectric) with run-off streaks '
         'below the welts, bare copper (metallic, F0 ~#d89a72) on worn seam crests.',
         lum=(None, 140, None), band=(125, 158), rough=(0.55, 0.9), slope=(10, 32), f0=(195, 230), f0_target=212,
         sat=0.75),
    Spec('Metal_Brass', 50, 'metal', m_metal_brass,
         'Polished brass (F0 #cfae6a-#ecd49a, roughness ~0.2) with polishing lines, scratches, dents, '
         'domain-warped tarnish patches and smudges; verdigris only in the deepest dents.',
         lum=(None, 110, None), band=(60, 160), rough=(0.15, 0.4), slope=(5, 15), f0=(200, 230), f0_target=215),
    Spec('Canvas_Sailcloth', 100, 'fabric', m_canvas_sailcloth,
         'Sail and awning canvas: heavy duck with panel seams every 45-60 cm (double stitching), stitched '
         'reinforcement patches, bias wrinkles, tide-mark stains and mildew specks.',
         family='bright', lum=(None, 188, None), band=(176, 200), rough=(0.8, 0.95), slope=(8, 25)),
    Spec('Wood_HullPlanks', 300, 'wood', m_wood_hullplanks,
         'Tarred carvel hull planking (airships): 18-26 cm strakes, raised oakum seams, treenail pairs, '
         'glossy tar with drip runs, worn to grey wood on the strake arrises.',
         family='dark', lum=(32, 46, 100), band=(40, 56), rough=(0.35, 0.6), slope=(12, 35)),
    Spec('Rope_Hemp', 10, 'fabric', m_rope_hemp,
         'Three-strand right-laid hemp rope: U wraps once around a 3.2 cm rope (10 cm circumference), V runs '
         'along it, one strand turn per 10 cm; needs U normalised to the circumference on tubes.',
         lum=(None, 124, None), band=(112, 136), rough=(0.82, 0.97), slope=(32, 55)),
    Spec('Envelope_Fabric', 400, 'fabric', m_envelope_fabric,
         'Doped airship gasbag skin (U along the envelope): gore seam tapes every 90-120 cm, rib tapes every '
         '200 cm with pillow bulges between them, satin dope sheen, stitched repairs, streaks, valve stains.',
         family='bright', lum=(None, 175, None), band=(162, 188), rough=(0.42, 0.65), slope=(8, 25)),
    Spec('Rock_Strata', 600, 'stone', m_rock_strata,
         'Layered mountain rock for distant ranges and cliffs, world-Z aligned (V up): 15-120 cm beds of '
         'varied hue and hardness, proud hard beds, recessed soft ones, vertical joints and runnels.',
         lum=(88, 138, 185), band=(126, 150), rough=(0.75, 0.92), slope=(22, 50)),
    Spec('Snow_Drift', 400, 'ground', m_snow_drift,
         'Wind-packed snow with drifts, wind ripples, scallops, blue-grey hollows and rare crust glints; a '
         'terrain layer and the weather layer\'s snow.',
         family='bright', lum=(None, 222, None), band=(212, 230), rough=(0.55, 0.78), slope=(10, 30)),
    Spec('Metal_ChainMail', 10, 'metal', m_metal_chainmail,
         'European 4-in-1 mail: 1.0 cm rings of 0.15 cm wire, alternate rows leaning opposite ways; steel F0 '
         'rings, dark oxide in the overlaps, dark padded cloth in the gaps.',
         family='dark', lum=(None, 56, None), band=(44, 68), rough=(0.25, 0.65), slope=(48, 62),
         f0=(150, 185), f0_target=168, hi_max=1.0),   # 16 x 32 rings per 10 cm tile: the rings are the fine band
    Spec('Skin_Stylised', 30, 'organic', m_skin_stylised,
         'Stylised skin base for a subsurface material: light-medium tone, soft warm and cool zones, faint '
         'freckles, pores and creases in the normal only, no baked shading.',
         lum=(None, 150, None), band=(140, 162), rough=(0.42, 0.62), slope=(5, 15), sat=0.85),
    Spec('Hair_Strands', 20, 'organic', m_hair_strands,
         'Hair with strand-direction normals (strands along V): clumps, wisps and strands, lighter crowns, '
         'darker gaps; a medium brown for tinting.',
         lum=(None, 100, None), band=(90, 112), rough=(0.3, 0.55), slope=(15, 35)),
    Spec('Cloth_Velvet', 50, 'fabric', m_cloth_velvet,
         'Velvet: near-flat normal, crushed-pile patches and pressure marks carried by value and roughness; a '
         'neutral mid value for tints, meant for the cloth shading model\'s fuzz.',
         lum=(None, 100, None), band=(88, 112), rough=(0.7, 0.9), slope=(4, 12)),
    Spec('Glass_Leaded', 60, 'glass', m_glass_leaded,
         'Leaded window glass: 10 x 15 cm diamond quarries in 1.2 cm lead cames, wavy crown glass with seeds '
         'and bullseyes, grime at the cames; dark glossy glass for an opaque window master.',
         family='dark', lum=(None, 62, None), band=(52, 75), rough=(0.03, 0.35), slope=(8, 40)),
]
CAT = {s.name: s for s in CATALOG}
BUILTIN_SETS = len(CATALOG)


# ----------------------------------------------------------------------- per-continent set modules
# Extra sets live in textures/<module>.py next to this file, one module per continent (ashveil.py,
# thistlewind.py, tidemarch.py, sunwound.py), so a team adds sets without editing this file. A
# module imports what it needs from here (`from generate_textures import Spec, register_set, ...`)
# and calls register_set(Spec(...)) at import time. The modules load in file-name order after the
# built-in catalogue, so the built-in sets and their order never change; the extra sets follow in
# the manifest and the contact sheet, and --only and --qa take their names like any other set.
EXTENSION_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'textures')
SET_NAME = re.compile(r'^[A-Z][A-Za-z0-9]*_[A-Z][A-Za-z0-9]*$')
_SET_SOURCE = {}            # extra set name -> the module that registered it
_LOADING = []               # the textures/ module being imported, for error messages


def register_set(spec):
    """Add a set from a textures/ module to the catalogue and return it. Raises TypeError for
    anything but a Spec and ValueError for a malformed or already-taken name (built-in or another
    module's), an unknown family, a missing material function or a tile size that is not positive."""
    if not isinstance(spec, Spec):
        raise TypeError('register_set expects a Spec, got %r' % (spec,))
    where = _LOADING[-1] if _LOADING else 'register_set'
    if not SET_NAME.match(spec.name):
        raise ValueError('%s: texture set name %r must be Category_Variant (letters and digits)' % (where, spec.name))
    if spec.name in CAT:
        raise ValueError('%s: texture set %r is already defined in %s'
                         % (where, spec.name, _SET_SOURCE.get(spec.name, 'generate_textures.py')))
    if not callable(spec.fn):
        raise ValueError('%s: texture set %r has no material function' % (where, spec.name))
    if spec.family not in FAMILIES:
        raise ValueError('%s: texture set %r: unknown family %r (%s)' % (where, spec.name, spec.family, ', '.join(FAMILIES)))
    if not spec.tile > 0:
        raise ValueError('%s: texture set %r: tile must be a positive size in centimetres' % (where, spec.name))
    CATALOG.append(spec)
    CAT[spec.name] = spec
    _SET_SOURCE[spec.name] = where
    return spec


def load_extensions(folder=EXTENSION_DIR):
    """Import every <folder>/*.py once, in file-name order (names starting with '_' are skipped), and
    return their names. An error in a module stops the tool: its sets would otherwise drop out of
    the manifest without a word."""
    loaded = []
    if not os.path.isdir(folder):
        return loaded
    for fname in sorted(os.listdir(folder)):
        if not fname.endswith('.py') or fname.startswith('_'):
            continue
        stem = fname[:-3]
        modname = 'generate_textures_ext_%s_%08x' % (stem, zlib.crc32(os.path.abspath(folder).encode('utf-8')))
        if modname not in sys.modules:
            spec = importlib.util.spec_from_file_location(modname, os.path.join(folder, fname))
            module = importlib.util.module_from_spec(spec)
            sys.modules[modname] = module
            _LOADING.append(os.path.join(os.path.basename(folder), fname))
            try:
                spec.loader.exec_module(module)
            except BaseException:
                del sys.modules[modname]
                raise
            finally:
                _LOADING.pop()
        loaded.append(stem)
    return loaded


# ------------------------------------------------------------------------------- map finalisation

LUMA_W = np.array([0.2126, 0.7152, 0.0722], F32)


def height_to_normal(H, px_cm, strength=1.0, macro=0.0, macro_cm=None, max_deg=50.0, blur_px=0.75):
    """DirectX/Unreal tangent-space normal from height (cm): n = normalize(-dH/dc, -dH/dr, 1).

    The height is low-passed by blur_px pixels first, so detail under about two pixels stays in
    the base colour and roughness instead of becoming normal noise. `macro` adds the slope of the
    height low-passed at macro_cm (relief that survives the mips and reads at 5-20 m). The total
    slope is soft-clamped, g -> g / sqrt(1 + (g / tan(max_deg))^2), so it never exceeds max_deg."""
    Hf = ndimage.gaussian_filter(H, blur_px, mode='wrap', truncate=3.0).astype(F32) if blur_px > 0 else H
    k = F32(strength / (8.0 * px_cm))
    gx = ndimage.sobel(Hf, axis=1, mode='wrap') * k
    gy = ndimage.sobel(Hf, axis=0, mode='wrap') * k
    if macro > 0:
        s = max((macro_cm or 4.0 * px_cm) / px_cm, 1.0)
        Hm = ndimage.gaussian_filter(H, s, mode='wrap', truncate=3.0).astype(F32)
        km = F32(macro / (8.0 * px_cm))
        gx = gx + ndimage.sobel(Hm, axis=1, mode='wrap') * km
        gy = gy + ndimage.sobel(Hm, axis=0, mode='wrap') * km
    if max_deg:
        G2 = F32(math.tan(math.radians(max_deg)) ** 2)
        f = 1.0 / np.sqrt(1.0 + (gx * gx + gy * gy) / G2)
        gx = gx * f
        gy = gy * f
    nx = -gx
    ny = -gy
    inv = 1.0 / np.sqrt(nx * nx + ny * ny + 1.0)
    return np.stack([nx * inv, ny * inv, inv], axis=-1).astype(F32)


def encode_height(H):
    """16-bit 0..1 height over the set's own relief (0.2 / 99.8 percentiles); returns (uint16, span cm)."""
    lo, hi = np.percentile(H[::2, ::2], [0.2, 99.8])
    span = max(float(hi - lo), 1e-4)
    h = np.clip((H - lo) / span, 0.0, 1.0)
    return np.round(h * 65535.0).astype(np.uint16), span


def to_u8(a):
    return np.clip(np.round(np.asarray(a, np.float32) * 255.0), 0, 255).astype(np.uint8)


def encode_normal(n):
    return to_u8(n * 0.5 + 0.5)


def srgb_to_lin(x):
    x = np.asarray(x, F32)
    return np.where(x <= 0.04045, x / 12.92, ((np.maximum(x, 0.0) + 0.055) / 1.055) ** 2.4).astype(F32)


def lin_to_srgb(x):
    x = np.clip(x, 0.0, 1.0)
    return np.where(x <= 0.0031308, 12.92 * x, 1.055 * x ** (1 / 2.4) - 0.055).astype(F32)


def _luma255(srgb):
    return (np.asarray(srgb, F32) @ LUMA_W) * F32(255.0)


def _lin255(l):
    return srgb_to_lin(np.asarray(l, F32) / F32(255.0))


def _gamut(lin, cap):
    """Bring channels above `cap` (linear) down by desaturating toward the pixel's luminance."""
    m = lin.max(axis=-1)
    over = m > cap
    if not over.any():
        return lin
    Y = (lin @ LUMA_W)[..., None]
    t = np.where(over, (m - cap) / np.maximum(m - Y[..., 0], 1e-6), 0.0)[..., None]
    out = lin + (Y - lin) * np.clip(t, 0.0, 1.0)
    return np.minimum(out, cap).astype(F32)


def calibrate_albedo(alb, metal, spec):
    """Remap the dielectric base colour onto the set's luma targets, preserving chromaticity.

    A monotone (PCHIP) curve through (0 -> floor), (p5 -> t5), (p50 -> t50), (p95 -> t95) and
    (255 -> ceil) is applied to the sRGB luma; each pixel's linear RGB is scaled by the ratio of the
    new to the old linear luma, so hue and chroma ratios are kept and nothing is crushed to black or
    blown to white. A missing t5 / t95 keeps the set's own contrast (the p50 exposure gain applied
    to p5 / p95), held inside the family's p5 / p95 limits. Metal pixels are moved toward their F0
    target value instead (scale only), never below F0_P5_MIN."""
    fam = FAMILIES[spec.family]
    srgb = np.clip(np.asarray(alb, F32), 0.0, 1.0)
    lin = srgb_to_lin(srgb)
    metal = np.broadcast_to(np.asarray(metal, F32), srgb.shape[:2])
    diel = metal < 0.5
    floor, ceil = fam['floor'], fam['ceil']
    cap = float(_lin255(ceil))
    if diel.mean() > 0.01:
        L0 = _luma255(srgb)[diel][::3]
        p5, p50, p95 = (float(v) for v in np.percentile(L0, [5, 50, 95]))
        t5, t50, t95 = spec.lum
        g = float(_lin255(t50)) / max(float(_lin255(p50)), 1e-6)
        if t5 is None:
            t5 = float(_luma255(lin_to_srgb(np.full(3, float(_lin255(p5)) * g, F32))))
        if t95 is None:
            t95 = float(_luma255(lin_to_srgb(np.full(3, float(_lin255(p95)) * g, F32))))
        t5 = min(max(t5, fam['p5'] + 3.0, floor + 2.0), t50 - 4.0)
        t95 = max(min(t95, fam['p95'] - 3.0, ceil - 2.0), t50 + 4.0)
        dw = np.clip(1.0 - 2.0 * metal, 0.0, 1.0)[..., None]          # dielectric weight
        for _ in range(3):
            L = _luma255(lin_to_srgb(lin))
            q5, q50, q95 = (float(v) for v in np.percentile(L[diel][::3], [5, 50, 95]))
            xs = [0.0, q5, max(q50, q5 + 0.5), max(q95, q50 + 1.0), max(255.0, q95 + 2.0)]
            for i in range(1, len(xs)):
                xs[i] = max(xs[i], xs[i - 1] + 0.25)
            ys = [floor, t5, t50, t95, ceil]
            curve = PchipInterpolator(xs, ys, extrapolate=True)
            Ln = curve(L).astype(F32)
            k = _lin255(Ln) / np.maximum(_lin255(L), 1e-5)
            scaled = lin * k[..., None]
            dark = (L < 1.5)[..., None]                                  # pure black has no hue to keep
            scaled = np.where(dark, _lin255(Ln)[..., None], scaled)
            lin = _gamut(lin + (scaled - lin) * dw, cap)
        if spec.sat != 1.0:
            Y = (lin @ LUMA_W)[..., None]
            lin = lin + (Y + (lin - Y) * F32(spec.sat) - lin) * dw
            lin = _gamut(np.maximum(lin, 0.0), cap)
    met = metal >= 0.5
    if spec.f0_target and met.mean() > 0.002:
        V = lin_to_srgb(lin).max(axis=-1) * 255.0
        v50 = float(np.percentile(V[met][::3], 50))
        g = float(_lin255(spec.f0_target)) / max(float(_lin255(v50)), 1e-6)
        mw = np.clip(2.0 * metal - 1.0, 0.0, 1.0)[..., None]
        lin = lin + (lin * F32(g) - lin) * mw
        V = lin_to_srgb(lin).max(axis=-1) * 255.0
        low = met & (V < F0_P5_MIN + 4.0)                                # lift the darkest tarnish
        if low.any():
            lift = _lin255(F0_P5_MIN + 4.0) / np.maximum(_lin255(V), 1e-5)
            lin = np.where(low[..., None], lin * lift[..., None], lin)
        lin = _gamut(lin, float(_lin255(250.0)))
    out = lin_to_srgb(lin)
    # Final guard: no dielectric pixel darker than the family floor (scale up, keeping its hue).
    L = _luma255(out)
    low = diel & (L < floor)
    if low.any():
        r = _lin255(floor) / np.maximum(_lin255(L), 1e-5)
        out = np.where(low[..., None], lin_to_srgb(srgb_to_lin(out) * r[..., None]), out)
    return np.clip(out, 0.0, 1.0).astype(F32)


def seam_ratio(img):
    """Mean |difference| across the wrap seam divided by the largest such value between any two
    adjacent interior rows/columns: <= 1 means the seam is no more visible than any interior line."""
    a = img.astype(np.float32)
    a = a.reshape(a.shape[0], a.shape[1], -1)
    dc = np.abs(np.diff(a, axis=1)).mean(axis=(0, 2))
    dr = np.abs(np.diff(a, axis=0)).mean(axis=(1, 2))
    seam_c = np.abs(a[:, 0] - a[:, -1]).mean()
    seam_r = np.abs(a[0, :] - a[-1, :]).mean()
    return max(seam_c / max(dc.max(), 1e-6), seam_r / max(dr.max(), 1e-6))


# ------------------------------------------------------------------------------------------------ QA

ROUGH_BINS = [0.0, 0.2, 0.4, 0.6, 0.8, 1.0001]
SLOPE_BINS = [0.0, 5.0, 10.0, 20.0, 30.0, 45.0, 90.01]


def slope_deg(n8):
    n = n8.astype(F32) / F32(127.5) - 1.0
    norm = np.sqrt((n * n).sum(axis=-1)) + 1e-6
    return np.degrees(np.arccos(np.clip(n[..., 2] / norm, -1.0, 1.0))).astype(F32)


def band_energy(lum):
    """Share of the luminance variance per band of wavelength, in cycles per tile k:
    lo k <= 4 (wavelength > tile/4), mid 4 < k <= 32, hi k > 32 (< tile/32), and fine, the part of
    hi under 8 pixels (gone by the third mip)."""
    N = lum.shape[0]
    L = lum.astype(F32) - F32(lum.mean())
    P = np.abs(sfft.rfft2(L, workers=FFT_WORKERS)) ** 2
    w = np.full(P.shape[1], 2.0, np.float64)
    w[0] = 1.0
    if N % 2 == 0:
        w[-1] = 1.0
    ky = np.fft.fftfreq(N, 1.0 / N)[:, None]
    kx = np.fft.rfftfreq(N, 1.0 / N)[None, :]
    k = np.sqrt(kx * kx + ky * ky)
    P = P * w[None, :]
    tot = max(float(P.sum()) - float(P[0, 0]), 1e-12)
    return {'eLo': float(P[(k > 0) & (k <= 4)].sum() / tot), 'eMid': float(P[(k > 4) & (k <= 32)].sum() / tot),
            'eHi': float(P[k > 32].sum() / tot), 'eFine': float(P[k > N / 8.0].sum() / tot)}


def measure_maps(bc8, n8, orm8):
    """Every QA number for one set, from its 8-bit maps."""
    a = bc8.astype(F32)
    lum = a @ LUMA_W
    metal = orm8[..., 2].astype(F32) / 255.0
    diel = metal < 0.5
    st = {'size': int(bc8.shape[0]), 'dielFrac': float(diel.mean()), 'metalFrac': float((~diel).mean())}
    Ld = lum[diel] if diel.mean() > 0.01 else lum.ravel()
    p = np.percentile(Ld, [1, 5, 50, 95, 99])
    st.update(lumP1=float(p[0]), lumP5=float(p[1]), lumP50=float(p[2]), lumP95=float(p[3]), lumP99=float(p[4]))
    st['black'] = float((Ld < BLACK_LUMA).mean())
    st['white'] = float((lum > WHITE_LUMA).mean())
    mean = a.reshape(-1, 3).mean(axis=0)
    st['meanHex'] = '#%02x%02x%02x' % tuple(int(round(v)) for v in mean)
    mx = a.max(axis=-1)
    mn = a.min(axis=-1)
    st['sat'] = float(np.where(mx > 0, (mx - mn) / np.maximum(mx, 1), 0).mean())
    if st['metalFrac'] > 0.005:
        V = mx[~diel]
        st['f0P5'], st['f0P50'] = (float(v) for v in np.percentile(V, [5, 50]))
    r = orm8[..., 1].astype(F32) / 255.0
    st['roughP5'], st['roughP50'], st['roughP95'] = (float(v) for v in np.percentile(r, [5, 50, 95]))
    st['roughHist'] = [float(v) for v in np.histogram(r, ROUGH_BINS)[0] / r.size]
    st['aoMean'] = float(orm8[..., 0].mean() / 255.0)
    sl = slope_deg(n8)
    st['slopeP50'], st['slopeP95'] = (float(v) for v in np.percentile(sl, [50, 95]))
    st['slopeHist'] = [float(v) for v in np.histogram(sl, SLOPE_BINS)[0] / sl.size]
    st.update(band_energy(lum))
    st['seam'] = float(max(seam_ratio(bc8), seam_ratio(n8), seam_ratio(orm8)))
    return st


def check_set(st, spec):
    """List of the ways a measured set leaves its bands (empty = pass)."""
    fails = []
    fam = FAMILIES[spec.family] if spec else FAMILIES['standard']
    if st['dielFrac'] > 0.05:
        if spec and not spec.band[0] <= st['lumP50'] <= spec.band[1]:
            fails.append('luma p50 %.0f outside %.0f-%.0f' % (st['lumP50'], spec.band[0], spec.band[1]))
        if st['lumP5'] < fam['p5'] - 0.5:
            fails.append('luma p5 %.0f < %.0f' % (st['lumP5'], fam['p5']))
        if st['lumP95'] > fam['p95'] + 0.5:
            fails.append('luma p95 %.0f > %.0f' % (st['lumP95'], fam['p95']))
        if st['black'] > fam['black']:
            fails.append('%.1f %% darker than sRGB %d' % (100 * st['black'], BLACK_LUMA))
    if st['white'] > fam['white']:
        fails.append('%.1f %% brighter than sRGB %d' % (100 * st['white'], WHITE_LUMA))
    if spec and spec.f0:
        if 'f0P50' not in st:
            fails.append('no metal pixels')
        else:
            if not spec.f0[0] <= st['f0P50'] <= spec.f0[1]:
                fails.append('F0 p50 %.0f outside %.0f-%.0f' % (st['f0P50'], spec.f0[0], spec.f0[1]))
            if st['f0P5'] < F0_P5_MIN - 0.5:
                fails.append('F0 p5 %.0f < %.0f' % (st['f0P5'], F0_P5_MIN))
    elif 'f0P50' in st and st['metalFrac'] > 0.01 and st['f0P50'] < F0_P5_MIN:
        fails.append('metal F0 p50 %.0f < %.0f' % (st['f0P50'], F0_P5_MIN))
    if spec:
        if not spec.rough[0] - 0.005 <= st['roughP50'] <= spec.rough[1] + 0.005:
            fails.append('roughness p50 %.2f outside %.2f-%.2f' % (st['roughP50'], spec.rough[0], spec.rough[1]))
        if st['slopeP50'] > spec.slope[0] + 0.25:
            fails.append('slope p50 %.0f > %.0f deg' % (st['slopeP50'], spec.slope[0]))
        if st['slopeP95'] > spec.slope[1] + 0.25:
            fails.append('slope p95 %.0f > %.0f deg' % (st['slopeP95'], spec.slope[1]))
        if spec.fine and st['eMid'] < MID_BAND_MIN_FINE:
            fails.append('mid-band energy %.0f %% < %.0f %%' % (100 * st['eMid'], 100 * MID_BAND_MIN_FINE))
    hi_max = spec.hi_max if spec else HI_BAND_MAX
    if st['eHi'] > hi_max:
        fails.append('fine-band energy %.0f %% > %.0f %%' % (100 * st['eHi'], 100 * hi_max))
    if st['seam'] > SEAM_MAX:
        fails.append('seam %.2f' % st['seam'])
    return fails


def write_qa_report(results, out_dir, title):
    """qa_report.md (condensed table plus failures) and qa_report.json in out_dir."""
    os.makedirs(out_dir, exist_ok=True)
    order = [s.name for s in CATALOG if s.name in results] + sorted(n for n in results if n not in CAT)
    rows = []
    for n in order:
        st = results[n]
        spec = CAT.get(n)
        band = '%.0f-%.0f' % spec.band if spec else '-'
        f0 = '%.0f' % st['f0P50'] if 'f0P50' in st else '-'
        rows.append('| %s | %s | %.0f / %.0f / %.0f | %s | %.1f | %.1f | %s | %.2f / %.2f / %.2f | %s | %.0f / %.0f | '
                    '%.0f / %.0f / %.0f | %.2f | %s |' % (
                        n, spec.family if spec else '?', st['lumP5'], st['lumP50'], st['lumP95'], band,
                        100 * st['black'], 100 * st['white'], f0, st['roughP5'], st['roughP50'], st['roughP95'],
                        ' '.join('%.0f' % (100 * v) for v in st['roughHist']), st['slopeP50'], st['slopeP95'],
                        100 * st['eLo'], 100 * st['eMid'], 100 * st['eHi'], st['seam'],
                        'PASS' if not st['fails'] else 'FAIL'))
    nfail = sum(1 for n in order if results[n]['fails'])
    lines = ['# %s' % title, '',
             '%d set(s), %d outside their bands. Luma = sRGB-weighted luma (0-255) of the dielectric pixels; '
             'black / white = share of pixels darker than sRGB %d / brighter than %d; F0 = max-channel value p50 of '
             'the metal pixels; roughness histogram = %% of pixels per 0.2 bin; slope in degrees; energy = share of '
             'luminance variance at wavelengths > tile/4, tile/4-tile/32 and < tile/32.' % (
                 len(order), nfail, BLACK_LUMA, WHITE_LUMA), '',
             '| Set | Family | Luma p5 / p50 / p95 | p50 band | Black % | White % | F0 p50 | Rough p5 / p50 / p95 | '
             'Rough hist | Slope p50 / p95 | Energy lo / mid / hi % | Seam | QA |',
             '|---|---|---|---|---|---|---|---|---|---|---|---|---|'] + rows
    if nfail:
        lines += ['', '## Out of band', '']
        lines += ['- **%s**: %s' % (n, '; '.join(results[n]['fails'])) for n in order if results[n]['fails']]
    with open(os.path.join(out_dir, 'qa_report.md'), 'w', encoding='utf-8') as fh:
        fh.write('\n'.join(lines) + '\n')
    with open(os.path.join(out_dir, 'qa_report.json'), 'w', encoding='utf-8') as fh:
        json.dump({'title': title, 'generator': GENERATOR, 'sets': {n: results[n] for n in order}}, fh, indent=1)
        fh.write('\n')
    return nfail


# ------------------------------------------------------------------------------------------ preview

PANEL = 192           # preview panel size (px)
PAD = 4
HEAD = 20
LABEL = 13
VIEW_DIST_M = (1, 5, 20)
SUN_ELEV = math.radians(40.0)
SKY = 0.30            # sky irradiance relative to a sun at the zenith


def _aces(x):
    """Narkowicz's fit of the ACES filmic curve (what the engine's default tonemapper resembles)."""
    return np.clip((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0)


# Exposure that renders a flat 18 % grey card at sRGB 118 (linear 0.18) through _aces.
EXPOSURE = 0.1302 / (0.18 * (math.sin(SUN_ELEV) + SKY) + 0.04 * SKY)


def render_engine(base_lin, n, ao, rough, metal):
    """Lit render with the engine's value scale: a white sun 40 degrees high from the upper left,
    a sky ambient on AO (diffuse plus a reflection of the sky for metals), GGX specular, a fixed
    exposure that puts an 18 % grey card at sRGB 118, and an ACES-like tone curve. Unlike the old
    flattering preview it shows dark albedo as dark."""
    rough = np.clip(rough, 0.04, 1.0)
    L = np.array([-math.cos(SUN_ELEV) * 0.7071, -math.cos(SUN_ELEV) * 0.7071, math.sin(SUN_ELEV)], F32)
    V = np.array([0, 0, 1], F32)
    Hv = (L + V) / np.linalg.norm(L + V)
    NdL = np.clip(n @ L, 0, 1)
    NdV = np.clip(n[..., 2], 1e-3, 1)
    NdH = np.clip(n @ Hv, 0, 1)
    VdH = float(Hv @ V)
    a = np.maximum(rough * rough, 2e-3)
    a2 = a * a
    D = a2 / (math.pi * (NdH * NdH * (a2 - 1) + 1) ** 2)
    k = (rough + 1) ** 2 / 8
    G = NdL / (NdL * (1 - k) + k) * NdV / (NdV * (1 - k) + k)
    m = metal[..., None]
    F0 = 0.04 * (1 - m) + base_lin * m
    Fr = F0 + (1 - F0) * (1 - VdH) ** 5
    spec = (D * G)[..., None] * Fr / (4 * NdL * NdV + 1e-4)[..., None]
    diff = base_lin * (1 - m)
    col = (diff + math.pi * spec) * NdL[..., None] + SKY * ao[..., None] * (diff + F0)
    return to_u8(lin_to_srgb(_aces(col * EXPOSURE)))


def _resize_f(a, n, resample):
    """Resize a float (H, W, C) array to n x n with Pillow, channel by channel."""
    chans = [np.asarray(Image.fromarray(np.ascontiguousarray(a[..., i]), 'F').resize((n, n), resample))
             for i in range(a.shape[-1])]
    return np.stack(chans, axis=-1).astype(F32)


def _view(img, tile_cm, cm_per_px, out_px):
    """The periodic texture as seen at cm_per_px screen pixels: area-filtered when minified (what the
    mips do), bilinear when magnified; out_px x out_px."""
    N = img.shape[0]
    scale = (tile_cm / N) / cm_per_px                     # screen px per texel
    if scale < 1.0:
        m = max(1, int(round(N * scale)))
        small = _resize_f(img, m, Image.BOX)
        idx = np.arange(out_px) % m
        return small[idx][:, idx]
    ns = int(math.ceil(out_px / scale)) + 2
    idx = np.arange(ns) % N
    crop = img[idx][:, idx]
    big = _resize_f(crop, int(round(ns * scale)), Image.BILINEAR)
    return big[:out_px, :out_px]


def lit_views(bc8, n8, orm8, tile_cm, out_px=PANEL):
    """Engine-like lit renders of the set at 1 m, 5 m and 20 m (1280 px wide, 90 degree view)."""
    base = srgb_to_lin(bc8.astype(F32) / 255.0)
    nrm = n8.astype(F32) / 127.5 - 1.0
    orm = orm8.astype(F32) / 255.0
    stack = np.concatenate([base, nrm, orm], axis=-1)
    out = []
    for d in VIEW_DIST_M:
        v = _view(stack, tile_cm, d * 100.0 / 640.0, out_px)
        n = v[..., 3:6]
        n = n / (np.linalg.norm(n, axis=-1, keepdims=True) + 1e-6)
        out.append(render_engine(v[..., 0:3], n, v[..., 6], v[..., 7], v[..., 8]))
    return out


def _hist_panel(bc8, orm8, spec, size=PANEL):
    lum = bc8.astype(F32) @ LUMA_W
    diel = orm8[..., 2] < 128
    Ld = lum[diel] if diel.mean() > 0.01 else lum.ravel()
    h, _ = np.histogram(Ld, 64, (0, 256))
    h = h / max(h.max(), 1)
    im = Image.new('RGB', (size, size), (24, 24, 24))
    d = ImageDraw.Draw(im)
    top = 16
    base = size - 14
    sx = size / 256.0
    if spec:
        fam = FAMILIES[spec.family]
        d.rectangle([spec.band[0] * sx, top, spec.band[1] * sx, base], fill=(30, 60, 36))
        for v in (fam['p5'], fam['p95']):
            d.line([v * sx, top, v * sx, base], fill=(150, 60, 50))
    for i, v in enumerate(h):
        x0 = i * 4 * sx
        d.rectangle([x0, base - v * (base - top), x0 + 4 * sx - 1, base], fill=(200, 200, 200))
    for q in np.percentile(Ld, [5, 50, 95]):
        d.line([q * sx, base, q * sx, base + 6], fill=(255, 210, 80))
    p5, p50, p95 = np.percentile(Ld, [5, 50, 95])
    d.text((3, 2), 'luma %.0f / %.0f / %.0f' % (p5, p50, p95), fill=(220, 220, 220), font=ImageFont.load_default())
    return np.asarray(im)


def make_preview(name, tile_cm, bc8, n8, orm8, h16, spec, out_path):
    """Two rows: base colour (2x2), normal, ORM, height | lit at 1 m, 5 m, 20 m, luma histogram."""
    half = PANEL // 2
    bc2 = np.tile(np.asarray(Image.fromarray(bc8).resize((half, half), Image.BOX)), (2, 2, 1))
    thumbs = [bc2, np.asarray(Image.fromarray(n8).resize((PANEL, PANEL), Image.BOX)),
              np.asarray(Image.fromarray(orm8).resize((PANEL, PANEL), Image.BOX))]
    if h16 is not None:
        h8 = (h16.astype(np.float32) / 257.0).astype(np.uint8)
        thumbs.append(np.stack([np.asarray(Image.fromarray(h8).resize((PANEL, PANEL), Image.BOX))] * 3, axis=-1))
    else:
        thumbs.append(np.full((PANEL, PANEL, 3), 24, np.uint8))
    lit = lit_views(bc8, n8, orm8, tile_cm)
    row2 = lit + [_hist_panel(bc8, orm8, spec)]
    labels1 = ['base colour (2x2 tiles)', 'normal', 'AO / rough / metal', 'height']
    labels2 = ['lit, 1 m', 'lit, 5 m', 'lit, 20 m', 'luma histogram']
    W = 4 * PANEL + 5 * PAD
    Hh = HEAD + 2 * (LABEL + PANEL) + 3 * PAD
    canvas = Image.new('RGB', (W, Hh), (18, 18, 18))
    d = ImageDraw.Draw(canvas)
    font = ImageFont.load_default()
    d.text((6, 5), '%s   (%d cm tile)' % (name, tile_cm), fill=(230, 230, 230), font=font)
    for r, (imgs, labels) in enumerate(((thumbs, labels1), (row2, labels2))):
        y = HEAD + r * (LABEL + PANEL + PAD)
        for i, (im, lab) in enumerate(zip(imgs, labels)):
            x = PAD + i * (PANEL + PAD)
            d.text((x + 2, y), lab, fill=(170, 170, 170), font=font)
            canvas.paste(Image.fromarray(im), (x, y + LABEL))
    canvas.save(out_path, quality=90)


def make_contact_sheet(prev_dir, names, out_path, title):
    """Per set: base colour, then lit at 1 m, 5 m and 20 m; three sets per row."""
    cells = []
    for name in names:
        p = os.path.join(prev_dir, name + '.jpg')
        if os.path.exists(p):
            cells.append((name, Image.open(p).convert('RGB')))
    if not cells:
        return None
    t = 128
    cols = 3
    lab = 14
    pad = 8
    cw = 4 * t + 3 * 2
    rows = (len(cells) + cols - 1) // cols
    W = cols * (cw + pad) + pad
    Hh = 24 + rows * (t + lab + pad) + pad
    sheet = Image.new('RGB', (W, Hh), (18, 18, 18))
    d = ImageDraw.Draw(sheet)
    font = ImageFont.load_default()
    d.text((pad, 6), title + '   (per set: base colour tile | lit at 1 m | 5 m | 20 m)', fill=(235, 235, 235),
           font=font)
    y1 = HEAD + LABEL
    y2 = HEAD + LABEL + PANEL + PAD + LABEL
    for k, (name, im) in enumerate(cells):
        x = pad + (k % cols) * (cw + pad)
        y = 24 + pad + (k // cols) * (t + lab + pad)
        d.text((x + 2, y), name, fill=(220, 220, 220), font=font)
        crops = [im.crop((PAD, y1, PAD + PANEL // 2, y1 + PANEL // 2)).resize((t, t), Image.LANCZOS)]
        for i in range(3):
            x0 = PAD + i * (PANEL + PAD)
            crops.append(im.crop((x0, y2, x0 + PANEL, y2 + PANEL)).resize((t, t), Image.LANCZOS))
        for i, c in enumerate(crops):
            sheet.paste(c, (x + i * (t + 2), y + lab))
    sheet.save(out_path, quality=90)
    return out_path


# ------------------------------------------------------------------------------------------- driver

def build_material(name, size, seed, out_dir, previews):
    spec = CAT[name]
    t0 = time.time()
    c = Ctx(name, size, spec.tile, seed)
    res = spec.fn(c)
    H = res['height'].astype(F32)
    rough = np.clip(np.broadcast_to(np.asarray(res['rough'], F32), H.shape), 0.02, 1.0)
    metal = np.clip(np.broadcast_to(np.asarray(res.get('metal', 0.0), F32), H.shape), 0.0, 1.0)
    alb = calibrate_albedo(res['albedo'], metal, spec)
    ao = res.get('ao')
    if ao is None:
        ao = c.ao(H)
    Hn = c.blur(H, res['nblur']) if res.get('nblur') else H     # optional extra softening (cm)
    nrm = height_to_normal(Hn, c.px, res.get('nstrength', 1.0), macro=res.get('nmacro', 0.0),
                           macro_cm=res.get('nmacro_cm', c.T / 512.0), max_deg=res.get('nmax', 50.0))
    bc8 = to_u8(alb)
    n8 = encode_normal(nrm)
    orm8 = to_u8(np.stack([ao, rough, metal], axis=-1))
    h16, span = encode_height(H)
    for suffix, img in (('BC', bc8), ('N', n8), ('ORM', orm8)):
        Image.fromarray(img, 'RGB').save(os.path.join(out_dir, 'T_%s_%s.png' % (name, suffix)), compress_level=6)
    Image.fromarray(h16).save(os.path.join(out_dir, 'T_%s_H.png' % name), compress_level=6)
    if previews:
        make_preview(name, spec.tile, bc8, n8, orm8, h16, spec, os.path.join(out_dir, '_previews', name + '.jpg'))
    st = measure_maps(bc8, n8, orm8)
    st['heightSpanCm'] = round(span, 4)
    st['fails'] = check_set(st, spec)
    st['time'] = time.time() - t0
    return name, st


def _load_rgb(path):
    return np.asarray(Image.open(path).convert('RGB'))


def qa_one(name, folder, tile_cm, prev_dir):
    """Measure (and optionally preview) one set from its PNGs."""
    t0 = time.time()
    bc8 = _load_rgb(os.path.join(folder, 'T_%s_BC.png' % name))
    n8 = _load_rgb(os.path.join(folder, 'T_%s_N.png' % name))
    orm8 = _load_rgb(os.path.join(folder, 'T_%s_ORM.png' % name))
    hp = os.path.join(folder, 'T_%s_H.png' % name)
    h16 = None
    if os.path.exists(hp):
        h = np.asarray(Image.open(hp))
        h16 = (h.astype(np.uint16) * 257) if h.dtype == np.uint8 else h.astype(np.uint16)
        if h16.ndim == 3:
            h16 = h16[..., 0]
    spec = CAT.get(name)
    st = measure_maps(bc8, n8, orm8)
    st['fails'] = check_set(st, spec)
    if prev_dir:
        make_preview(name, tile_cm, bc8, n8, orm8, h16, spec, os.path.join(prev_dir, name + '.jpg'))
    st['time'] = time.time() - t0
    return name, st


def _run_pool(fn, jobs, arglist):
    out = {}
    if jobs > 1 and len(arglist) > 1:
        with ProcessPoolExecutor(max_workers=jobs) as ex:
            futs = [ex.submit(fn, *a) for a in arglist]
            for f in as_completed(futs):
                name, st = f.result()
                out[name] = st
                _report(name, st)
    else:
        for a in arglist:
            name, st = fn(*a)
            out[name] = st
            _report(name, st)
    return out


def run_qa(folder, report_dir, previews, jobs):
    """--qa: measure every set in an existing folder against the catalogue's bands."""
    names = sorted(f[2:-7] for f in os.listdir(folder) if f.startswith('T_') and f.endswith('_BC.png'))
    if not names:
        print('no T_*_BC.png in', folder)
        return 1
    tiles = {}
    mp = os.path.join(folder, 'manifest.json')
    if os.path.exists(mp):
        with open(mp, encoding='utf-8') as fh:
            tiles = {m['name']: m['tileCm'] for m in json.load(fh).get('materials', [])}
    report_dir = report_dir or os.path.join(folder, '_qa')
    prev_dir = os.path.join(report_dir, '_previews') if previews else None
    if prev_dir:
        os.makedirs(prev_dir, exist_ok=True)
    args = [(n, folder, tiles.get(n, CAT[n].tile if n in CAT else 250.0), prev_dir) for n in names]
    results = _run_pool(qa_one, jobs, args)
    nfail = write_qa_report(results, report_dir, 'Texture QA: %s' % folder)
    if prev_dir:
        order = [s.name for s in CATALOG if s.name in results] + sorted(n for n in results if n not in CAT)
        sheet = make_contact_sheet(prev_dir, order, os.path.join(prev_dir, 'contact_sheet.jpg'), folder)
        print('contact sheet:', sheet)
    print('QA report:', os.path.join(report_dir, 'qa_report.md'))
    print('QA: %d of %d set(s) outside their bands' % (nfail, len(results)))
    return 1 if nfail else 0


def selftest():
    """Synthetic checks: DirectX normal convention on a dome, wrap-around continuity, calibration
    targets and the 16-bit height round trip."""
    ok = True
    N = 64
    r = np.arange(N, dtype=F32)[:, None] - 31.5
    cc = np.arange(N, dtype=F32)[None, :] - 31.5
    H = np.sqrt(np.maximum(20.0 ** 2 - r * r - cc * cc, 0.0)).astype(F32)   # dome, apex at the centre
    n8 = encode_normal(height_to_normal(H, 1.0))
    below, above = n8[31 + 12, 32, 1], n8[31 - 12, 32, 1]
    right, left = n8[32, 31 + 12, 0], n8[32, 31 - 12, 0]
    flat = n8[2, 2]
    print('dome: G below apex=%d, G above=%d, R right=%d, R left=%d, flat=%s'
          % (below, above, right, left, tuple(flat)))
    if not (below > 160 and above < 96 and right > 160 and left < 96 and tuple(flat) == (128, 128, 255)):
        print('FAIL: normal convention')
        ok = False
    c = Ctx('selftest', 256, 100, 1)
    fields = {'noise': c.noise(40, 2), 'aniso': c.noise(30, 2, aniso=(6, 1)),
              'voronoi_edge': c.voronoi(8, warp=(c.noise(20, 5) * 0.01, c.noise(20, 5) * 0.01))['edge'],
              'blur': c.blur(c.noise(10, 1), 5.0), 'warp2': c.warp2(c.noise(20, 2), 40, 8),
              'drip': c.drip(sstep(0.9, 0.97, c.unoise(10, 2)), 20.0)}
    sc = c.scatter(16, shp_blade, layers=2, length=(2, 4), aspect=(0.1, 0.2),
                   extra=lambda r_, s: {'bend': np.zeros(s), 'th': np.ones(s), 'lift': np.zeros(s)})
    fields['scatter'] = np.where(sc['mask'], sc['h'], 0.0)
    lay = Rows(c, (10, 20), (20, 40))
    fields['rows'] = lay.eval(c.x, c.y)['ed']
    for k, f in fields.items():
        rr = seam_ratio(f[..., None])
        print('seam ratio %-13s %.2f' % (k, rr))
        if rr > 1.0:
            print('FAIL: seam in', k)
            ok = False
    # calibration: a dark, contrasty synthetic albedo must land on its targets
    spec = Spec('selftest', 100, 'test', None, '', lum=(55, 98, 150))
    t = c.unoise(30, 1)
    alb = ramp(t, [(0, '#0c0a08'), (0.5, '#3a2a1c'), (1, '#6a5038')])
    cal = calibrate_albedo(alb, np.zeros(t.shape, F32), spec)
    p5, p50, p95 = np.percentile(_luma255(cal), [5, 50, 95])
    mono = np.corrcoef(_luma255(alb).ravel(), _luma255(cal).ravel())[0, 1]
    print('calibration: p5/p50/p95 %.1f / %.1f / %.1f (targets 55 / 98 / 150), correlation %.4f' % (p5, p50, p95, mono))
    if abs(p50 - 98) > 2.0 or abs(p5 - 55) > 4.0 or abs(p95 - 150) > 4.0 or mono < 0.98:
        print('FAIL: calibration')
        ok = False
    h16, span = encode_height(c.noise(40, 2) * 3.0)
    tmp = os.path.join(os.path.dirname(os.path.abspath(__file__)), '_selftest_h.png')
    try:
        Image.fromarray(h16).save(tmp)
        back = np.asarray(Image.open(tmp))
    finally:
        if os.path.exists(tmp):
            os.remove(tmp)
    print('height: 16-bit round trip %s, span %.2f cm' % ('exact' if np.array_equal(back, h16) else 'BROKEN', span))
    if not np.array_equal(back.astype(np.uint16), h16):
        print('FAIL: 16-bit height')
        ok = False
    ok &= _selftest_extensions()
    print('SELFTEST', 'PASS' if ok else 'FAIL')
    return ok


def _selftest_extensions():
    """The per-continent modules: built-in sets first and unchanged in order, every extra name
    unique, a taken name refused, and a module in a scratch folder registers a set that builds."""
    ok = True
    extra = [s.name for s in CATALOG[BUILTIN_SETS:]]
    print('set modules: %s; %d built-in set(s), %d extra' % (', '.join(EXTENSIONS) or 'none', BUILTIN_SETS, len(extra)))
    if len(CAT) != len(CATALOG) or any(CAT[s.name] is not s for s in CATALOG):
        print('FAIL: catalogue and name index disagree')
        ok = False
    for bad in (Spec(CATALOG[0].name, 100, 'test', m_ground_mud, 'taken'), Spec('no_caps', 100, 'test', m_ground_mud, 'name')):
        try:
            register_set(bad)
            print('FAIL: register_set accepted %r' % bad.name)
            ok = False
        except ValueError:
            pass
    before = len(CATALOG)
    with tempfile.TemporaryDirectory() as tmp:
        with open(os.path.join(tmp, 'zz_selftest.py'), 'w', encoding='utf-8') as fh:
            fh.write('from generate_textures import Spec, m_ground_mud, register_set\n'
                     "register_set(Spec('Selftest_Module', 100, 'test', m_ground_mud, 'selftest', lum=(52, 85, 132)))\n")
        try:
            loaded = load_extensions(tmp)
            name, st = build_material('Selftest_Module', 256, 1, tmp, False)
            built = os.path.exists(os.path.join(tmp, 'T_Selftest_Module_BC.png'))
            print('module set: loaded %s, built %s at 256 px (luma p50 %.0f)' % (loaded, name, st['lumP50']))
            if loaded != ['zz_selftest'] or CATALOG[-1].name != 'Selftest_Module' or not built:
                print('FAIL: a set module was not loaded or its set did not build')
                ok = False
        finally:
            for spec in CATALOG[before:]:
                CAT.pop(spec.name, None)
                _SET_SOURCE.pop(spec.name, None)
            del CATALOG[before:]
            for key in [k for k in sys.modules if k.startswith('generate_textures_ext_zz_selftest_')]:
                del sys.modules[key]
    return ok


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', help='output directory')
    ap.add_argument('--size', type=int, default=2048, help='texture size (power of two)')
    ap.add_argument('--only', default='', help='comma-separated material names')
    ap.add_argument('--previews', action='store_true', help='write previews and a contact sheet')
    ap.add_argument('--jobs', type=int, default=min(6, os.cpu_count() or 1), help='parallel processes')
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--qa', metavar='DIR', help='measure the PNG sets in DIR against their bands and exit')
    ap.add_argument('--report-dir', help='where --qa writes its report and previews (default DIR/_qa)')
    ap.add_argument('--no-qa-gate', action='store_true', help='exit 0 even when a generated set leaves its band')
    args = ap.parse_args(argv)
    if args.selftest:
        return 0 if selftest() else 1
    if args.qa:
        return run_qa(args.qa, args.report_dir, args.previews, args.jobs)
    if not args.out:
        ap.error('--out is required')
    if args.size < 256 or args.size > 4096 or args.size & (args.size - 1):
        ap.error('--size must be a power of two between 256 and 4096')
    names = [s.name for s in CATALOG]
    if args.only:
        want = [s.strip() for s in args.only.split(',') if s.strip()]
        bad = [w for w in want if w not in CAT]
        if bad:
            ap.error('unknown material(s): %s' % ', '.join(bad))
        todo = want
    else:
        todo = names
    os.makedirs(args.out, exist_ok=True)
    if args.previews:
        os.makedirs(os.path.join(args.out, '_previews'), exist_ok=True)
    t0 = time.time()
    results = _run_pool(build_material, args.jobs, [(n, args.size, args.seed, args.out, args.previews) for n in todo])
    # Keep the height spans of sets not rebuilt in this run (--only).
    spans = {}
    mp = os.path.join(args.out, 'manifest.json')
    if os.path.exists(mp):
        try:
            with open(mp, encoding='utf-8') as fh:
                spans = {m['name']: m.get('heightSpanCm') for m in json.load(fh).get('materials', [])}
        except (OSError, ValueError):
            spans = {}
    spans.update({n: st['heightSpanCm'] for n, st in results.items()})
    manifest = {'generator': GENERATOR, 'size': args.size,
                'materials': [dict({'name': s.name, 'tileCm': s.tile, 'category': s.cat, 'family': s.family,
                                    'description': s.desc},
                                   **({'heightSpanCm': spans[s.name]} if spans.get(s.name) else {}))
                              for s in CATALOG]}
    with open(mp, 'w', encoding='utf-8') as fh:
        json.dump(manifest, fh, indent=2)
        fh.write('\n')
    nfail = write_qa_report(results, os.path.join(args.out, '_qa'),
                            'Texture QA: generated at %d px (seed %d)' % (args.size, args.seed))
    if args.previews:
        sheet = make_contact_sheet(os.path.join(args.out, '_previews'), [n for n in names if n in results],
                                   os.path.join(args.out, '_previews', 'contact_sheet.jpg'),
                                   'Generated at %d px' % args.size)
        if sheet:
            print('contact sheet:', sheet)
    print('QA report:', os.path.join(args.out, '_qa', 'qa_report.md'))
    print('done: %d material(s) in %.1fs, %d outside their bands' % (len(results), time.time() - t0, nfail))
    if nfail and size_gate(args.size) and not args.no_qa_gate:
        return 1
    return 0


def size_gate(size):
    """The bands are tuned for the shipping size; below 1024 px the slope and energy numbers drift."""
    return size >= 1024


def _report(name, st):
    f0 = ('  F0 %3.0f' % st['f0P50']) if 'f0P50' in st else ''
    print('%-22s %5.1fs  luma %3.0f/%3.0f/%3.0f  blk %4.1f%%  rough %.2f  slope %2.0f/%2.0f  E %2.0f/%2.0f/%2.0f%s  %s'
          % (name, st['time'], st['lumP5'], st['lumP50'], st['lumP95'], 100 * st['black'], st['roughP50'],
             st['slopeP50'], st['slopeP95'], 100 * st['eLo'], 100 * st['eMid'], 100 * st['eHi'], f0,
             'ok' if not st['fails'] else 'FAIL: ' + '; '.join(st['fails'])), flush=True)


# Last, once every name above exists for the modules to import (workers load them too).
EXTENSIONS = load_extensions()


if __name__ == '__main__':
    sys.exit(main())
