"""Signed distance fields: primitives, booleans (hard and smooth), domain operations and noise.

An SDF is a callable on an (N, 3) array of points (cm, Unreal axes) that returns (N,) distances,
negative inside. SDF objects compose with | (union), & (intersect) and - (subtract), plus the
smooth versions with a blend radius k (cm). Each SDF carries a conservative bounding box that
the mesher uses; displacement and domain ops pad it.

Distances stay exact for primitives and hard booleans (inside the usual limits), and approximate
(a lower bound or a bounded overestimate) after smooth booleans, displacement, twist and bend;
mesher.py only needs the sign and a sensible gradient.
"""
import numpy as np

from .noise import Noise


def _length(v):
    return np.sqrt(np.einsum("...i,...i->...", v, v))


class SDF:
    def __init__(self, fn, bounds):
        self.fn = fn
        lo, hi = bounds
        self.bounds = (np.asarray(lo, np.float64), np.asarray(hi, np.float64))

    def __call__(self, p):
        p = np.asarray(p, np.float64)
        return self.fn(p.reshape(-1, 3)).reshape(p.shape[:-1])

    # --- booleans -------------------------------------------------------------------------

    def __or__(self, other):
        return union(self, other)

    def __and__(self, other):
        return intersect(self, other)

    def __sub__(self, other):
        return subtract(self, other)

    # --- domain ops -----------------------------------------------------------------------

    def translate(self, offset):
        o = np.asarray(offset, np.float64)
        fn = self.fn
        return SDF(lambda p: fn(p - o), (self.bounds[0] + o, self.bounds[1] + o))

    def rotate(self, matrix):
        """Rotate the shape by a 3x3 rotation matrix (e.g. mesh.rotation_matrix)."""
        m = np.asarray(matrix, np.float64)
        fn = self.fn
        lo, hi = self.bounds
        corners = np.array([[x, y, z] for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])])
        rc = corners @ m.T
        return SDF(lambda p: fn(p @ m), (rc.min(0), rc.max(0)))

    def scale(self, factor):
        """Uniform scale keeps distances exact; non-uniform scale is approximate (min factor)."""
        f = np.broadcast_to(np.asarray(factor, np.float64), (3,))
        fn = self.fn
        k = float(f.min())
        lo, hi = self.bounds * 1
        return SDF(lambda p: fn(p / f) * k, (np.minimum(lo * f, hi * f), np.maximum(lo * f, hi * f)))

    def mirror(self, axis, offset=0.0):
        """Mirror across the plane axis = offset (the positive side is kept and reflected)."""
        i = {"x": 0, "y": 1, "z": 2}[axis] if isinstance(axis, str) else int(axis)
        fn = self.fn

        def f(p):
            q = p.copy()
            q[:, i] = offset + np.abs(q[:, i] - offset)
            return fn(q)
        lo, hi = self.bounds[0].copy(), self.bounds[1].copy()
        ext = max(abs(hi[i] - offset), abs(lo[i] - offset))
        lo[i], hi[i] = offset - ext, offset + ext
        return SDF(f, (lo, hi))

    def twist(self, degrees_per_cm, axis="z"):
        """Twist about the Z axis: a slice at height z turns by z x degrees_per_cm."""
        k = np.radians(degrees_per_cm)
        fn = self.fn

        def f(p):
            a = -k * p[:, 2]
            c, s = np.cos(a), np.sin(a)
            q = np.stack([c * p[:, 0] - s * p[:, 1], s * p[:, 0] + c * p[:, 1], p[:, 2]], 1)
            return fn(q) * 0.8
        lo, hi = self.bounds
        r = float(np.max(np.abs(np.concatenate([lo[:2], hi[:2]])))) * 1.42
        return SDF(f, (np.array([-r, -r, lo[2]]), np.array([r, r, hi[2]])))

    def bend(self, degrees_per_cm):
        """Bend in the XZ plane: the shape curls about the Y axis as X grows (cheap bend)."""
        k = np.radians(degrees_per_cm)
        fn = self.fn

        def f(p):
            a = k * p[:, 0]
            c, s = np.cos(a), np.sin(a)
            q = np.stack([c * p[:, 0] - s * p[:, 2], p[:, 1], s * p[:, 0] + c * p[:, 2]], 1)
            return fn(q) * 0.8
        lo, hi = self.bounds
        r = float(np.max(np.abs(np.concatenate([lo, hi])))) * 1.42
        return SDF(f, (np.array([-r, lo[1], -r]), np.array([r, hi[1], r])))

    def displace(self, fn, amplitude):
        """Add fn(points) (in cm, |fn| <= amplitude) to the distance."""
        base = self.fn
        return SDF(lambda p: base(p) + fn(p), (self.bounds[0] - amplitude, self.bounds[1] + amplitude))

    def round(self, radius):
        base = self.fn
        return SDF(lambda p: base(p) - radius, (self.bounds[0] - radius, self.bounds[1] + radius))

    def shell(self, thickness):
        base = self.fn
        return SDF(lambda p: np.abs(base(p)) - thickness / 2.0, (self.bounds[0] - thickness, self.bounds[1] + thickness))

    def warp(self, fn, amplitude):
        """Evaluate at fn(points): a domain warp moving points by at most amplitude cm."""
        base = self.fn
        return SDF(lambda p: base(fn(p)) * 0.85, (self.bounds[0] - amplitude, self.bounds[1] + amplitude))


# --------------------------------------------------------------------------------- primitives

def sphere(radius, center=(0.0, 0.0, 0.0)):
    c = np.asarray(center, np.float64)
    return SDF(lambda p: _length(p - c) - radius, (c - radius, c + radius))


def ellipsoid(radii, center=(0.0, 0.0, 0.0)):
    """Quilez's bound for an ellipsoid (exact on the surface, close nearby)."""
    r = np.asarray(radii, np.float64)
    c = np.asarray(center, np.float64)

    def f(p):
        q = p - c
        k0 = _length(q / r)
        k1 = _length(q / (r * r))
        return k0 * (k0 - 1.0) / np.maximum(k1, 1e-12)
    return SDF(f, (c - r, c + r))


def box(half_extents, center=(0.0, 0.0, 0.0)):
    b = np.asarray(half_extents, np.float64)
    c = np.asarray(center, np.float64)

    def f(p):
        q = np.abs(p - c) - b
        return _length(np.maximum(q, 0.0)) + np.minimum(q.max(axis=1), 0.0)
    return SDF(f, (c - b, c + b))


def round_box(half_extents, radius, center=(0.0, 0.0, 0.0)):
    b = np.asarray(half_extents, np.float64)
    inner = box(b - radius, center)
    return SDF(lambda p: inner.fn(p) - radius, (np.asarray(center) - b, np.asarray(center) + b))


def capsule(a, b, radius):
    a = np.asarray(a, np.float64)
    b = np.asarray(b, np.float64)
    ba = b - a
    denom = float(np.dot(ba, ba)) or 1e-12

    def f(p):
        pa = p - a
        h = np.clip(pa @ ba / denom, 0.0, 1.0)
        return _length(pa - h[:, None] * ba) - radius
    return SDF(f, (np.minimum(a, b) - radius, np.maximum(a, b) + radius))


def round_cone(a, b, r_a, r_b):
    """A capsule whose radius changes from r_a at a to r_b at b (Quilez's round cone): the hull of
    two spheres. Exact distance."""
    a = np.asarray(a, np.float64)
    b = np.asarray(b, np.float64)
    ba = b - a
    l2 = float(np.dot(ba, ba)) or 1e-12
    rr = float(r_a) - float(r_b)
    a2 = l2 - rr * rr
    il2 = 1.0 / l2

    def f(p):
        pa = p - a
        y = pa @ ba
        z = y - l2
        x = pa * l2 - y[:, None] * ba
        x2 = np.einsum("ij,ij->i", x, x)
        y2 = y * y * l2
        z2 = z * z * l2
        k = np.sign(rr) * rr * rr * x2
        out = (np.sqrt(x2 * a2 * il2) + y * rr) * il2 - r_a
        cap_b = np.sign(z) * a2 * z2 > k
        cap_a = np.sign(y) * a2 * y2 < k
        out = np.where(cap_b, np.sqrt(x2 + z2) * il2 - r_b, out)
        out = np.where(cap_a & ~cap_b, np.sqrt(x2 + y2) * il2 - r_a, out)
        return out
    r = max(float(r_a), float(r_b))
    return SDF(f, (np.minimum(a - r_a, b - r_b) - 0.0, np.maximum(a + r_a, b + r_b)))


def cylinder(radius, half_height, center=(0.0, 0.0, 0.0)):
    """Capped cylinder along Z."""
    c = np.asarray(center, np.float64)

    def f(p):
        q = p - c
        d = np.stack([np.hypot(q[:, 0], q[:, 1]) - radius, np.abs(q[:, 2]) - half_height], 1)
        return np.minimum(d.max(axis=1), 0.0) + _length(np.maximum(d, 0.0))
    e = np.array([radius, radius, half_height])
    return SDF(f, (c - e, c + e))


def capped_cone(half_height, r_bottom, r_top, center=(0.0, 0.0, 0.0)):
    """Cone frustum along Z from radius r_bottom at -half_height to r_top at +half_height (Quilez)."""
    c = np.asarray(center, np.float64)
    h = float(half_height)
    r1, r2 = float(r_bottom), float(r_top)
    k1 = np.array([r2, h])
    k2 = np.array([r2 - r1, 2.0 * h])
    k2d = float(np.dot(k2, k2))

    def f(p):
        q = p - c
        qx = np.hypot(q[:, 0], q[:, 1])
        qy = q[:, 2]
        ca = np.stack([qx - np.minimum(qx, np.where(qy < 0.0, r1, r2)), np.abs(qy) - h], 1)
        t = np.clip(((k1[0] - qx) * k2[0] + (k1[1] - qy) * k2[1]) / k2d, 0.0, 1.0)
        cb = np.stack([qx - k1[0] + k2[0] * t, qy - k1[1] + k2[1] * t], 1)
        s = np.where((cb[:, 0] < 0.0) & (ca[:, 1] < 0.0), -1.0, 1.0)
        return s * np.sqrt(np.minimum(np.einsum("ij,ij->i", ca, ca), np.einsum("ij,ij->i", cb, cb)))
    rmax = max(r1, r2)
    e = np.array([rmax, rmax, h])
    return SDF(f, (c - e, c + e))


def torus(major, minor, center=(0.0, 0.0, 0.0)):
    """Torus in the XY plane."""
    c = np.asarray(center, np.float64)

    def f(p):
        q = p - c
        return np.hypot(np.hypot(q[:, 0], q[:, 1]) - major, q[:, 2]) - minor
    e = np.array([major + minor, major + minor, minor])
    return SDF(f, (c - e, c + e))


def superellipsoid(radii, e1=0.5, e2=0.5, center=(0.0, 0.0, 0.0)):
    """Barr's superellipsoid: e1 shapes the vertical (Z) profile, e2 the horizontal one; 1 is an
    ellipsoid, small values give boxy shapes, 2 diamonds. The distance is the radial distance
    along the ray from the centre (exact for a sphere, a fair estimate elsewhere)."""
    r = np.asarray(radii, np.float64)
    c = np.asarray(center, np.float64)

    def f(p):
        q = np.abs(p - c) / r
        q = np.maximum(q, 1e-12)
        xy = (q[:, 0] ** (2.0 / e2) + q[:, 1] ** (2.0 / e2)) ** (e2 / e1)
        g = (xy + q[:, 2] ** (2.0 / e1)) ** (e1 / 2.0)
        radial = _length(p - c)
        return radial * (g - 1.0) / np.maximum(g, 1e-9) * 0.9
    return SDF(f, (c - r, c + r))


def plane(normal, offset=0.0, extent=1e5):
    """Half-space n . p <= offset (inside). Use it inside an intersection."""
    n = np.asarray(normal, np.float64)
    n = n / np.linalg.norm(n)
    return SDF(lambda p: p @ n - offset, (np.full(3, -extent), np.full(3, extent)))


# ----------------------------------------------------------------------------------- booleans

def _smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0.0, 1.0)
    return b + (a - b) * h - k * h * (1.0 - h)


def _smax(a, b, k):
    return -_smin(-a, -b, k)


def union(*shapes, k=0.0):
    fns = [s.fn for s in shapes]

    def f(p):
        d = fns[0](p)
        for g in fns[1:]:
            d = np.minimum(d, g(p)) if k <= 0 else _smin(d, g(p), k)
        return d
    lo = np.min([s.bounds[0] for s in shapes], axis=0) - k
    hi = np.max([s.bounds[1] for s in shapes], axis=0) + k
    return SDF(f, (lo, hi))


def intersect(*shapes, k=0.0):
    fns = [s.fn for s in shapes]

    def f(p):
        d = fns[0](p)
        for g in fns[1:]:
            d = np.maximum(d, g(p)) if k <= 0 else _smax(d, g(p), k)
        return d
    lo = np.max([s.bounds[0] for s in shapes], axis=0)
    hi = np.min([s.bounds[1] for s in shapes], axis=0)
    return SDF(f, (lo, hi))


def subtract(a, b, k=0.0):
    fa, fb = a.fn, b.fn
    if k <= 0:
        return SDF(lambda p: np.maximum(fa(p), -fb(p)), a.bounds)
    return SDF(lambda p: _smax(fa(p), -fb(p), k), a.bounds)


def smooth_union(*shapes, k=1.0):
    return union(*shapes, k=k)


def smooth_intersect(*shapes, k=1.0):
    return intersect(*shapes, k=k)


def smooth_subtract(a, b, k=1.0):
    return subtract(a, b, k=k)


# ------------------------------------------------------------------------------- displacement

def fbm_displacement(seed, amplitude, wavelength, octaves=5, gain=0.5):
    """fBm displacement in cm (feature size `wavelength` cm)."""
    noise = Noise(seed)
    return lambda p: amplitude * noise.fbm3(p, 1.0 / wavelength, octaves, 2.0, gain)


def ridged_displacement(seed, amplitude, wavelength, octaves=4, gain=0.5, sharpness=2.0):
    """Ridged displacement in cm: sharp crests pushed outward (negative distance = outward)."""
    noise = Noise(seed)
    return lambda p: -amplitude * (noise.ridged3(p, 1.0 / wavelength, octaves, 2.0, gain, 1.0, sharpness) - 0.5)


def displace_fbm(shape, seed, amplitude, wavelength, octaves=5, gain=0.5):
    return shape.displace(fbm_displacement(seed, amplitude, wavelength, octaves, gain), amplitude)


def displace_ridged(shape, seed, amplitude, wavelength, octaves=4, gain=0.5):
    return shape.displace(ridged_displacement(seed, amplitude, wavelength, octaves, gain), amplitude)


# ---------------------------------------------------------------------------- grid & sampling

def evaluate_grid(shape, origin, voxel, dims, chunk=2_000_000):
    """Dense evaluation on a regular lattice: values[i, j, k] = shape(origin + (i, j, k) * voxel).
    Evaluated in z-slabs of about `chunk` points to keep memory flat. float32 result."""
    nx, ny, nz = dims
    out = np.empty((nx, ny, nz), np.float32)
    xs = origin[0] + np.arange(nx) * voxel
    ys = origin[1] + np.arange(ny) * voxel
    slab = max(1, chunk // (nx * ny))
    gx, gy = np.meshgrid(xs, ys, indexing="ij")
    for k0 in range(0, nz, slab):
        k1 = min(nz, k0 + slab)
        zs = origin[2] + np.arange(k0, k1) * voxel
        pts = np.empty((nx, ny, k1 - k0, 3))
        pts[..., 0] = gx[..., None]
        pts[..., 1] = gy[..., None]
        pts[..., 2] = zs[None, None, :]
        out[:, :, k0:k1] = shape.fn(pts.reshape(-1, 3)).reshape(nx, ny, k1 - k0)
    return out


def evaluate_narrow_band(shape, origin, voxel, dims, block=8, sub_block=2, lipschitz=1.6, chunk=2_000_000):
    """Evaluate only near the surface, in two levels. Blocks of block^3 cells whose centre is
    farther from the surface than their half-diagonal (times lipschitz, a safety factor for
    displaced fields) are filled with a constant of the right sign; the surviving blocks are
    split into sub_block^3 sub-blocks and tested the same way; only the lattice points of the
    surviving sub-blocks are evaluated (once each). Same values as evaluate_grid near the
    surface. Returns (values float32, fraction of the lattice evaluated)."""
    dims_arr = np.array(dims)
    far1 = 4.0 * block * voxel

    def centres_of(corners, size):
        return origin + (corners + size / 2.0) * voxel

    def evaluate(points):
        return np.concatenate([shape.fn(points[i:i + chunk]) for i in range(0, len(points), chunk)]) if len(points) else np.zeros(0)

    nb = [int(np.ceil((n - 1) / block)) for n in dims]
    grid = np.stack(np.meshgrid(*[np.arange(n) for n in nb], indexing="ij"), -1).reshape(-1, 3) * block
    d1 = evaluate(centres_of(grid, block))
    active1 = np.abs(d1) <= 0.5 * np.sqrt(3.0) * block * voxel * lipschitz + voxel
    sign1 = np.where(d1 >= 0, far1, -far1).reshape(nb).astype(np.float32)
    rep = np.repeat(np.repeat(np.repeat(sign1, block, 0), block, 1), block, 2)
    rep = np.pad(rep, [(0, max(0, n - r)) for n, r in zip(dims, rep.shape)], mode="edge")
    out = np.ascontiguousarray(rep[:dims[0], :dims[1], :dims[2]])
    flat_out = out.reshape(-1)
    if not active1.any():
        return out, 0.0
    # Level 2: sub-blocks of the active blocks.
    per = block // sub_block
    sub = np.stack(np.meshgrid(np.arange(per), np.arange(per), np.arange(per), indexing="ij"), -1).reshape(-1, 3) * sub_block
    corners2 = (grid[active1][:, None, :] + sub[None, :, :]).reshape(-1, 3)
    corners2 = corners2[(corners2 < dims_arr - 1).all(axis=1)]
    d2 = evaluate(centres_of(corners2, sub_block))
    active2 = np.abs(d2) <= 0.5 * np.sqrt(3.0) * sub_block * voxel * lipschitz + voxel
    # Inactive sub-blocks take their centre's sign (overriding the block's) on their whole closed
    # cell: far from the surface, every lattice point of it has that sign. Active sub-blocks are
    # evaluated afterwards and overwrite the lattice points they share.
    far2 = 4.0 * sub_block * voxel
    local2 = np.stack(np.meshgrid(*[np.arange(sub_block + 1)] * 3, indexing="ij"), -1).reshape(-1, 3)
    inactive = ~active2
    if inactive.any():
        idx = (corners2[inactive][:, None, :] + local2[None, :, :]).reshape(-1, 3)
        vals = np.repeat(np.where(d2[inactive] >= 0, far2, -far2).astype(np.float32), len(local2))
        ok = (idx < dims_arr).all(axis=1)
        flat_out[np.ravel_multi_index(idx[ok].T, dims)] = vals[ok]
    local = np.stack(np.meshgrid(*[np.arange(sub_block + 1)] * 3, indexing="ij"), -1).reshape(-1, 3)
    ids = []
    act = corners2[active2]
    step = max(1, chunk // len(local))
    for b0 in range(0, len(act), step):
        idx = np.minimum((act[b0:b0 + step][:, None, :] + local[None, :, :]).reshape(-1, 3), dims_arr - 1)
        ids.append(np.ravel_multi_index(idx.T, dims))
    flat = np.unique(np.concatenate(ids)) if ids else np.zeros(0, np.int64)
    for f0 in range(0, len(flat), chunk):
        part = flat[f0:f0 + chunk]
        idx = np.stack(np.unravel_index(part, dims), 1)
        flat_out[part] = shape.fn(origin + idx * voxel).astype(np.float32)
    return out, len(flat) / float(np.prod(dims))


def baked(fn, lo, hi, cells=24, components=3, order=3):
    """Sample a smooth vector field fn(points) -> (N, components) on a cells^3 lattice over
    [lo, hi] once and return an interpolator (order 3: tricubic spline, order 1: trilinear,
    several times faster). For low-frequency fields (domain warps, large-scale bending) this
    costs a fraction of evaluating noise per point."""
    from scipy import ndimage
    lo = np.asarray(lo, np.float64)
    hi = np.asarray(hi, np.float64)
    axes = [np.linspace(lo[k], hi[k], cells) for k in range(3)]
    pts = np.stack(np.meshgrid(*axes, indexing="ij"), -1).reshape(-1, 3)
    values = np.asarray(fn(pts)).reshape(cells, cells, cells, components)
    coeffs = [ndimage.spline_filter(values[..., c], order=order, mode="nearest") if order > 1 else values[..., c]
              for c in range(components)]
    step = (hi - lo) / (cells - 1)

    def interpolate(p):
        q = ((np.asarray(p, np.float64) - lo) / step).T
        return np.stack([ndimage.map_coordinates(c, q, order=order, mode="nearest", prefilter=False) for c in coeffs], axis=1)
    return interpolate


_TETRA = np.array([[1.0, -1.0, -1.0], [-1.0, -1.0, 1.0], [-1.0, 1.0, -1.0], [1.0, 1.0, 1.0]])


def gradient(shape, points, h):
    """Gradient of the field at points (N, 3) from four tetrahedral samples (Quilez): the same
    accuracy as central differences for two thirds of the evaluations."""
    p = np.asarray(points, np.float64)
    g = np.zeros_like(p)
    for k in _TETRA:
        g += k[None, :] * shape.fn(p + k * h)[:, None]
    return g / (4.0 * h)


def ambient_occlusion(shape, points, normals, distance, steps=5, strength=1.0):
    """Vertex AO from field samples along the normal (Quilez): open space keeps the field at the
    sample distance; nearby geometry pulls it down. Returns [0, 1] (1 = open)."""
    occlusion = np.zeros(len(points))
    total = 0.0
    for i in range(1, steps + 1):
        h = distance * i / steps
        d = shape.fn(points + normals * h)
        w = 1.0 / i
        occlusion += w * np.clip((h - d) / h, 0.0, 1.0)
        total += w
    return np.clip(1.0 - strength * occlusion / total, 0.0, 1.0)


def convexity(shape, points, h):
    """Laplacian of the field at scale h (about twice the mean curvature, 1/cm): > 0 on convex
    edges and ridges, < 0 in creases and cavities."""
    p = np.asarray(points, np.float64)
    center = shape.fn(p)
    total = np.zeros(len(p))
    for axis in range(3):
        e = np.zeros(3)
        e[axis] = h
        total += shape.fn(p + e) + shape.fn(p - e)
    return (total - 6.0 * center) / (h * h)
