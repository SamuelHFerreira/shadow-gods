"""Indexed triangle mesh: the kernel every SGDE generator builds on.

Conventions (see README.md, "Coordinates and units"):
- Positions in centimetres, Unreal axes: X forward, Y right, Z up.
- Winding: a triangle (a, b, c) faces the direction of (b - a) x (c - a), computed on the raw
  Unreal coordinates (the "right-hand rule on Unreal's numbers"). Unreal itself, being
  left-handed, computes face normals as (c - a) x (b - a); gltf.py reverses every triangle when it
  converts to glTF's right-handed Y-up frame, so faces built here come out front-facing in Unreal.
  Every generator and every test relies on this rule: outward normal = (b - a) x (c - a).
- UV0 in centimetres (materials scale them, e.g. UVScale = 1 / tileCm).
- Vertex colour RGBA in [0, 1]: R = ambient occlusion (1 = open), G = edge wear / convexity
  (0 = none), B and A free per kind (documented by each generator).
- One material slot per triangle: face_slots indexes slot_names (blueprint material families).
"""
import math

import numpy as np
from scipy.spatial import cKDTree

DEFAULT_COLOR = (1.0, 0.0, 0.0, 0.0)
DEFAULT_SLOT = "Default"


def _normalize(v, eps=1e-20):
    length = np.sqrt(np.einsum("ij,ij->i", v, v))
    return v / np.maximum(length, eps)[:, None], length


def smoothstep(e0, e1, x):
    t = np.clip((np.asarray(x, np.float64) - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def rotation_matrix(axis, degrees):
    """3x3 rotation about an axis ('x', 'y', 'z' or a vector) by degrees, right-hand rule on Unreal's numbers."""
    if isinstance(axis, str):
        axis = {"x": (1, 0, 0), "y": (0, 1, 0), "z": (0, 0, 1)}[axis.lower()]
    a = np.asarray(axis, np.float64)
    a = a / np.linalg.norm(a)
    t = math.radians(degrees)
    c, s = math.cos(t), math.sin(t)
    x, y, z = a
    return np.array([
        [c + x * x * (1 - c), x * y * (1 - c) - z * s, x * z * (1 - c) + y * s],
        [y * x * (1 - c) + z * s, c + y * y * (1 - c), y * z * (1 - c) - x * s],
        [z * x * (1 - c) - y * s, z * y * (1 - c) + x * s, c + z * z * (1 - c)],
    ])


def compose(translate=(0, 0, 0), rotate=None, scale=1.0):
    """4x4 matrix: scale, then rotate (a 3x3 matrix or a list of (axis, degrees)), then translate."""
    m = np.eye(4)
    s = np.diag(np.broadcast_to(np.asarray(scale, np.float64), (3,)))
    r = np.eye(3)
    if rotate is not None:
        if isinstance(rotate, np.ndarray) and rotate.shape == (3, 3):
            r = rotate
        else:
            for axis, degrees in rotate:
                r = rotation_matrix(axis, degrees) @ r
    m[:3, :3] = r @ s
    m[:3, 3] = translate
    return m


class Mesh:
    """Indexed triangles with per-vertex normal, UV0 (cm) and RGBA colour, and a slot per face."""

    def __init__(self, positions, faces, normals=None, uvs=None, colors=None, face_slots=None,
                 slot_names=None, slot=None):
        self.positions = np.ascontiguousarray(np.asarray(positions, np.float64).reshape(-1, 3))
        self.faces = np.ascontiguousarray(np.asarray(faces, np.int64).reshape(-1, 3))
        n = len(self.positions)
        self.normals = np.zeros((n, 3)) if normals is None else np.asarray(normals, np.float64).reshape(n, 3).copy()
        self.uvs = np.zeros((n, 2)) if uvs is None else np.asarray(uvs, np.float64).reshape(n, 2).copy()
        if colors is None:
            self.colors = np.tile(np.asarray(DEFAULT_COLOR, np.float64), (n, 1))
        else:
            self.colors = np.asarray(colors, np.float64).reshape(n, 4).copy()
        if slot_names is None:
            slot_names = [slot or DEFAULT_SLOT]
        self.slot_names = list(slot_names)
        if face_slots is None:
            self.face_slots = np.zeros(len(self.faces), np.int32)
        else:
            self.face_slots = np.asarray(face_slots, np.int32).reshape(-1).copy()

    # --- basics ---------------------------------------------------------------------------

    @classmethod
    def empty(cls, slot=DEFAULT_SLOT):
        return cls(np.zeros((0, 3)), np.zeros((0, 3), np.int64), slot=slot)

    @property
    def n_vertices(self):
        return len(self.positions)

    @property
    def n_faces(self):
        return len(self.faces)

    def copy(self):
        return Mesh(self.positions, self.faces, self.normals, self.uvs, self.colors, self.face_slots, self.slot_names)

    def set_slot(self, name):
        """Put every face in one slot."""
        self.slot_names = [name]
        self.face_slots = np.zeros(len(self.faces), np.int32)
        return self

    def rename_slot(self, old, new):
        self.slot_names = [new if s == old else s for s in self.slot_names]
        return self._dedupe_slots()

    def _dedupe_slots(self):
        unique = []
        remap = np.zeros(len(self.slot_names), np.int32)
        for i, name in enumerate(self.slot_names):
            if name not in unique:
                unique.append(name)
            remap[i] = unique.index(name)
        if len(unique) != len(self.slot_names):
            self.face_slots = remap[self.face_slots] if len(self.face_slots) else self.face_slots
            self.slot_names = unique
        return self

    def face_normals(self):
        """Unit face normals ((b - a) x (c - a)) and face areas."""
        p = self.positions
        f = self.faces
        cross = np.cross(p[f[:, 1]] - p[f[:, 0]], p[f[:, 2]] - p[f[:, 0]])
        normals, length = _normalize(cross)
        return normals, 0.5 * length

    def area(self):
        return float(self.face_normals()[1].sum())

    def volume(self):
        """Signed volume (positive for a closed mesh whose faces point outward)."""
        p = self.positions
        f = self.faces
        a, b, c = p[f[:, 0]], p[f[:, 1]], p[f[:, 2]]
        return float(np.einsum("ij,ij->i", a, np.cross(b, c)).sum() / 6.0)

    def bounds(self):
        if not len(self.positions):
            return np.zeros(3), np.zeros(3)
        return self.positions.min(axis=0), self.positions.max(axis=0)

    # --- transforms -----------------------------------------------------------------------

    def transform(self, matrix):
        """Apply a 4x4 (or 3x3) matrix. Normals use the inverse transpose; a mirroring matrix
        (negative determinant) also reverses the winding so faces keep pointing outward."""
        m = np.asarray(matrix, np.float64)
        if m.shape == (3, 3):
            m4 = np.eye(4)
            m4[:3, :3] = m
            m = m4
        linear = m[:3, :3]
        self.positions = self.positions @ linear.T + m[:3, 3]
        if len(self.normals):
            normal_matrix = np.linalg.inv(linear).T
            n = self.normals @ normal_matrix.T
            self.normals = _normalize(n)[0]
        if np.linalg.det(linear) < 0:
            self.faces = self.faces[:, ::-1].copy()
        return self

    def translate(self, offset):
        self.positions = self.positions + np.asarray(offset, np.float64)
        return self

    def scale(self, factor):
        return self.transform(np.diag(np.broadcast_to(np.asarray(factor, np.float64), (3,))))

    def rotate(self, axis, degrees):
        return self.transform(rotation_matrix(axis, degrees))

    def mirror(self, axis):
        """Mirror across the plane through the origin normal to axis ('x', 'y' or 'z'); the winding is fixed."""
        index = {"x": 0, "y": 1, "z": 2}[axis.lower()] if isinstance(axis, str) else int(axis)
        d = np.ones(3)
        d[index] = -1.0
        return self.transform(np.diag(d))

    def flip(self):
        """Reverse every face and normal."""
        self.faces = self.faces[:, ::-1].copy()
        self.normals = -self.normals
        return self

    # --- topology -------------------------------------------------------------------------

    def position_ids(self, tolerance=1e-3):
        """An id per vertex shared by all vertices at the same position (within tolerance cm)."""
        if not len(self.positions):
            return np.zeros(0, np.int64), 0
        q = np.round(self.positions / tolerance).astype(np.int64)
        _, inverse = np.unique(q, axis=0, return_inverse=True)
        inverse = inverse.reshape(-1)
        return inverse, int(inverse.max()) + 1

    def weld(self, tolerance=1e-3, attributes=True):
        """Merge vertices at the same position. With attributes=True only vertices whose normal, UV
        and colour also match are merged (seams and hard edges survive); otherwise the first
        vertex's attributes win. Faces that collapse are removed."""
        if not len(self.positions):
            return self
        key = [np.round(self.positions / tolerance).astype(np.int64)]
        if attributes:
            key.append(np.round(self.normals * 1e4).astype(np.int64))
            key.append(np.round(self.uvs * 1e3).astype(np.int64))
            key.append(np.round(self.colors * 1e4).astype(np.int64))
        key = np.concatenate(key, axis=1)
        _, first, inverse = np.unique(key, axis=0, return_index=True, return_inverse=True)
        inverse = inverse.reshape(-1)
        self.positions = self.positions[first]
        self.normals = self.normals[first]
        self.uvs = self.uvs[first]
        self.colors = self.colors[first]
        self.faces = inverse[self.faces]
        return self.remove_degenerate(0.0)

    def remove_degenerate(self, min_area=1e-8):
        """Drop faces with repeated indices or an area at or below min_area (cm^2)."""
        f = self.faces
        keep = (f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 0] != f[:, 2])
        if min_area > 0 and len(f):
            keep &= self.face_normals()[1] > min_area
        if not keep.all():
            self.faces = f[keep]
            self.face_slots = self.face_slots[keep]
        return self

    def remove_unused(self):
        used = np.zeros(len(self.positions), bool)
        used[self.faces.reshape(-1)] = True
        if used.all():
            return self
        remap = np.cumsum(used) - 1
        self.positions = self.positions[used]
        self.normals = self.normals[used]
        self.uvs = self.uvs[used]
        self.colors = self.colors[used]
        self.faces = remap[self.faces]
        return self

    def subset(self, face_mask):
        """A new mesh with only the selected faces (unused vertices dropped)."""
        sub = Mesh(self.positions, self.faces[face_mask], self.normals, self.uvs, self.colors,
                   self.face_slots[face_mask], self.slot_names)
        return sub.remove_unused()

    def slot_meshes(self):
        """(slot name, mesh) for every slot that has faces, in slot order."""
        out = []
        for index, name in enumerate(self.slot_names):
            mask = self.face_slots == index
            if mask.any():
                out.append((name, self.subset(mask)))
        return out

    def edge_report(self, tolerance=1e-3):
        """Counts over position-welded directed edges: boundary edges (no opposite), duplicated
        directed edges (inconsistent winding or non-manifold) and total edges."""
        pid, _ = self.position_ids(tolerance)
        f = pid[self.faces]
        a = f.reshape(-1)
        b = f[:, [1, 2, 0]].reshape(-1)
        valid = a != b
        a, b = a[valid], b[valid]
        n = int(max(a.max(), b.max())) + 1 if len(a) else 1
        directed = a * n + b
        unique_directed, counts = np.unique(directed, return_counts=True)
        duplicated = int((counts > 1).sum())
        reverse = b * n + a
        has_opposite = np.isin(reverse, unique_directed)
        boundary = int((~has_opposite).sum())
        return {"edges": int(len(a)), "boundary": boundary, "duplicated": duplicated}

    def is_watertight(self, tolerance=1e-3):
        report = self.edge_report(tolerance)
        return report["boundary"] == 0 and report["duplicated"] == 0

    # --- normals --------------------------------------------------------------------------

    def compute_normals(self, crease_deg=180.0, tolerance=1e-3, chunk=4_000_000):
        """Angle-weighted smooth normals. Faces meeting at more than crease_deg get a hard edge
        (their shared vertices are split). Vertices at the same position (UV seams) share
        normals unless the crease separates them. Returns self."""
        if not len(self.faces):
            return self
        p = self.positions
        f = self.faces
        fn, _ = self.face_normals()
        # Corner angles as weights.
        e01 = p[f[:, 1]] - p[f[:, 0]]
        e02 = p[f[:, 2]] - p[f[:, 0]]
        e12 = p[f[:, 2]] - p[f[:, 1]]

        def angle(u, v):
            un = _normalize(u)[0]
            vn = _normalize(v)[0]
            return np.arccos(np.clip(np.einsum("ij,ij->i", un, vn), -1.0, 1.0))

        weights = np.stack([angle(e01, e02), angle(-e01, e12), angle(-e02, -e12)], axis=1).reshape(-1)
        corner_face = np.repeat(np.arange(len(f)), 3)
        corner_vertex = f.reshape(-1)
        pid, npid = self.position_ids(tolerance)
        corner_pid = pid[corner_vertex]
        weighted = fn[corner_face] * weights[:, None]

        if crease_deg >= 180.0:
            acc = np.stack([np.bincount(corner_pid, weights=weighted[:, k], minlength=npid) for k in range(3)], axis=1)
            corner_normals = _normalize(acc[corner_pid])[0]
        else:
            cos_t = math.cos(math.radians(crease_deg))
            order = np.argsort(corner_pid, kind="stable")
            sorted_pid = corner_pid[order]
            starts = np.searchsorted(sorted_pid, np.arange(npid))
            sizes = np.bincount(sorted_pid, minlength=npid)
            acc = np.zeros((len(order), 3))
            # For every corner (in sorted order), pair it with every corner of its position group.
            corner_sizes = sizes[sorted_pid]
            pos = 0
            n_sorted = len(order)
            while pos < n_sorted:
                csum = np.cumsum(corner_sizes[pos:])
                end = pos + int(np.searchsorted(csum, chunk, side="right"))
                end = max(end, pos + 1)
                end = min(end, n_sorted)
                idx = np.arange(pos, end)
                reps = corner_sizes[idx]
                a_sorted = np.repeat(idx, reps)
                group_start = starts[sorted_pid[idx]]
                offsets = np.arange(reps.sum()) - np.repeat(np.cumsum(reps) - reps, reps)
                b_sorted = np.repeat(group_start, reps) + offsets
                a_corner = order[a_sorted]
                b_corner = order[b_sorted]
                dots = np.einsum("ij,ij->i", fn[corner_face[a_corner]], fn[corner_face[b_corner]])
                keep = dots >= cos_t
                local = a_sorted[keep] - pos
                for k in range(3):
                    acc[pos:end, k] += np.bincount(local, weights=weighted[b_corner[keep], k], minlength=end - pos)
                pos = end
            corner_normals = np.zeros((len(order), 3))
            corner_normals[order] = _normalize(acc)[0]

        # Split vertices by (original vertex, normal).
        nq = np.round(corner_normals * 2e4).astype(np.int64)
        key = np.concatenate([corner_vertex[:, None], nq], axis=1)
        _, first, inverse = np.unique(key, axis=0, return_index=True, return_inverse=True)
        inverse = inverse.reshape(-1)
        source = corner_vertex[first]
        self.positions = self.positions[source]
        self.uvs = self.uvs[source]
        self.colors = self.colors[source]
        self.normals = corner_normals[first]
        self.faces = inverse.reshape(-1, 3)
        return self

    # --- UVs ------------------------------------------------------------------------------

    def box_uvs(self, scale=1.0, origin=(0.0, 0.0, 0.0)):
        """Local box projection in centimetres (times scale): every face projects along the axis
        its normal is closest to, vertices are split where the projection changes. V follows
        +Z on the side faces, so textures stand upright."""
        if not len(self.faces):
            return self
        fn, _ = self.face_normals()
        axis = np.argmax(np.abs(fn), axis=1)
        sign = np.sign(fn[np.arange(len(fn)), axis])
        sign[sign == 0] = 1
        face_key = axis * 2 + (sign > 0)
        corner_vertex = self.faces.reshape(-1)
        corner_key = np.repeat(face_key, 3)
        key = np.stack([corner_vertex, corner_key], axis=1)
        _, first, inverse = np.unique(key, axis=0, return_index=True, return_inverse=True)
        inverse = inverse.reshape(-1)
        source = corner_vertex[first]
        k = corner_key[first]
        p = (self.positions[source] - np.asarray(origin, np.float64)) * scale
        u = np.zeros(len(source))
        v = np.zeros(len(source))
        # +X: u = Y, v = Z; -X: u = -Y; +Y: u = -X, v = Z; -Y: u = X; +Z: u = X, v = Y; -Z: u = X, v = -Y.
        ax = k // 2
        pos = (k % 2) == 1
        m = ax == 0
        u[m] = np.where(pos[m], p[m, 1], -p[m, 1])
        v[m] = p[m, 2]
        m = ax == 1
        u[m] = np.where(pos[m], -p[m, 0], p[m, 0])
        v[m] = p[m, 2]
        m = ax == 2
        u[m] = p[m, 0]
        v[m] = np.where(pos[m], p[m, 1], -p[m, 1])
        self.positions = self.positions[source]
        self.normals = self.normals[source]
        self.colors = self.colors[source]
        self.uvs = np.stack([u, -v], axis=1)  # texture V grows downward, so upward is -V
        self.faces = inverse.reshape(-1, 3)
        return self

    # --- vertex colour helpers ------------------------------------------------------------

    def set_channel(self, channel, values):
        index = "rgba".index(channel) if isinstance(channel, str) else int(channel)
        self.colors[:, index] = np.clip(np.broadcast_to(np.asarray(values, np.float64), (len(self.colors),)), 0.0, 1.0)
        return self

    def neighbor_pairs(self, tolerance=1e-3):
        """Undirected position-welded edges as (pid_a, pid_b) and the pid per vertex."""
        pid, npid = self.position_ids(tolerance)
        f = pid[self.faces]
        e = np.concatenate([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 0]]])
        e = e[e[:, 0] != e[:, 1]]
        e = np.sort(e, axis=1)
        e = np.unique(e, axis=0)
        return e, pid, npid

    def smooth_scalar(self, values, iterations=2, tolerance=1e-3, pairs=None):
        """Laplacian smoothing of a per-vertex scalar over the welded edge graph."""
        if pairs is None:
            pairs = self.neighbor_pairs(tolerance)
        e, pid, npid = pairs
        s = np.bincount(pid, weights=values, minlength=npid) / np.maximum(np.bincount(pid, minlength=npid), 1)
        degree = np.bincount(e.reshape(-1), minlength=npid).astype(np.float64)
        for _ in range(iterations):
            total = np.bincount(e[:, 0], weights=s[e[:, 1]], minlength=npid) + np.bincount(e[:, 1], weights=s[e[:, 0]], minlength=npid)
            s = np.where(degree > 0, 0.5 * s + 0.5 * total / np.maximum(degree, 1), s)
        return s[pid]

    def convexity(self, smoothing=2, tolerance=1e-3):
        """Mean-curvature-like convexity per vertex (1/cm, > 0 on convex edges, < 0 in creases):
        the average of n_i . (p_i - p_j) / |p_i - p_j|^2 over welded neighbours."""
        e, pid, npid = self.neighbor_pairs(tolerance)
        # Average position and normal per position id.
        count = np.maximum(np.bincount(pid, minlength=npid), 1)[:, None]
        pos = np.stack([np.bincount(pid, weights=self.positions[:, k], minlength=npid) for k in range(3)], 1) / count
        nrm = np.stack([np.bincount(pid, weights=self.normals[:, k], minlength=npid) for k in range(3)], 1)
        nrm = _normalize(nrm)[0]
        d = pos[e[:, 0]] - pos[e[:, 1]]
        l2 = np.maximum(np.einsum("ij,ij->i", d, d), 1e-12)
        ka = np.einsum("ij,ij->i", nrm[e[:, 0]], d) / l2
        kb = -np.einsum("ij,ij->i", nrm[e[:, 1]], d) / l2
        total = np.bincount(e[:, 0], weights=ka, minlength=npid) + np.bincount(e[:, 1], weights=kb, minlength=npid)
        degree = np.maximum(np.bincount(e.reshape(-1), minlength=npid), 1)
        curvature = 2.0 * total / degree
        if smoothing:
            curvature = self.smooth_scalar(curvature[pid], smoothing, tolerance, (e, pid, npid))
            return curvature
        return curvature[pid]

    def ambient_occlusion(self, radius, steps=5, strength=1.0, surface_samples=None, ground_z=None):
        """Vertex AO for any mesh, from unsigned distances to a surface point cloud sampled along
        each normal (the SDF-sampling idea without an SDF). radius in cm. Optionally darkens towards
        a ground plane at ground_z. Returns values in [0, 1] (1 = open)."""
        points = self._surface_points(spacing=radius / 6.0, limit=surface_samples)
        tree = cKDTree(points)
        n = _normalize(self.normals.copy())[0]
        occlusion = np.zeros(len(self.positions))
        total_weight = 0.0
        for i in range(1, steps + 1):
            h = radius * i / steps
            q = self.positions + n * h
            dist, _ = tree.query(q, k=1, workers=-1)
            w = 1.0 / i
            occlusion += w * np.clip((h - dist) / h, 0.0, 1.0)
            total_weight += w
        ao = 1.0 - strength * occlusion / total_weight
        if ground_z is not None:
            height = np.maximum(self.positions[:, 2] - ground_z, 0.0)
            ao *= 0.55 + 0.45 * smoothstep(0.0, radius, height)
        return np.clip(ao, 0.0, 1.0)

    def _surface_points(self, spacing, limit=None):
        """Vertices plus barycentric samples on triangles larger than spacing."""
        p = self.positions
        f = self.faces
        _, areas = self.face_normals()
        pts = [p, p[f].mean(axis=1)]
        per = np.ceil(areas / max(spacing * spacing, 1e-9)).astype(np.int64)
        per = np.minimum(per, 400)
        big = np.nonzero(per > 1)[0]
        if len(big):
            reps = per[big]
            tri = np.repeat(big, reps)
            rng = np.random.default_rng(12345)
            r1 = np.sqrt(rng.random(len(tri)))
            r2 = rng.random(len(tri))
            a, b, c = p[f[tri, 0]], p[f[tri, 1]], p[f[tri, 2]]
            pts.append(a * (1 - r1)[:, None] + b * (r1 * (1 - r2))[:, None] + c * (r1 * r2)[:, None])
        out = np.concatenate(pts)
        if limit and len(out) > limit:
            out = out[np.random.default_rng(7).choice(len(out), limit, replace=False)]
        return out

    # --- checks ---------------------------------------------------------------------------

    def validate(self, watertight=False, normal_tolerance=1e-3, min_area=1e-10, winding_tolerance=0.001):
        """A list of problems (empty when the mesh is valid). winding_tolerance is the fraction
        of faces allowed to disagree with their interpolated vertex normals (surface nets folds
        a little geometry deep inside narrow cracks)."""
        problems = []
        for name in ("positions", "normals", "uvs", "colors"):
            arr = getattr(self, name)
            if not np.isfinite(arr).all():
                problems.append(f"{name} contain NaN or inf")
        if len(self.faces) and (self.faces.min() < 0 or self.faces.max() >= len(self.positions)):
            problems.append("face index out of range")
            return problems
        if len(self.face_slots) != len(self.faces):
            problems.append("face_slots length differs from faces")
        elif len(self.faces) and (self.face_slots.min() < 0 or self.face_slots.max() >= len(self.slot_names)):
            problems.append("face slot out of range")
        if len(self.faces):
            fn, area = self.face_normals()
            degenerate = int((area <= min_area).sum())
            if degenerate:
                problems.append(f"{degenerate} degenerate triangles")
            length = np.linalg.norm(self.normals, axis=1)
            bad = int((np.abs(length - 1.0) > normal_tolerance).sum())
            if bad:
                problems.append(f"{bad} normals are not unit length")
            # Vertex normals should agree with the winding. Sideways normals (skirts that copy
            # the terrain's normals) are not "against"; clearly reversed ones are.
            corner_normals = self.normals[self.faces].mean(axis=1)
            corner_normals = corner_normals / np.maximum(np.linalg.norm(corner_normals, axis=1, keepdims=True), 1e-12)
            agree = np.einsum("ij,ij->i", corner_normals, fn)
            flipped = int((agree < -0.25).sum())
            if flipped > winding_tolerance * len(self.faces) + 1:
                problems.append(f"{flipped} faces ({100.0 * flipped / len(self.faces):.2f}%) wound against their vertex normals")
            report = self.edge_report()
            if report["duplicated"]:
                problems.append(f"{report['duplicated']} directed edges repeated (inconsistent winding or non-manifold)")
            if watertight and report["boundary"]:
                problems.append(f"{report['boundary']} boundary edges (not watertight)")
        if (self.colors < -1e-6).any() or (self.colors > 1 + 1e-6).any():
            problems.append("colours outside [0, 1]")
        return problems

    def stats(self):
        lo, hi = self.bounds()
        slot_counts = np.bincount(self.face_slots, minlength=len(self.slot_names)) if len(self.faces) else np.zeros(len(self.slot_names), int)
        return {
            "vertices": int(self.n_vertices),
            "triangles": int(self.n_faces),
            "slots": {name: int(count) for name, count in zip(self.slot_names, slot_counts)},
            "bounds_min_cm": [round(float(x), 3) for x in lo],
            "bounds_max_cm": [round(float(x), 3) for x in hi],
            "area_m2": round(self.area() / 1e4, 4),
        }

    def __repr__(self):
        return f"Mesh({self.n_vertices} vertices, {self.n_faces} triangles, slots={self.slot_names})"


def merge(meshes):
    """Concatenate meshes; slots with the same name are merged."""
    meshes = [m for m in meshes if m is not None and m.n_faces]
    if not meshes:
        return Mesh.empty()
    names = []
    for m in meshes:
        for s in m.slot_names:
            if s not in names:
                names.append(s)
    positions, faces, normals, uvs, colors, slots = [], [], [], [], [], []
    offset = 0
    for m in meshes:
        positions.append(m.positions)
        normals.append(m.normals)
        uvs.append(m.uvs)
        colors.append(m.colors)
        faces.append(m.faces + offset)
        remap = np.array([names.index(s) for s in m.slot_names], np.int32)
        slots.append(remap[m.face_slots])
        offset += m.n_vertices
    return Mesh(np.concatenate(positions), np.concatenate(faces), np.concatenate(normals), np.concatenate(uvs),
                np.concatenate(colors), np.concatenate(slots), names)
