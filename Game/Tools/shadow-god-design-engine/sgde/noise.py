"""Seeded, vectorised gradient noise (2D and 3D Perlin) with fBm, ridged multifractal and domain warp.

Every function takes coordinate arrays of any shape and returns an array of the same shape.
Values of a single octave lie roughly in [-1, 1]. Seeds give independent permutation tables,
so a generator can draw several unrelated fields from one spec seed.
"""
import numpy as np

_GRAD3 = np.array([
    [1, 1, 0], [-1, 1, 0], [1, -1, 0], [-1, -1, 0],
    [1, 0, 1], [-1, 0, 1], [1, 0, -1], [-1, 0, -1],
    [0, 1, 1], [0, -1, 1], [0, 1, -1], [0, -1, -1],
    [1, 1, 0], [-1, 1, 0], [0, -1, 1], [0, -1, -1],
], np.float64)
_GRAD3F = _GRAD3.astype(np.float32)
# Gradient components tiled over every possible hash value (0..511), so no masking is needed.
_GX, _GY, _GZ = (np.ascontiguousarray(np.tile(_GRAD3F[:, k], 32)) for k in range(3))
_ANGLES = np.linspace(0.0, 2.0 * np.pi, 16, endpoint=False)
_GRAD2 = np.stack([np.cos(_ANGLES), np.sin(_ANGLES)], axis=1)


def _fade(t):
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0)


class Noise:
    """Perlin gradient noise with its own permutation table."""

    def __init__(self, seed=0):
        rng = np.random.default_rng(np.random.SeedSequence([int(seed) & 0xFFFFFFFF, 0x5DE]))
        perm = rng.permutation(256)
        self.perm = np.concatenate([perm, perm]).astype(np.int64)
        # A random rotation per instance hides the lattice's axis alignment in fBm sums.
        q, _ = np.linalg.qr(rng.normal(size=(3, 3)))
        self.rotation = q
        angle = rng.random() * 2.0 * np.pi
        self.rotation2 = np.array([[np.cos(angle), -np.sin(angle)], [np.sin(angle), np.cos(angle)]])
        self.offset = rng.random(3) * 256.0

    def noise3(self, x, y, z):
        x = np.asarray(x, np.float64)
        y = np.asarray(y, np.float64)
        z = np.asarray(z, np.float64)
        shape = np.broadcast(x, y, z).shape
        x, y, z = (np.broadcast_to(a, shape).reshape(-1) for a in (x, y, z))
        xi = np.floor(x)
        yi = np.floor(y)
        zi = np.floor(z)
        xf = (x - xi).astype(np.float32)
        yf = (y - yi).astype(np.float32)
        zf = (z - zi).astype(np.float32)
        xi = xi.astype(np.int64) & 255
        yi = yi.astype(np.int64) & 255
        zi = zi.astype(np.int64) & 255
        u, v, w = _fade(xf), _fade(yf), _fade(zf)
        p = self.perm
        a = p[xi] + yi
        b = p[xi + 1] + yi
        aa, ab = p[a] + zi, p[a + 1] + zi
        ba, bb = p[b] + zi, p[b + 1] + zi
        xm, ym, zm = xf - 1.0, yf - 1.0, zf - 1.0

        def grad(h, dx, dy, dz):
            return _GX.take(h) * dx + _GY.take(h) * dy + _GZ.take(h) * dz

        n000 = grad(p[aa], xf, yf, zf)
        n100 = grad(p[ba], xm, yf, zf)
        n010 = grad(p[ab], xf, ym, zf)
        n110 = grad(p[bb], xm, ym, zf)
        n001 = grad(p[aa + 1], xf, yf, zm)
        n101 = grad(p[ba + 1], xm, yf, zm)
        n011 = grad(p[ab + 1], xf, ym, zm)
        n111 = grad(p[bb + 1], xm, ym, zm)
        x1 = n000 + u * (n100 - n000)
        x2 = n010 + u * (n110 - n010)
        x3 = n001 + u * (n101 - n001)
        x4 = n011 + u * (n111 - n011)
        y1 = x1 + v * (x2 - x1)
        y2 = x3 + v * (x4 - x3)
        return (y1 + w * (y2 - y1)).astype(np.float64).reshape(shape)

    def noise2(self, x, y):
        x = np.asarray(x, np.float64)
        y = np.asarray(y, np.float64)
        shape = np.broadcast(x, y).shape
        x, y = (np.broadcast_to(a, shape).reshape(-1) for a in (x, y))
        xi = np.floor(x)
        yi = np.floor(y)
        xf, yf = x - xi, y - yi
        xi = xi.astype(np.int64) & 255
        yi = yi.astype(np.int64) & 255
        u, v = _fade(xf), _fade(yf)
        p = self.perm

        def grad(h, dx, dy):
            g = _GRAD2[h & 15]
            return g[:, 0] * dx + g[:, 1] * dy

        aa = p[p[xi] + yi]
        ab = p[p[xi] + yi + 1]
        ba = p[p[xi + 1] + yi]
        bb = p[p[xi + 1] + yi + 1]
        n00 = grad(aa, xf, yf)
        n10 = grad(ba, xf - 1, yf)
        n01 = grad(ab, xf, yf - 1)
        n11 = grad(bb, xf - 1, yf - 1)
        nx0 = n00 + u * (n10 - n00)
        nx1 = n01 + u * (n11 - n01)
        return ((nx0 + v * (nx1 - nx0)) * 1.4142).reshape(shape)

    # --- fractal sums ------------------------------------------------------------------------

    def _rot3(self, x, y, z):
        r = self.rotation
        return (r[0, 0] * x + r[0, 1] * y + r[0, 2] * z + self.offset[0],
                r[1, 0] * x + r[1, 1] * y + r[1, 2] * z + self.offset[1],
                r[2, 0] * x + r[2, 1] * y + r[2, 2] * z + self.offset[2])

    def _rot2(self, x, y):
        r = self.rotation2
        return r[0, 0] * x + r[0, 1] * y + self.offset[0], r[1, 0] * x + r[1, 1] * y + self.offset[1]

    def fbm3(self, p, frequency=1.0, octaves=5, lacunarity=2.0, gain=0.5):
        """fBm at points p (..., 3); about [-1, 1]."""
        p = np.asarray(p, np.float64)
        x, y, z = self._rot3(p[..., 0] * frequency, p[..., 1] * frequency, p[..., 2] * frequency)
        total = np.zeros(x.shape)
        amplitude, norm = 1.0, 0.0
        for octave in range(octaves):
            total += amplitude * self.noise3(x, y, z)
            norm += amplitude
            amplitude *= gain
            x, y, z = x * lacunarity + 17.3, y * lacunarity + 5.1, z * lacunarity + 9.7
        return total / norm

    def ridged3(self, p, frequency=1.0, octaves=5, lacunarity=2.0, gain=0.5, offset=1.0, sharpness=2.0):
        """Ridged multifractal (Musgrave) in [0, 1]: sharp crests where the noise crosses zero."""
        p = np.asarray(p, np.float64)
        x, y, z = self._rot3(p[..., 0] * frequency, p[..., 1] * frequency, p[..., 2] * frequency)
        total = np.zeros(x.shape)
        weight = np.ones(x.shape)
        amplitude, norm = 1.0, 0.0
        for octave in range(octaves):
            signal = (offset - np.abs(self.noise3(x, y, z))) ** sharpness
            signal = signal * weight
            weight = np.clip(signal * 2.0, 0.0, 1.0)
            total += signal * amplitude
            norm += amplitude
            amplitude *= gain
            x, y, z = x * lacunarity + 17.3, y * lacunarity + 5.1, z * lacunarity + 9.7
        return total / norm

    def fbm2(self, x, y, frequency=1.0, octaves=6, lacunarity=2.0, gain=0.5):
        x, y = self._rot2(np.asarray(x, np.float64) * frequency, np.asarray(y, np.float64) * frequency)
        total = np.zeros(np.broadcast(x, y).shape)
        amplitude, norm = 1.0, 0.0
        for octave in range(octaves):
            total += amplitude * self.noise2(x, y)
            norm += amplitude
            amplitude *= gain
            x, y = x * lacunarity + 31.7, y * lacunarity + 11.3
        return total / norm

    def ridged2(self, x, y, frequency=1.0, octaves=6, lacunarity=2.0, gain=0.5, offset=1.0, sharpness=2.0):
        """2D ridged multifractal in [0, 1]."""
        x, y = self._rot2(np.asarray(x, np.float64) * frequency, np.asarray(y, np.float64) * frequency)
        shape = np.broadcast(x, y).shape
        total = np.zeros(shape)
        weight = np.ones(shape)
        amplitude, norm = 1.0, 0.0
        for octave in range(octaves):
            signal = (offset - np.abs(self.noise2(x, y))) ** sharpness
            signal = signal * weight
            weight = np.clip(signal * 2.0, 0.0, 1.0)
            total += signal * amplitude
            norm += amplitude
            amplitude *= gain
            x, y = x * lacunarity + 31.7, y * lacunarity + 11.3
        return total / norm

    def warp2(self, x, y, strength, frequency=1.0, octaves=4):
        """Domain warp: (x, y) displaced by two fBm fields (strength in the same units as x, y)."""
        dx = self.fbm2(x + 113.0 / frequency, y - 71.0 / frequency, frequency, octaves)
        dy = self.fbm2(x - 37.0 / frequency, y + 191.0 / frequency, frequency, octaves)
        return x + strength * dx, y + strength * dy

    def warp3(self, p, strength, frequency=1.0, octaves=3):
        p = np.asarray(p, np.float64)
        d = np.stack([self.fbm3(p + np.array([31.0, 0, 0]) / frequency, frequency, octaves),
                      self.fbm3(p + np.array([0, 47.0, 0]) / frequency, frequency, octaves),
                      self.fbm3(p + np.array([0, 0, 59.0]) / frequency, frequency, octaves)], axis=-1)
        return p + strength * d
