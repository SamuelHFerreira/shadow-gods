#!/usr/bin/env python3
"""Procedural, tileable PBR texture generator for Shadow Gods (Emberfall Vale material set).

Usage:
  python3 generate_textures.py --out <dir> [--size 2048] [--only Name1,Name2] [--previews]
                               [--jobs N] [--seed S]
  python3 generate_textures.py --selftest

Only numpy, scipy and Pillow are used. Output is deterministic for a given --seed: every material
draws from its own random stream (seeded from the seed and the material name), so --only and
--jobs never change a material's pixels. --size must be a power of two (256..4096); the layout of
every material is defined in centimetres, so a small --size is a faithful low-resolution preview
of the full-size result (fine detail is simply band-limited away).

Per material <Name> the output folder receives:
  T_<Name>_BC.png   base colour, sRGB, RGB 8-bit
  T_<Name>_N.png    tangent-space normal map, RGB 8-bit, DirectX / Unreal convention (see below)
  T_<Name>_ORM.png  linear RGB 8-bit: R = ambient occlusion, G = roughness, B = metallic
plus manifest.json (name, tileCm, category, description) and, with --previews,
_previews/<Name>.jpg (base colour tiled 2x2 next to a lit render tiled 2x2) and
_previews/contact_sheet.jpg (all materials present in the folder).

Normal map convention (DirectX / Unreal, "green down"):
  With image row index r increasing downward, column index c increasing to the right and the
  height field H(r, c) (centimetres; slopes use the physical pixel size), the stored normal is
      n = normalize(-dH/dc, -dH/dr, 1)   ->   RGB = round((n * 0.5 + 0.5) * 255)
  so a raised bump has a bright red right edge, a bright green BOTTOM edge and a dark green top
  edge. Import into Unreal as a Normal map with "Flip Green Channel" off. `--selftest` renders a
  synthetic dome and asserts exactly this (green > 128 below the apex, < 128 above it, red > 128
  right of it), and checks that every primitive tiles.

Tiling: all noise is synthesised in the frequency domain on a periodic grid, Voronoi/instance
lookups use wrap-around cell indices and torus distances, row layouts wrap in both directions,
and every blur/derivative uses wrap-around boundaries, so all maps repeat seamlessly.
"""
import argparse
import json
import math
import os
import sys
import time
import zlib
from concurrent.futures import ProcessPoolExecutor, as_completed

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import fft as sfft
from scipy import ndimage
from scipy.special import ndtr

F32 = np.float32
FFT_WORKERS = 2
GENERATOR = "shadow-gods generate_textures.py v1 (procedural, numpy/scipy/Pillow)"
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
    mud = shade(mud, 1.0 - 0.4 * wet)
    spal = palette(['#57524b', '#4b4742', '#5e5549', '#45423f', '#625b50', '#504a44'])
    inst = stones['inst']
    scol = spal[(inst['r0'] * len(spal)).astype(int) % len(spal)] * (0.8 + 0.35 * inst['r1'])[:, None]
    srgb = scol[stones['id']]
    srgb = shade(srgb, 1.0 + 0.12 * c.noise(1.5, 0.25))
    film = np.clip(sstep(1.0, 0.0, st_h - Hs) * 0.85 + 0.25 * c.unoise(6, 1), 0.0, 1.0)
    srgb = lerp(srgb, mud, film[..., None] * 0.8)
    srgb = shade(srgb, 1.0 - 0.3 * wet)
    gcol = shade(mixc(mud, '#5a5248', 0.6), 0.85 + 0.3 * hash01(grit['id'].astype(F32)))
    alb = np.where(is_st[..., None], srgb, np.where(is_gr[..., None], gcol, mud))
    alb = lerp(alb, mixc(shade(alb, 0.7), '#221d18', 0.3), water[..., None])
    rough = 0.9 - 0.55 * wet + 0.04 * c.noise(5, 0.5)
    rough = np.where(is_st, 0.7 - 0.3 * wet, rough)
    rough = lerp(rough, 0.04 + 0.03 * c.unoise(8, 2), water)
    ao = c.ao(H, (0.4, 1.5, 5.0), 0.9)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.0)


def m_ground_autumngrass(c):
    soil_h = c.noise(80, 1.0, beta=1.4) * 0.6
    flow = c.noise(240, 60, beta=2.0) * 1.4 + F32(c.rng.uniform(0, TAU))
    cover = c.unoise(170, 10, beta=1.2)
    dens = 0.55 + 0.45 * sstep(0.15, 0.6, cover)
    nlay = 20
    blades = c.scatter(64, shp_blade, layers=nlay, length=(2.6, 5.4), aspect=(0.055, 0.095),
                       angle=flow, spread=0.55, density=dens, zstep=0.3, z=(0.0, 0.3), vpad=0.18,
                       extra=lambda r, s: {'bend': (r.random(s) - 0.5) * 0.35,
                                           'th': r.uniform(0.08, 0.16, s),
                                           'lift': r.uniform(0.0, 0.5, s)})
    top = nlay * 0.3
    pn = c.noise(2.5, 0.6)
    leaves = c.scatter(32, shp_leaf, layers=2, length=(3.0, 5.2), aspect=(0.42, 0.62),
                       density=0.1 + 0.18 * c.unoise(120, 20), z=(top * 0.35, top + 0.6),
                       fields={'pn': pn}, extra=_leaf_extra)
    H = soil_h.copy()
    alb = ramp(c.unoise(10, 1.0), [(0, '#1c1713'), (1, '#2b231b')])
    rough = np.full(H.shape, 0.95, F32)
    bi = blades['inst']
    macro = c.unoise(200, 40, beta=1.4)
    hue = np.clip(bi['r0'] * 0.8 + c.sample(macro, bi['X'], bi['Y']) * 0.35 - 0.08, 0, 1)
    bcol = ramp(hue, [(0.0, '#4d3826'), (0.18, '#6e4527'), (0.38, '#8a5f33'), (0.55, '#82472a'),
                      (0.7, '#733822'), (0.85, '#93754a'), (1.0, '#5f5431')])
    bcol = bcol * (0.85 + 0.45 * bi['r1'])[:, None]
    depth = (0.5 + 0.55 * bi['layer'] / (nlay - 1))
    bcol = bcol * depth[:, None]
    m = blades['mask']
    t = (blades['u'] + 1.0) * 0.5
    edge = np.abs(blades['v']) / (bi['asp'][blades['id']] * (1.0 - t * t) + 1e-3)
    bc = bcol[blades['id']] * (0.6 + 0.5 * t)[..., None] * (1.0 - 0.25 * np.clip(edge, 0, 1) ** 2)[..., None]
    bc = shade(bc, 1.0 + 0.08 * c.noise(1.0, 0.2))
    H = np.where(m, np.maximum(H, blades['h']), H)
    alb = np.where(m[..., None], bc, alb)
    rough = np.where(m, 0.76 + 0.08 * bi['r2'][blades['id']], rough)
    lm = leaves['mask'] & (leaves['h'] > H)
    lc = _leaf_colours(c, leaves, ['#6a301b', '#5a2420', '#7a4a22', '#5a3a24', '#76552d', '#4b2d1e'])
    H = np.where(lm, leaves['h'], H)
    alb = np.where(lm[..., None], lc, alb)
    rough = np.where(lm, 0.66, rough)
    alb = saturate(shade(alb, 0.94 + 0.12 * c.unoise(120, 6, beta=1.0)), 0.85)
    ao = c.ao(H, (0.4, 1.5, 4.0), 0.9)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.8)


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
    wx = c.noise(40, 10, beta=2.0) * F32(0.005)
    wy = c.noise(40, 10, beta=2.0) * F32(0.005)
    vo = c.voronoi(16, jitter=1.0, warp=(wx, wy), relax=2)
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
    alb = mixc(alb, '#16120f', np.clip((1.0 - ao) * 1.3, 0, 1) * 0.6)
    damp = c.unoise(160, 8, beta=1.0)
    rough = np.where(is_st, 0.74 + 0.05 * c.noise(3, 0.4) - 0.16 * polish, 0.88)
    rough = rough - 0.18 * sstep(0.5, 0.9, damp)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.0)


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
    alb = mixc(alb, '#151210', np.clip(crack * (1.0 - 0.6 * ash) + crack2 * 0.6, 0, 1) * 0.85)
    cc = ramp(hash01(chunks['id'].astype(F32)), [(0, '#191716'), (1, '#2b2724')])
    cc = shade(cc, 1.0 + 0.15 * c.noise(0.6, 0.15))
    alb = np.where(is_ch[..., None], cc, alb)
    bi = bone['inst']
    bcol = ramp(bi['r0'], [(0, '#857b68'), (0.5, '#958b77'), (1, '#a1967f')])[bone['id']]
    bcol = mixc(bcol, '#4a423a', np.clip(sstep(0.55, 0.95, c.unoise(1.5, 0.3)) + 0.4 * char, 0, 1) * 0.55)
    alb = np.where(is_bn[..., None], bcol, alb)
    alb = mixc(alb, '#141110', np.clip((1.0 - ao) * 1.2, 0, 1) * 0.5)
    rough = 0.9 + 0.06 * ash - 0.08 * char
    rough = np.where(is_ch, 0.66, np.where(is_bn, 0.62, rough))
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.0)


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
    alb = ramp(c.unoise(20, 2), [(0, '#1b1612'), (1, '#29211a')])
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
    ncol = ncol * (0.65 + 0.4 * ni['layer'] / 6.0)[:, None]
    put(needles['mask'], Hs + needles['h'], ncol[needles['id']] * (0.8 + 0.25 * (needles['u'] + 1) * 0.5)[..., None],
        0.7)
    lc = _leaf_colours(c, leaves, ['#4b3626', '#3c2b1f', '#58402c', '#2e231b', '#64492d', '#4a3020', '#55402a'],
                       decay=0.6)
    lc = shade(lc, (0.6 + 0.4 * leaves['inst']['layer'][leaves['id']] / 4.0))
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
    alb = shade(alb, 0.92 + 0.14 * c.unoise(120, 10, beta=1.2))
    ao = c.ao(H, (0.4, 1.5, 5.0), 1.0)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.9)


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
    spal = palette(['#5b554d', '#4d4944', '#615a4f', '#57504a', '#433f3a', '#5e584f', '#4f4a42', '#58524c'])
    pick = rng.integers(0, len(spal), n)
    val = rng.uniform(0.82, 1.12, n).astype(F32)
    bc = (spal[pick] * val[:, None])[bid]
    bc = shade(bc, 1.0 + 0.08 * c.noise(20, 1.0, beta=1.1) + 0.04 * c.noise(1.0, 0.2))
    edgew = sstep(0.0, 0.4, p) * sstep(1.0, 0.5, p)
    bc = mixc(bc, '#6b655b', edgew * 0.3)
    streak = c.unoise(50, 2.5, aniso=(1, 9))
    grime = sstep(0.55, 0.9, streak) * (0.4 + 0.6 * np.exp(-g['v'] * 2.5)) * sstep(0.25, 0.7, c.unoise(150, 20))
    bc = mixc(bc, '#2a251f', grime * 0.5)
    mortar = ramp(c.unoise(10, 1), [(0, '#38352f'), (1, '#46423b')])
    alb = np.where(is_b[..., None], bc, mortar)
    alb = mixc(alb, '#1e1b17', np.clip(cav * 1.4, 0, 1) * 0.6)
    moss = sstep(0.3, 0.6, cav + 0.55 * (c.unoise(30, 2, beta=1.0) - 0.5)) * sstep(0.3, 0.75, c.unoise(120, 15))
    mcol = ramp(c.unoise(2, 0.3), [(0, '#222818'), (0.5, '#2c3420'), (1, '#384126')])
    alb = lerp(alb, mcol, (moss * 0.85)[..., None])
    H = H + moss * (0.2 + 0.12 * c.noise(0.8, 0.2))
    rough = np.where(is_b, 0.8 + 0.05 * c.noise(5, 0.5), 0.9)
    rough = lerp(rough, 0.95, moss) - 0.05 * edgew
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.0)


def m_stone_rock(c):
    T, rng = c.T, c.rng
    wx = c.noise(40, 10) * F32(0.005)
    wy = c.noise(40, 10) * F32(0.005)
    vo = c.voronoi(8, jitter=1.0, warp=(wx, wy), relax=1)
    n = vo['n']
    ax = rng.normal(0, 0.3, n).astype(F32)[vo['id']]
    ay = rng.normal(0, 0.3, n).astype(F32)[vo['id']]
    off = rng.normal(0, 2.0, n).astype(F32)[vo['id']]
    facets = c.blur(-(vo['mx'] * ax + vo['my'] * ay) * T + off, 0.5)
    vo2 = c.voronoi(16, jitter=1.0, warp=(wx, wy), relax=1)
    ax2 = rng.normal(0, 0.22, vo2['n']).astype(F32)[vo2['id']]
    ay2 = rng.normal(0, 0.22, vo2['n']).astype(F32)[vo2['id']]
    off2 = rng.normal(0, 0.6, vo2['n']).astype(F32)[vo2['id']]
    facets2 = c.blur(-(vo2['mx'] * ax2 + vo2['my'] * ay2) * T + off2, 0.4)
    big = c.noise(300, 12, beta=2.0) * 5.0
    rid = c.ridged(60, 6, beta=1.5) * 2.5
    frac = sstep(1.0, 0.0, vo['edge'] * T + c.noise(4, 0.8) * 0.4) * sstep(0.3, 0.6, c.unoise(80, 10))
    det = (c.noise(15, 1.5, beta=1.4) * 0.6 + c.ridged(5, 0.8, beta=1.2) * 0.3
           + c.noise(1.2, 0.25) * 0.015)
    H = big + rid + facets * 0.8 + facets2 * 0.5 - frac * 2.5 + det
    ao = c.ao(H, (0.6, 2.5, 8.0), 1.0)
    cav = 1.0 - ao
    hi = sstep(-0.3, 1.5, H - c.blur(H, 8.0))
    tone = c.unoise(180, 10, beta=1.2)
    alb = ramp(tone, [(0, '#48494a'), (0.35, '#525049'), (0.7, '#58504a'), (1, '#4d4741')])
    alb = shade(alb, 1.0 + 0.1 * c.noise(25, 2, beta=1.2) + 0.05 * c.noise(1.2, 0.2))
    grain = sstep(0.75, 0.9, c.unoise(0.6, 0.15))
    alb = mixc(alb, '#6c6861', grain * 0.25)
    alb = mixc(alb, '#6e6961', hi * 0.35)
    alb = mixc(alb, '#262320', np.clip(cav * 1.5, 0, 1) * 0.7)
    # crusty lichen: clusters of small spots, denser on exposed highs
    cluster = sstep(0.45, 0.8, c.unoise(90, 15, beta=1.3) * 0.75 + hi * 0.35)
    spots = sstep(0.62, 0.7, c.unoise(3, 0.4, beta=1.0))
    lich = spots * cluster
    alb = mixc(alb, '#676a5b', lich * 0.6)
    lich2 = sstep(0.88, 0.94, c.unoise(2.5, 0.4)) * sstep(0.55, 0.8, c.unoise(120, 30))
    alb = mixc(alb, '#71553a', lich2 * 0.45)
    moss = sstep(0.3, 0.6, cav + 0.5 * (c.unoise(40, 3, beta=1.0) - 0.5)) * sstep(0.4, 0.75, c.unoise(150, 20))
    alb = mixc(alb, '#2b3220', moss * 0.7)
    H = H + (lich * 0.03 + moss * 0.15)
    rough = 0.84 + 0.04 * c.noise(6, 0.5) + 0.06 * lich + 0.08 * moss - 0.08 * hi
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.0)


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
    val = rng.uniform(0.82, 1.12, n).astype(F32)
    alb = (pal[pick] * val[:, None])[bid]
    weather = np.clip(c.unoise(60, 2, beta=1.0, aniso=(10, 1)) * 0.7 + rng.random(n).astype(F32)[bid] * 0.4
                      - 0.15, 0, 1)
    alb = mixc(alb, '#56514a', weather * 0.45)
    alb = shade(alb, (1.0 - 0.5 * late) * (1.0 + 0.12 * fib))
    alb = mixc(alb, '#2a1d14', kring * 0.45)
    alb = mixc(alb, '#1d130c', kcore * 0.9)
    alb = mixc(alb, '#1d1612', checks * 0.8)
    alb = mixc(alb, '#1a140f', sstep(1.4, 0.0, e) * 0.5)
    alb = mixc(alb, '#120e0b', sstep(0.05, -0.05, e))
    alb = mixc(alb, '#4b2e1f', halo * 0.45)
    alb = mixc(alb, '#2a2421', head)
    grime = sstep(0.5, 0.9, c.unoise(60, 3, beta=1.0))
    alb = shade(alb, 1.0 - 0.15 * grime)
    rough = 0.8 + 0.06 * late - 0.05 * weather + 0.08 * (1 - p) + 0.04 * grime
    rough = lerp(rough, 0.55, head)
    ao = c.ao(H, (0.3, 1.0, 3.0), 1.0)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.2)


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
    alb = ramp(t, [(0, '#18120e'), (0.25, '#211a15'), (0.55, '#312822'), (0.8, '#3d342d'), (1, '#4a4139')])
    alb = shade(alb, 1.0 + 0.08 * fib + 0.08 * c.noise(15, 1.5, beta=1.2) + 0.05 * flake / 0.25
                + 0.12 * (strands - 0.6) * plate)
    top = crest * plate
    alb = mixc(alb, '#57524a', top * 0.3 * sstep(0.2, 0.8, c.unoise(60, 3, beta=1.0)))
    alg = sstep(0.45, 0.85, c.unoise(70, 4, beta=1.0)) * plate * (1.0 - 0.6 * crest)
    alb = mixc(alb, '#343a2b', alg * 0.35)
    lich = sstep(0.86, 0.93, c.unoise(2.5, 0.4) * 0.7 + crest * 0.3) * plate
    alb = mixc(alb, '#66675a', lich * 0.55)
    alb = mixc(alb, '#100c0a', hcrack * 0.7)
    rough = 0.9 + 0.05 * (1.0 - ao) - 0.04 * top
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.0)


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
    clev = terrace(c.noise(25, 3, aniso=(3, 1)) * 2.0 + c.noise(6, 1.5, aniso=(4, 1)) * 0.4
                   + rng.random(n).astype(F32)[sid] * 3, 0.8, hard=6.0) * 0.1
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
    alb = mixc(alb, '#121314', np.clip(cav * 1.6, 0, 1) * 0.7)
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
    mcol = ramp(c.unoise(1.5, 0.3), [(0, '#1e2415'), (0.5, '#29321c'), (1, '#344022')])
    alb = lerp(alb, mcol, (moss * 0.85)[..., None])
    H = H + moss * (0.2 + 0.1 * c.noise(0.6, 0.15)) + lich * 0.02
    rough = 0.62 + 0.06 * c.noise(8, 1) + 0.1 * weather + 0.3 * moss + 0.25 * lich
    return dict(height=H, albedo=alb, rough=np.clip(rough, 0, 0.98), metal=0.0, ao=ao, nstrength=1.0)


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
    H = base + np.where(sm, straw['h'], -0.2) + c.noise(2, 0.4, aniso=(1, 8)) * 0.05
    ao = c.ao(H, (0.3, 1.2, 4.0), 1.0)
    cav = 1.0 - ao
    t = (straw['u'] + 1.0) * 0.5
    scol = ramp(si['r0'], [(0, '#3a3229'), (0.3, '#4c4235'), (0.6, '#5f5342'), (0.85, '#6d604c'), (1, '#7b6b51')])
    scol = scol * (0.65 + 0.4 * si['layer'] / 8.0)[:, None]
    alb = scol[straw['id']] * (0.85 + 0.25 * np.sin(np.pi * np.clip(t, 0, 1)))[..., None]
    alb = shade(alb, 1.0 - 0.3 * (np.abs(straw['v']) / (si['asp'][straw['id']] + 1e-4)) ** 2)
    alb = np.where(sm[..., None], alb, hexrgb('#1a1612'))
    butt = np.where(covered, ends, 0.0)
    alb = mixc(alb, '#2a2219', butt * 0.45)                           # weathered, darker cut ends
    fresh = sstep(0.8, 0.95, c.unoise(40, 4, beta=1.0))
    alb = mixc(alb, '#6f5c3e', fresh * 0.3)
    rot = sstep(0.5, 0.9, c.unoise(80, 6, beta=1.0))
    alb = shade(alb, 1.0 - 0.3 * rot)
    alg = sstep(0.45, 0.8, c.unoise(50, 3, beta=1.0)) * (0.4 + 0.6 * butt)
    alb = mixc(alb, '#2e3224', alg * 0.4)
    alb = mixc(alb, '#14100d', np.clip(cav * 1.4, 0, 1) * 0.5)
    rough = 0.88 + 0.06 * cav + 0.03 * alg
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.9)


def m_plaster_daub(c):
    T, rng = c.T, c.rng
    H = (c.noise(140, 5, beta=1.9) * 0.55 + c.noise(25, 3, aniso=(2.5, 1)) * 0.14
         + c.noise(4, 0.4, beta=1.3) * 0.04 + c.noise(0.7, 0.15) * 0.006)
    # the plaster comes off in angular flakes, clustered where the wall is most weathered
    fw = c.noise(10, 3) * F32(0.004)
    flakes = c.voronoi(32, jitter=1.0, warp=(fw, c.noise(10, 3) * F32(0.004)), relax=1)
    # smaller, rarer clusters: big blotches read as a cow pattern on whole house walls
    region = c.unoise(70, 12, beta=1.6)
    prob = sstep(0.8, 0.98, c.sample(region, flakes['px'], flakes['py'])) * 0.55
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
    alb = mixc(alb, '#4b4339', stain * 0.5)
    blot = sstep(0.5, 0.9, c.unoise(30, 2, beta=1.0))
    alb = mixc(alb, '#585044', blot * 0.3)
    soot = sstep(0.55, 0.95, c.unoise(100, 8, beta=1.2))
    alb = mixc(alb, '#3a3633', soot * 0.3)
    alb = mixc(alb, '#5a5044', sstep(0.4, 0.9, region) * 0.35)          # damp, dirtier where it flakes
    daub = ramp(c.unoise(6, 0.6), [(0, '#463a2c'), (1, '#5a4a37')])
    sc = ramp(hash01(straw['id'].astype(F32)), [(0, '#5e4f37'), (1, '#6e5d40')])
    daub = np.where(straw['mask'][..., None], sc, daub)
    alb = lerp(alb, daub, hole[..., None])
    alb = mixc(alb, '#2a241f', np.clip(crack * 0.85 + cav * 0.6, 0, 1))
    rough = 0.88 + 0.06 * hole - 0.03 * lime + 0.04 * stain
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.0)


def m_metal_darksteel(c):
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
    cloud = c.noise(40, 1.0, beta=0.9)                      # broad-band smudge / oxide cloudiness
    broad = np.clip(0.5 + 0.35 * c.noise(90, 6, beta=1.3), 0, 1)
    brush = sstep(0.55, 0.95, c.unoise(12, 0.4, beta=0.8, aniso=(10, 1))) * broad
    ridge = sstep(0.0, 0.03, ham - c.blur(ham, 0.8))
    wear = np.clip(broad * broad * 0.45 + ridge * 0.35 * broad + brush * 0.5, 0, 1)
    base = ramp(np.clip(0.5 + 0.18 * cloud, 0, 1), [(0, '#333437'), (0.5, '#3d3e42'), (1, '#46474b')])
    tint = c.noise(60, 8, beta=1.4)
    base = mixc(base, '#363a44', np.clip(tint, 0, 1) * 0.3)
    base = mixc(base, '#413b35', np.clip(-tint, 0, 1) * 0.25)
    bright = ramp(c.unoise(6, 0.5), [(0, '#74767a'), (1, '#86888c')])
    alb = lerp(base, bright, (wear * 0.8)[..., None])
    alb = lerp(alb, hexrgb('#9a9ca0'), (np.maximum(scr * 0.5, deep * 0.6))[..., None])
    ding_rim = (dh > 0.002).astype(F32)
    alb = mixc(alb, '#8d8f93', ding_rim * 0.5)
    alb = mixc(alb, '#262527', np.clip((1.0 - ao) * 2.0 + (dh < -0.004) * 0.5, 0, 1) * 0.5)
    rough = 0.44 + 0.07 * cloud - 0.16 * wear
    rnd = hash01(np.round(scr * 7.0))
    rough = rough - 0.1 * scr * (rnd > 0.5) + 0.08 * scr * (rnd <= 0.5) - 0.1 * deep
    return dict(height=H, albedo=alb, rough=np.clip(rough, 0.15, 0.8), metal=1.0, ao=ao, nstrength=1.8)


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
    tone = np.clip(c.unoise(12, 0.8, beta=1.0) * 0.5 + (1.0 - heavy) * 0.35 + 0.1 * grain
                   + 0.1 * hash01(vo['id'].astype(F32)) - 0.05, 0, 1)
    rc = ramp(tone, [(0, '#24160f'), (0.25, '#371f15'), (0.5, '#4b2a1a'), (0.75, '#5e341d'), (1, '#6e4023')])
    ochre = sstep(0.72, 0.95, c.unoise(15, 1.0, beta=1.0, aniso=(1, 3)))
    rc = mixc(rc, '#665032', ochre * 0.35)
    rc = mixc(rc, '#1b100b', np.clip(cav * 1.4 + (ph < -0.02) * 0.5, 0, 1) * 0.7)
    rc = mixc(rc, '#2b1a12', missing * 0.6)
    front = sstep(0.62, 0.68, bare_n) * rust
    metc = ramp(c.unoise(6, 0.6), [(0, '#4a4642'), (0.5, '#57524d'), (1, '#64605a')])
    metc = mixc(metc, '#2f2b28', np.clip(sstep(0.4, 0.8, c.unoise(3, 0.3)) * 0.3 + cav, 0, 1))
    alb = lerp(metc, rc, rust[..., None])
    alb = mixc(alb, '#3a2216', front * 0.4)
    metal = np.clip(bare * 1.1 - 0.05, 0.0, 1.0)
    rough = lerp(0.4 + 0.08 * c.noise(4, 0.4), 0.86 + 0.06 * c.noise(2, 0.3) + 0.04 * grain, rust)
    return dict(height=H, albedo=alb, rough=rough, metal=metal, ao=ao, nstrength=1.3)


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
    alb = mixc(alb, '#5f4330', scuff * 0.5 * (0.6 + 0.4 * c.unoise(1.0, 0.2)))
    alb = mixc(alb, '#1b120c', np.clip(crease * 0.7 + cav * 1.4, 0, 1) * 0.6)
    oil = sstep(0.55, 0.9, c.unoise(50, 6, beta=1.2))
    alb = shade(alb, 1.0 - 0.15 * oil)
    rough = 0.55 - 0.05 * peb + 0.2 * scuff + 0.06 * crease - 0.08 * oil + 0.04 * c.noise(5, 0.5)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.6)


def m_cloth_rough(c):
    rng = c.rng
    nth = 128                                                    # threads per tile each way
    X = c.x * nth + c.noise(25, 4) * 0.22
    Y = c.y * nth + c.noise(25, 4) * 0.22
    i = np.floor(X)
    a = X - i - 0.5
    j = np.floor(Y)
    b = Y - j - 0.5
    rw = rng.random(nth).astype(F32)
    rf = rng.random(nth).astype(F32)
    ii = i.astype(np.int64) % nth
    jj = j.astype(np.int64) % nth
    slub_w = c.noise(5, 0.8, aniso=(1, 6))
    slub_f = c.noise(5, 0.8, aniso=(6, 1))
    tw = 0.36 + 0.07 * slub_w + 0.06 * (rw[ii] - 0.5)
    tf = 0.36 + 0.07 * slub_f + 0.06 * (rf[jj] - 0.5)
    zw = 0.5 * np.cos(np.pi * (Y - 0.5) + np.pi * i)
    zf = -0.5 * np.cos(np.pi * (X - 0.5) + np.pi * j)
    qa = a / tw
    qb = b / tf
    secw = np.sqrt(np.maximum(1.0 - qa * qa, 0.0))
    secf = np.sqrt(np.maximum(1.0 - qb * qb, 0.0))
    twist_w = np.sin(TAU * (a * 1.5 + Y * 2.5)) * 0.08
    twist_f = np.sin(TAU * (b * 1.5 + X * 2.5)) * 0.08
    r = 0.1
    Hw = np.where(np.abs(qa) < 1, (zw * 0.6 + secw + twist_w * secw) * r, -1.0)
    Hf = np.where(np.abs(qb) < 1, (zf * 0.6 + secf + twist_f * secf) * r, -1.0)
    on_w = Hw >= Hf
    H = np.maximum(np.maximum(Hw, Hf), -0.12)
    fuzz = c.scatter(128, shp_line, layers=2, length=(0.08, 0.3), aspect=(0.01, 0.01), density=0.6,
                     extra=lambda r_, s: {'wcm': r_.uniform(0.004, 0.008, s), 'str': r_.uniform(0.3, 1.0, s)})
    fz = np.where(fuzz['mask'], fuzz['h'], 0.0)
    H = H + fz * 0.01 + c.noise(0.3, 0.05) * 0.003 + c.noise(20, 3, beta=1.6) * 0.03
    ao = c.ao(H, (0.03, 0.1, 0.4), 1.0)
    cav = 1.0 - ao
    tv = np.where(on_w, rw[ii], rf[jj])
    alb = ramp(np.clip(0.5 + 0.6 * (tv - 0.5) + 0.1 * np.where(on_w, slub_w, slub_f), 0, 1),
               [(0, '#5d5851'), (0.5, '#6c675f'), (1, '#7c766d')])
    heather = sstep(0.85, 0.95, hash01(np.where(on_w, ii, jj + 1000).astype(F32)))
    alb = shade(alb, 1.0 - 0.14 * heather)
    alb = mixc(alb, '#8a847a', fz * 0.35)
    dirt = sstep(0.5, 0.9, c.unoise(40, 3, beta=1.1))
    alb = mixc(alb, '#4a443c', dirt * 0.3)
    alb = mixc(alb, '#1e1c19', np.clip(cav * 1.6, 0, 1) * 0.6)
    rough = 0.9 + 0.05 * cav
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.2)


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
    alb = mixc(alb, '#6b5c45', brown * 0.4)
    dirt = sstep(0.55, 0.95, c.unoise(8, 0.6, beta=1.0))
    alb = mixc(alb, '#5b4f3f', dirt * 0.3)
    alb = mixc(alb, '#3a2f24', np.clip(cav * 1.8 + crack * 0.8 + (ph < -0.01) * 0.4, 0, 1) * 0.75)
    rough = 0.56 + 0.06 * c.noise(6, 0.6) + 0.12 * dirt + 0.1 * cav
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.3)


def m_fur_coarse(c):
    flow = F32(math.pi / 2) + c.noise(30, 8, beta=2.0) * 0.5
    nl = 14
    tufts = c.scatter(32, shp_tuft, layers=nl, length=(1.1, 1.7), aspect=(0.12, 0.2), angle=flow, spread=0.18,
                      zstep=0.05, z=(0.0, 0.05), vpad=0.05,
                      extra=lambda r, s: {'bend': (r.random(s) - 0.5) * 0.2, 'th': r.uniform(0.07, 0.12, s),
                                          'ns': r.uniform(4, 7, s)})
    m = tufts['mask']
    H = np.where(m, tufts['h'], -0.05) + c.noise(15, 3, beta=1.6) * 0.1
    ti = tufts['inst']
    tid = tufts['id']
    t = np.clip((tufts['u'] + 1.0) * 0.5, 0, 1)
    k = np.floor((tufts['v'] / (ti['asp'][tid] + 1e-4) + 1.0) * 0.5 * ti['ns'][tid])
    sv = hash01(k, ti['r2'][tid])
    macro = c.unoise(25, 4, beta=1.3)
    mtone = c.sample(macro, ti['X'], ti['Y'])[tid]
    grizzle = (sv > 0.84) & (ti['r0'][tid] > 0.35)
    root = ramp(np.clip(ti['r0'][tid] * 0.6 + mtone * 0.4, 0, 1), [(0, '#18120e'), (0.5, '#221913'), (1, '#2d2219')])
    tipc = ramp(np.clip(ti['r1'][tid] * 0.6 + mtone * 0.4, 0, 1), [(0, '#3a2d23'), (0.6, '#4b3a2c'), (1, '#5a4734')])
    alb = lerp(root, tipc, (t ** 1.2)[..., None])
    alb = shade(alb, 0.78 + 0.4 * sv)
    alb = np.where(grizzle[..., None], mixc(alb, '#6a6257', t * 0.75), alb)
    depth = 0.45 + 0.55 * ti['layer'][tid] / (nl - 1)
    alb = shade(alb, depth)
    alb = np.where(m[..., None], alb, hexrgb('#110d0a'))
    ao = c.ao(H, (0.05, 0.2, 0.8), 1.0)
    rough = np.where(m, 0.66 + 0.12 * t, 0.9)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=1.1)


def m_foliage_autumn(c):
    pn = c.noise(3.0, 0.8)
    nl = 9
    leaves = c.scatter(32, shp_leaf, layers=nl, length=(3.2, 5.6), aspect=(0.4, 0.62), zstep=0.4, z=(0.0, 0.4),
                       fields={'pn': pn * 0.5}, extra=_leaf_extra)
    clump = c.noise(60, 12, beta=1.6) * 2.5
    m = leaves['mask']
    H = np.where(m, leaves['h'], -1.0) + clump
    lc = _leaf_colours(c, leaves, ['#5e2a17', '#4e1c1a', '#70401d', '#53331f', '#6a4c25', '#5a1f1c', '#66391c'],
                       decay=0.45)
    li = leaves['inst']
    depth = 0.35 + 0.65 * li['layer'][leaves['id']] / (nl - 1)
    lc = shade(saturate(lc, 0.75), depth)
    alb = np.where(m[..., None], lc, hexrgb('#100b09'))
    alb = shade(alb, 0.92 + 0.16 * c.unoise(80, 10, beta=1.2))
    ao = c.ao(H, (0.4, 1.5, 5.0), 1.0)
    rough = np.where(m, 0.6 + 0.08 * li['r2'][leaves['id']], 0.9)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.6)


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
    H = np.where(m, sprays['h'], -1.5) + clump
    si = sprays['inst']
    col = ramp(si['r0'], [(0, '#18211a'), (0.35, '#1f2b1c'), (0.7, '#283521'), (1, '#213029')])
    col = col * (0.8 + 0.4 * si['r1'])[:, None]
    depth = 0.4 + 0.6 * si['layer'] / (nl - 1)
    alb = (col * depth[:, None])[sprays['id']]
    tip = np.clip(np.abs(sprays['v']) / (si['asp'][sprays['id']] + 1e-4), 0, 1)
    alb = lerp(alb, alb * 1.5 + hexrgb('#0b0e06'), (tip * 0.55)[..., None])
    alb = np.where(m[..., None], alb, hexrgb('#0c0f0c'))
    alb = shade(alb, 0.9 + 0.2 * c.unoise(80, 10, beta=1.2))
    ao = c.ao(H, (0.3, 1.2, 4.0), 1.0)
    rough = np.where(m, 0.66, 0.9)
    return dict(height=H, albedo=alb, rough=rough, metal=0.0, ao=ao, nstrength=0.7, nblur=0.06)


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


# ---------------------------------------------------------------------------------------- catalog

CATALOG = [
    ('Ground_Mud', 300, 'ground', m_ground_mud,
     'Dark wet mud with cart ruts, trampled prints, half-buried stones and still puddles (glossy where wet).'),
    ('Ground_AutumnGrass', 400, 'ground', m_ground_autumngrass,
     'Rust, ochre and dead-brown flattened grass with fallen leaves over dark soil; the Vale signature ground.'),
    ('Ground_Cobble', 240, 'ground', m_ground_cobble,
     'Worn irregular cobblestones with dark mud in the joints; village square and road.'),
    ('Ground_Scorched', 300, 'ground', m_ground_scorched,
     'Ash-grey and charcoal cracked scorched earth with soot, charcoal chunks and bone fragments (battlefield).'),
    ('Ground_ForestFloor', 300, 'ground', m_ground_forestfloor,
     'Dark moss cushions, roots, needles, twigs and decaying leaf litter (Thornhollow).'),
    ('Stone_Masonry', 300, 'stone', m_stone_masonry,
     'Irregular rough-cut coursed stone blocks, recessed mortar, weathered chipped edges, grime and crevice moss.'),
    ('Stone_Rock', 400, 'stone', m_stone_rock,
     'Natural faceted rough rock with fractures, lichen and crevice moss (boulders, cliffs, gravestones).'),
    ('Wood_Planks', 200, 'wood', m_wood_planks,
     'Weathered dark planks with grain, gaps, knots, checks and rusty nail heads over joists.'),
    ('Wood_Bark', 150, 'wood', m_wood_bark,
     'Gnarled, deeply furrowed dark bark plates with algae and lichen.'),
    ('Roof_Slate', 200, 'roof', m_roof_slate,
     'Overlapping dark slate shingles in staggered rows, chipped edges, moss and lichen.'),
    ('Roof_Thatch', 200, 'roof', m_roof_thatch,
     'Old dark weathered thatch: straw courses with ragged cut ends, rot and algae.'),
    ('Plaster_Daub', 250, 'wall', m_plaster_daub,
     'Dirty cracked wattle-and-daub plaster with water stains and patches of exposed straw-clay daub.'),
    ('Metal_DarkSteel', 100, 'metal', m_metal_darksteel,
     'Blackened worn steel: hammered dimples, fine scratches, brighter worn patches; metallic 1.'),
    ('Metal_RustIron', 100, 'metal', m_metal_rustiron,
     'Heavily rusted, pitted iron with rust flakes; metallic only where bare iron shows.'),
    ('Leather_Worn', 80, 'fabric', m_leather_worn,
     'Dark brown worn leather with pebble grain, creases, wrinkles and scuffs.'),
    ('Cloth_Rough', 50, 'fabric', m_cloth_rough,
     'Coarse plain-woven wool/linen with slubby threads; desaturated for tinting (cloaks, robes, banners).'),
    ('Bone_Aged', 60, 'organic', m_bone_aged,
     'Yellowed aged bone with pores, foramina, hairline cracks and grime (undead).'),
    ('Fur_Coarse', 60, 'organic', m_fur_coarse,
     'Coarse dark fur clumps with directional flow and grizzled tips (beast-men).'),
    ('Foliage_Autumn', 200, 'foliage', m_foliage_autumn,
     'Dense clump of rust, crimson and dark-orange autumn leaves for solid canopy blobs (no alpha).'),
    ('Foliage_Dark', 200, 'foliage', m_foliage_dark,
     'Dark green-black conifer needle sprays for pine-like canopies (no alpha).'),
]
CAT = {name: (tile, cat, fn, desc) for name, tile, cat, fn, desc in CATALOG}


# ------------------------------------------------------------------------------- map finalisation

def height_to_normal(H, px_cm, strength=1.0):
    """DirectX/Unreal tangent-space normal from height (cm): n = normalize(-dH/dc, -dH/dr, 1)."""
    gx = ndimage.sobel(H, axis=1, mode='wrap') / F32(8.0 * px_cm)
    gy = ndimage.sobel(H, axis=0, mode='wrap') / F32(8.0 * px_cm)
    nx = -gx * F32(strength)
    ny = -gy * F32(strength)
    inv = 1.0 / np.sqrt(nx * nx + ny * ny + 1.0)
    return np.stack([nx * inv, ny * inv, inv], axis=-1).astype(F32)


def to_u8(a):
    return np.clip(np.round(np.asarray(a, np.float32) * 255.0), 0, 255).astype(np.uint8)


def encode_normal(n):
    return to_u8(n * 0.5 + 0.5)


def srgb_to_lin(x):
    return np.where(x <= 0.04045, x / 12.92, ((x + 0.055) / 1.055) ** 2.4).astype(F32)


def lin_to_srgb(x):
    x = np.clip(x, 0.0, 1.0)
    return np.where(x <= 0.0031308, 12.92 * x, 1.055 * x ** (1 / 2.4) - 0.055).astype(F32)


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


def bc_stats(bc8):
    a = bc8.reshape(-1, 3).astype(np.float32)
    mx = a.max(1)
    mn = a.min(1)
    sat = np.where(mx > 0, (mx - mn) / np.maximum(mx, 1), 0)
    lum = a @ np.array([0.2126, 0.7152, 0.0722], np.float32)
    inrange = ((mx >= 25) & (mx <= 150)).mean()
    return {'lumP5': float(np.percentile(lum, 5)), 'lumP50': float(np.percentile(lum, 50)),
            'lumP95': float(np.percentile(lum, 95)), 'maxCh': int(a.max()), 'minCh': int(a.min()),
            'sat': float(sat.mean()), 'inRange25_150': float(inrange)}


# ------------------------------------------------------------------------------------------ preview

def _down(img8, size):
    im = Image.fromarray(img8)
    if im.size[0] != size:
        im = im.resize((size, size), Image.BOX)
    return np.asarray(im)


def render_lit(bc8, n8, orm8):
    """Lambert + GGX specular, sun from the upper-left (~30 degrees), plus a little ambient."""
    base = srgb_to_lin(bc8.astype(F32) / 255.0)
    n = n8.astype(F32) / 127.5 - 1.0
    n /= np.linalg.norm(n, axis=-1, keepdims=True) + 1e-6
    orm = orm8.astype(F32) / 255.0
    ao, rough, metal = orm[..., 0], np.clip(orm[..., 1], 0.04, 1.0), orm[..., 2]
    L = np.array([-0.6, -0.6, 0.53], F32)                # x = right, y = down (image), z = up
    L /= np.linalg.norm(L)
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
    F0 = 0.04 * (1 - metal[..., None]) + base * metal[..., None]
    Fr = F0 + (1 - F0) * (1 - VdH) ** 5
    spec = (D * G)[..., None] * Fr / (4 * NdL * NdV + 1e-4)[..., None]
    diff = base * (1 - metal[..., None]) / math.pi
    sun = 4.2
    col = (diff + spec) * (NdL * sun)[..., None]
    col += ao[..., None] * (base * (1 - metal[..., None]) * 0.25 + F0 * metal[..., None] * 0.35)
    col = col * 1.5
    col = col / (1 + 0.6 * col)
    return to_u8(lin_to_srgb(col))


def make_preview(name, tile_cm, bc8, n8, orm8, out_path, tile_px=256):
    bc = _down(bc8, tile_px)
    nn = _down(n8, tile_px)
    orm = _down(orm8, tile_px)
    lit = render_lit(bc, nn, orm)
    W = tile_px * 4
    head = 22
    canvas = Image.new('RGB', (W, tile_px * 2 + head), (18, 18, 18))
    bct = np.tile(bc, (2, 2, 1))
    litt = np.tile(lit, (2, 2, 1))
    canvas.paste(Image.fromarray(bct), (0, head))
    canvas.paste(Image.fromarray(litt), (tile_px * 2, head))
    d = ImageDraw.Draw(canvas)
    font = ImageFont.load_default()
    d.text((6, 5), '%s   (%d cm tile, base colour 2x2 | lit 2x2, sun upper-left)' % (name, tile_cm),
           fill=(220, 220, 220), font=font)
    canvas.save(out_path, quality=90)


def make_contact_sheet(out_dir, names):
    prev = os.path.join(out_dir, '_previews')
    cells = []
    for name in names:
        p = os.path.join(prev, name + '.jpg')
        if os.path.exists(p):
            cells.append((name, Image.open(p).convert('RGB')))
    if not cells:
        return None
    cols = 4
    cw, th, lab = 128, 128, 16
    rows = (len(cells) + cols - 1) // cols
    pad = 6
    W = cols * (2 * cw + pad) + pad
    Hh = rows * (th + lab + pad) + pad
    sheet = Image.new('RGB', (W, Hh), (18, 18, 18))
    d = ImageDraw.Draw(sheet)
    font = ImageFont.load_default()
    for k, (name, im) in enumerate(cells):
        tile_px = (im.size[0]) // 4
        head = im.size[1] - 2 * tile_px
        bc = im.crop((0, head, tile_px, head + tile_px)).resize((cw, th), Image.LANCZOS)
        lit = im.crop((2 * tile_px, head, 3 * tile_px, head + tile_px)).resize((cw, th), Image.LANCZOS)
        x = pad + (k % cols) * (2 * cw + pad)
        y = pad + (k // cols) * (th + lab + pad)
        d.text((x + 2, y + 2), name, fill=(220, 220, 220), font=font)
        sheet.paste(bc, (x, y + lab))
        sheet.paste(lit, (x + cw, y + lab))
    path = os.path.join(prev, 'contact_sheet.jpg')
    sheet.save(path, quality=90)
    return path


# ------------------------------------------------------------------------------------------- driver

def build_material(name, size, seed, out_dir, previews):
    tile, cat, fn, desc = CAT[name]
    t0 = time.time()
    c = Ctx(name, size, tile, seed)
    res = fn(c)
    H = res['height'].astype(F32)
    alb = np.clip(np.asarray(res['albedo'], F32), 10 / 255.0, 235 / 255.0)
    rough = np.clip(np.broadcast_to(np.asarray(res['rough'], F32), H.shape), 0.02, 1.0)
    metal = np.clip(np.broadcast_to(np.asarray(res.get('metal', 0.0), F32), H.shape), 0.0, 1.0)
    ao = res.get('ao')
    if ao is None:
        ao = c.ao(H)
    Hn = c.blur(H, res['nblur']) if res.get('nblur') else H     # optional sub-pixel softening
    nrm = height_to_normal(Hn, c.px, res.get('nstrength', 1.0))
    bc8 = to_u8(alb)
    n8 = encode_normal(nrm)
    orm8 = to_u8(np.stack([ao, rough, metal], axis=-1))
    for suffix, img in (('BC', bc8), ('N', n8), ('ORM', orm8)):
        Image.fromarray(img, 'RGB').save(os.path.join(out_dir, 'T_%s_%s.png' % (name, suffix)), compress_level=6)
    if previews:
        make_preview(name, tile, bc8, n8, orm8, os.path.join(out_dir, '_previews', name + '.jpg'))
    st = bc_stats(bc8)
    st['seam'] = max(seam_ratio(bc8), seam_ratio(n8), seam_ratio(orm8))
    st['rough'] = float(rough.mean())
    st['metal'] = float(metal.mean())
    st['ao'] = float(ao.mean())
    st['time'] = time.time() - t0
    return name, st


def selftest():
    """Synthetic checks: DirectX normal convention on a dome, and wrap-around continuity."""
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
              'blur': c.blur(c.noise(10, 1), 5.0)}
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
    print('SELFTEST', 'PASS' if ok else 'FAIL')
    return ok


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', help='output directory')
    ap.add_argument('--size', type=int, default=2048, help='texture size (power of two)')
    ap.add_argument('--only', default='', help='comma-separated material names')
    ap.add_argument('--previews', action='store_true', help='write _previews/*.jpg and a contact sheet')
    ap.add_argument('--jobs', type=int, default=min(6, os.cpu_count() or 1), help='parallel processes')
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--selftest', action='store_true')
    args = ap.parse_args(argv)
    if args.selftest:
        return 0 if selftest() else 1
    if not args.out:
        ap.error('--out is required')
    if args.size < 256 or args.size > 4096 or args.size & (args.size - 1):
        ap.error('--size must be a power of two between 256 and 4096')
    names = [n for n, *_ in CATALOG]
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
    results = {}
    if args.jobs > 1 and len(todo) > 1:
        with ProcessPoolExecutor(max_workers=args.jobs) as ex:
            futs = [ex.submit(build_material, n, args.size, args.seed, args.out, args.previews) for n in todo]
            for f in as_completed(futs):
                name, st = f.result()
                results[name] = st
                _report(name, st)
    else:
        for n in todo:
            name, st = build_material(n, args.size, args.seed, args.out, args.previews)
            results[name] = st
            _report(name, st)
    manifest = {'generator': GENERATOR, 'size': args.size,
                'materials': [{'name': n, 'tileCm': t, 'category': cat, 'description': d}
                              for n, t, cat, _, d in CATALOG]}
    with open(os.path.join(args.out, 'manifest.json'), 'w', encoding='utf-8') as fh:
        json.dump(manifest, fh, indent=2)
        fh.write('\n')
    if args.previews:
        sheet = make_contact_sheet(args.out, names)
        if sheet:
            print('contact sheet:', sheet)
    print('done: %d material(s) in %.1fs' % (len(results), time.time() - t0))
    return 0


def _report(name, st):
    print('%-20s %5.1fs  lum p5/50/95 %3.0f/%3.0f/%3.0f  ch %3d-%3d  in25-150 %3.0f%%  sat %.2f  '
          'rough %.2f  metal %.2f  ao %.2f  seam %.2f'
          % (name, st['time'], st['lumP5'], st['lumP50'], st['lumP95'], st['minCh'], st['maxCh'],
             100 * st['inRange25_150'], st['sat'], st['rough'], st['metal'], st['ao'], st['seam']), flush=True)


if __name__ == '__main__':
    sys.exit(main())
