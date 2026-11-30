"""Heads, faces and head coverings for the gear kit (characters review sections 7 H- and 9).

Every piece uses the head frame (gear_body.FRAMES["head"]): origin in the middle of the mannequin
head's bounding box, X forward (the face), Y right, Z up. Manny's head spans x -11.3..+11.3,
y +-8.8, z -12.7..+12.6 in it; the eyes sit near z = 0.

Three kinds of piece:
- Replacement heads (stylised_head, skull_face, beast_head): the game hides the body's Body_Head
  section and these take its place. Each carries a neck stub (to z = -17) that sinks into the
  body's own neck, so the seam sits under the collar line.
- Hair, beards, eyebrows travel with the stylised heads (hair, beard): sculpted clumps fitted to
  the stylised cranium, which every race variant shares so hats and hair fit all of them.
- Coverings (hood, coif, wimple, kerchief, face_scarf, iron_mask, respirator, aviator_cap,
  monocle): shells fitted to the union of the real mannequin head (exported body) and the
  stylised human head, so they sit over either.

Style: painted-miniature planes, not realism. Faces get a strong brow, cheekbones, a 4.5-5.5 cm
nose, a defined jaw and chin, recessed sockets with a small dark glossy lens (no eyeballs).
"""
import functools
import json
import math

import numpy as np

from .. import parametric as pm
from .. import paths
from .. import sdf
from ..mesh import Mesh, merge, rotation_matrix, smoothstep
from ..mesher import mesh_sdf
from ..noise import Noise
from .gear import grid_surface, part, piece, place, radial_surface, tube

# ------------------------------------------------------------------------- colourways

_GEOMETRY = {}


def _colourways(fn):
    """Build a piece's geometry once per parameter set: colourway variants (spec "variants")
    only rename its material slots, so skin, hair and cloth colours share one mesh."""
    @functools.wraps(fn)
    def wrapper(p, roles, rng):
        key = (fn.__name__, json.dumps(p, sort_keys=True, default=str))
        if key not in _GEOMETRY:
            placeholder = {k: (v if v == "same" else f"@{k}") for k, v in roles.items()}
            from .gear import Roles
            _GEOMETRY[key] = fn(p, Roles(placeholder), rng)
        mesh = _GEOMETRY[key].copy()
        mesh.slot_names = [roles[name[1:]] if name.startswith("@") else name for name in mesh.slot_names]
        return mesh._dedupe_slots()
    return wrapper


# ----------------------------------------------------------------------------- SDF helpers


def round_cone(a, b, r1, r2):
    """Quilez's round cone between spheres (a, r1) and (b, r2)."""
    a = np.asarray(a, np.float64)
    b = np.asarray(b, np.float64)
    ba = b - a
    l2 = float(np.dot(ba, ba)) or 1e-9
    rr = r1 - r2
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
        k = math.copysign(1.0, rr) * rr * rr * x2
        far = np.sqrt(x2 + z2) * il2 - r2
        near = np.sqrt(x2 + y2) * il2 - r1
        mid = (np.sqrt(np.maximum(x2 * a2 * il2, 0.0)) + y * rr) * il2 - r1
        return np.where(np.sign(z) * a2 * z2 > k, far, np.where(np.sign(y) * a2 * y2 < k, near, mid))
    lo = np.minimum(a - r1, b - r2)
    hi = np.maximum(a + r1, b + r2)
    return sdf.SDF(f, (lo, hi))


def _smin(a, b, k):
    if k <= 0:
        return np.minimum(a, b)
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0.0, 1.0)
    return b + (a - b) * h - k * h * (1.0 - h)


def segments(chains, k=0.4):
    """Smooth union of many round-cone chains [(points (n, 3), radii (n,)), ...]: hair locks,
    braids, fur tufts. Each segment is evaluated only near its own box."""
    A, B, R1, R2 = [], [], [], []
    for pts, rad in chains:
        pts = np.asarray(pts, np.float64)
        rad = np.broadcast_to(np.asarray(rad, np.float64), (len(pts),))
        for i in range(len(pts) - 1):
            A.append(pts[i])
            B.append(pts[i + 1])
            R1.append(rad[i])
            R2.append(rad[i + 1])
    A, B, R1, R2 = map(np.asarray, (A, B, R1, R2))
    cones = [round_cone(a, b, r1, r2) for a, b, r1, r2 in zip(A, B, R1, R2)]
    lo_s = np.minimum(A - R1[:, None], B - R2[:, None]) - k - 1.0
    hi_s = np.maximum(A + R1[:, None], B + R2[:, None]) + k + 1.0

    def f(p):
        d = np.full(len(p), 1e3)
        for c, lo, hi in zip(cones, lo_s, hi_s):
            m = np.all((p >= lo) & (p <= hi), axis=1)
            if not m.any():
                continue
            d[m] = _smin(d[m], c.fn(p[m]), k)
        # Far points: a coarse bound so narrow-band culling stays correct.
        far = d >= 1e3 - 1
        if far.any():
            centres = (A + B) / 2.0
            from scipy.spatial import cKDTree
            dist, _ = cKDTree(centres).query(p[far])
            # Outside every padded box means at least k + 1 cm from every cone.
            d[far] = np.maximum(dist - np.max(np.maximum(R1, R2)) - np.max(np.linalg.norm(B - A, axis=1)) / 2.0, k + 1.0)
        return d
    return sdf.SDF(f, (lo_s.min(0), hi_s.max(0)))


def _mesh(shape, voxel, slot, bounds=None, steps=2):
    """Surface nets, with normals rebuilt from the faces where thin features (hair clumps, cloth
    folds a voxel or two thick) leave gradient normals disagreeing with the winding."""
    m = mesh_sdf(shape, voxel, bounds=bounds, slot=slot, project_steps=steps)
    if m.n_faces:
        fn, _ = m.face_normals()
        avg = m.normals[m.faces].mean(axis=1)
        if (np.einsum("ij,ij->i", avg, fn) < -0.25).mean() > 0.003:
            m.compute_normals(75.0)
            m.box_uvs()
    return m


def _cull_inner(mesh, field, max_d=0.6):
    """Drop the faces that lie against a surface and face into it (the hidden underside of hair
    and beards): about half their triangles, never visible."""
    c = _centroids(mesh)
    d = field.fn(c)
    g = sdf.gradient(field, c, 0.15)
    fn, _ = mesh.face_normals()
    hidden = (d < max_d) & (np.einsum("ij,ij->i", fn, g) < -0.3 * np.linalg.norm(g, axis=1))
    if hidden.any() and not hidden.all():
        mesh = mesh.subset(~hidden)
    return mesh


def _slot_where(mesh, mask, slot):
    if not mask.any():
        return mesh
    if slot not in mesh.slot_names:
        mesh.slot_names.append(slot)
    mesh.face_slots[mask] = mesh.slot_names.index(slot)
    mesh._dedupe_slots()
    return mesh


def _centroids(mesh):
    return mesh.positions[mesh.faces].mean(axis=1)


def _ellipsoid_mesh(radii, centre, slot, segments=12):
    """A small parametric ellipsoid (lenses, pins, beads)."""
    rx, ry, rz = radii
    zs = np.linspace(-1.0, 1.0, segments // 2 + 1)[1:-1]
    def rfn(tt, zz):
        s = np.sqrt(np.maximum(1.0 - zz ** 2, 0.0))
        return s / np.sqrt((np.cos(tt) / rx) ** 2 + (np.sin(tt) / ry) ** 2)
    zrows = np.concatenate([[-1.0 + 1e-4], zs, [1.0 - 1e-4]])
    m = radial_surface(zrows, rfn, segments, slot, crease_deg=89.0)
    m.positions[:, 2] = m.positions[:, 2] * rz
    m.compute_normals(89.0)
    # close the ends
    m.translate(centre)
    return m


# ---------------------------------------------------------------------- the real head

@functools.lru_cache(maxsize=2)
def mannequin_points(body_name="Manny"):
    """Surface samples (points, normals) of the mannequin's head, neck and upper torso in the
    head frame of that body (from the exported glb)."""
    from scipy.spatial import cKDTree  # noqa: F401  (import check)
    from ..skinning import SkinnedBody
    from . import gear_body
    body = SkinnedBody(paths.design_dir() / "Bodies" / f"SKM_{body_name}_Simple.glb")
    m, _, _, _ = gear_body.frame_cs(body_name, "head")
    inv = np.linalg.inv(m)
    mesh = body.mesh
    keep_w = np.ones(mesh.n_vertices, bool)
    p = np.c_[mesh.positions, np.ones(mesh.n_vertices)] @ inv.T
    n = mesh.normals @ inv[:3, :3].T
    box = (p[:, 0] > -26) & (p[:, 0] < 20) & (np.abs(p[:, 1]) < 30) & (p[:, 2] > -34) & (p[:, 2] < 16)
    sel = keep_w & box
    faces = mesh.faces[sel[mesh.faces].all(axis=1)]
    cen = p[faces][:, :, :3].mean(axis=1)
    fn = np.cross(p[faces[:, 1], :3] - p[faces[:, 0], :3], p[faces[:, 2], :3] - p[faces[:, 0], :3])
    fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
    pts = np.concatenate([p[sel, :3], cen])
    nrm = np.concatenate([n[sel], fn])
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-12)
    return pts, nrm


def mannequin_sdf(grow=0.0, body_name="Manny"):
    """Signed distance to the mannequin's head and neck (point-to-plane over the 8 nearest
    surface samples), minus grow."""
    from scipy.spatial import cKDTree
    pts, nrm = mannequin_points(body_name)
    tree = cKDTree(pts)

    def f(p):
        dist, idx = tree.query(p, k=8)
        w = 1.0 / np.maximum(dist, 0.05) ** 2
        plane = np.einsum("nkj,nkj->nk", p[:, None, :] - pts[idx], nrm[idx])
        signed = (w * plane).sum(1) / w.sum(1)
        mag = np.where(np.abs(signed) > dist[:, 0], np.sign(signed) * dist[:, 0], signed)
        outside = np.maximum.reduce([np.abs(p[:, 1]) - 22.0, -28.0 - p[:, 2], -22.0 - p[:, 0]])
        return np.maximum(mag, outside) - grow
    lo = pts.min(0) - grow - 1.0
    hi = pts.max(0) + grow + 1.0
    return sdf.SDF(f, (lo, hi))


# --------------------------------------------------------------------- stylised heads

HUMAN = {
    "cranium": [10.2, 8.5, 10.3], "cranium_c": [-1.2, 0.0, 2.2],
    "face_r": [6.6, 7.0, 9.6], "face_c": [3.6, 0.0, -1.6],
    "brow_r": 1.35, "brow_x": 8.4, "brow_z": 2.8,
    "cheek_r": [1.9, 1.6, 1.3], "cheek_c": [7.2, 4.5, -0.6],
    "nose_bridge": [9.4, 0.0, 1.4], "nose_tip": [12.2, 0.0, -3.2], "nose_r": [0.95, 1.3], "nostril": [1.15, 1.0, 0.85],
    "lips_r": [1.5, 2.7, 1.25], "lips_c": [8.9, 0.0, -6.1], "mouth_w": 2.0,
    "jaw_half": [4.4, 5.6, 2.0], "jaw_round": 2.0, "jaw_c": [4.0, 0.0, -8.4], "jaw_pitch": -14.0,
    "chin_r": [2.2, 2.7, 2.2], "chin_c": [8.0, 0.0, -9.6],
    "ear_c": [-0.9, 8.1, -0.6], "ear_r": [2.3, 0.95, 3.1], "ear_point": 0.0,
    "socket_c": [9.0, 3.15, 0.45], "socket_r": [2.2, 1.85, 1.3], "lens_r": [0.6, 0.85, 0.55], "lens_x": 7.5,
    "neck": [[-3.0, 0.0, -4.5], [-3.6, 0.0, -17.5]], "neck_r": [5.2, 5.0],
    "hollow": 0.0, "wrinkles": 0, "tilt_deg": 0.0, "brows": True, "brow_hair_r": 0.5,
    "voxel": 0.62, "smooth": 2.6,
}

RACES = {
    "human_m": {},
    "human_f": {"brow_r": 0.9, "brow_z": 3.1, "face_r": [6.4, 6.6, 9.2], "cheek_c": [7.1, 4.4, -0.3], "cheek_r": [1.8, 1.5, 1.3],
                "nose_tip": [11.6, 0.0, -2.8], "nose_r": [0.8, 1.05], "nostril": [0.95, 0.85, 0.75],
                "jaw_half": [4.0, 4.9, 1.8], "jaw_c": [4.0, 0.0, -8.0], "chin_r": [1.9, 2.2, 2.0], "chin_c": [7.5, 0.0, -9.1],
                "lips_r": [1.35, 2.4, 1.25], "lips_c": [8.7, 0.0, -5.9], "neck_r": [4.6, 4.5], "brow_hair_r": 0.38},
    "dwarf": {"brow_r": 1.9, "brow_x": 8.5, "brow_z": 2.5, "face_r": [6.8, 7.6, 9.6], "cheek_r": [2.4, 2.1, 1.8], "cheek_c": [7.0, 5.0, -1.2],
              "nose_bridge": [9.5, 0.0, 1.1], "nose_tip": [12.9, 0.0, -3.8], "nose_r": [1.15, 1.9], "nostril": [1.5, 1.35, 1.15],
              "jaw_half": [4.6, 6.6, 2.2], "chin_r": [2.4, 3.1, 2.4], "neck_r": [5.8, 5.6], "ear_r": [2.0, 0.95, 2.6],
              "brow_hair_r": 0.7, "socket_r": [2.1, 1.75, 1.15]},
    "elf": {"cranium": [10.2, 8.1, 10.5], "brow_r": 0.95, "face_r": [6.4, 6.2, 10.2], "face_c": [3.8, 0.0, -2.0],
            "cheek_r": [2.0, 1.5, 1.3], "cheek_c": [7.3, 4.3, 0.0],
            "nose_bridge": [9.4, 0.0, 1.7], "nose_tip": [11.9, 0.0, -2.9], "nose_r": [0.75, 0.95], "nostril": [0.9, 0.8, 0.7],
            "jaw_half": [4.4, 4.6, 2.0], "jaw_c": [4.2, 0.0, -9.0], "chin_r": [1.9, 2.0, 2.4], "chin_c": [7.8, 0.0, -10.6],
            "lips_c": [8.9, 0.0, -6.4], "ear_point": 1.0, "neck_r": [4.6, 4.4], "brow_hair_r": 0.36},
    "halfling": {"cranium": [10.3, 8.7, 10.3], "brow_r": 0.95, "brow_z": 2.4, "face_r": [6.6, 7.2, 9.0], "face_c": [3.4, 0.0, -1.8],
                 "cheek_r": [2.6, 2.3, 2.1], "cheek_c": [6.6, 4.5, -2.4],
                 "nose_bridge": [9.2, 0.0, 0.7], "nose_tip": [11.3, 0.0, -2.5], "nose_r": [1.0, 1.4], "nostril": [1.15, 1.05, 0.95],
                 "jaw_half": [4.2, 5.4, 1.8], "jaw_c": [3.8, 0.0, -7.8], "chin_r": [2.1, 2.5, 2.0], "chin_c": [7.4, 0.0, -8.8],
                 "lips_r": [1.5, 2.4, 1.3], "lips_c": [8.6, 0.0, -5.7], "ear_point": 0.45, "ear_r": [2.2, 0.9, 2.8],
                 "socket_c": [8.8, 3.1, 0.2], "socket_r": [2.3, 1.95, 1.4], "lens_r": [0.7, 0.95, 0.65], "neck_r": [5.0, 4.8]},
    "old": {"brow_r": 1.55, "cheek_r": [1.7, 1.4, 1.2], "cheek_c": [7.3, 4.6, -0.3], "nose_tip": [12.4, 0.0, -4.2],
            "nose_r": [1.0, 1.45], "hollow": 1.0, "wrinkles": 3, "tilt_deg": 7.0, "jaw_half": [4.2, 5.4, 1.9],
            "chin_c": [7.6, 0.0, -9.9], "socket_r": [2.35, 1.95, 1.5], "brow_hair_r": 0.6},
}


def _head_params(race):
    p = dict(HUMAN)
    p.update(RACES[race])
    return p


def head_shape(race="human_m", grow=0.0):
    """The stylised head SDF (skin surface) for a race variant; grow > 0 gives a smooth
    clearance envelope (no carved details)."""
    h = _head_params(race)
    g = grow
    E = sdf.ellipsoid
    jaw = sdf.round_box(np.asarray(h["jaw_half"]) + g, h["jaw_round"] + g * 0.5, (0.0, 0.0, 0.0))
    jaw = jaw.rotate(rotation_matrix("y", h["jaw_pitch"])).translate(h["jaw_c"])
    a, b = h["neck"]
    head = sdf.union(E(np.asarray(h["cranium"]) + g, h["cranium_c"]), E(np.asarray(h["face_r"]) + g, h["face_c"]),
                     jaw, round_cone(a, b, h["neck_r"][0] + g, h["neck_r"][1] + g), k=h["smooth"])
    feats = [E(np.asarray(h["chin_r"]) + g, h["chin_c"]), E(np.asarray(h["lips_r"]) + g, h["lips_c"])]
    for s in (-1, 1):
        feats.append(E(np.asarray(h["cheek_r"]) + g, np.asarray(h["cheek_c"]) * [1, s, 1]))
    head = sdf.union(head, *feats, k=1.6)
    br = h["brow_r"]
    brow = []
    for s in (-1, 1):
        brow.append(round_cone((h["brow_x"], s * 0.4, h["brow_z"]), (h["brow_x"] - 0.9, s * 3.6, h["brow_z"] + 0.35), br + g, br * 0.85 + g))
        brow.append(round_cone((h["brow_x"] - 0.9, s * 3.6, h["brow_z"] + 0.35), (h["brow_x"] - 3.2, s * 6.4, h["brow_z"] + 0.1), br * 0.85 + g, br * 0.35 + g))
    head = sdf.union(head, *brow, k=1.1)
    nr = h["nose_r"]
    nose = [round_cone(h["nose_bridge"], h["nose_tip"], nr[0] + g, nr[1] + g)]
    tip = np.asarray(h["nose_tip"])
    for s in (-1, 1):
        nose.append(E(np.asarray(h["nostril"]) + g, tip + [-1.1, s * 1.15, -0.35]))
    head = sdf.union(head, *nose, k=0.8)
    for s in (-1, 1):
        ec = np.asarray(h["ear_c"]) * [1, s, 1]
        ear = E(np.asarray(h["ear_r"]) + g, ec)
        if h["ear_point"] > 0:
            k = h["ear_point"]
            ear = sdf.union(ear, round_cone(ec + [0.2, 0.0, 1.0], ec + [-2.8 * k, s * 2.4 * k, 1.0 + 7.0 * k], 1.4 + g, 0.25 + g), k=1.2)
        if g <= 0.0:
            ear = sdf.subtract(ear, E((1.4, 0.6, 2.0), ec + [0.2, s * 1.0, 0.1]), k=0.4)
        head = sdf.union(head, ear, k=0.8)
    if g <= 0.0:
        for s in (-1, 1):
            sc = np.asarray(h["socket_c"]) * [1, s, 1]
            head = sdf.subtract(head, E(h["socket_r"], sc), k=0.9)
        mw = h["mouth_w"]
        mc = np.asarray(h["lips_c"]) + [h["lips_r"][0] - 0.2, 0.0, 0.0]
        head = sdf.subtract(head, sdf.capsule(mc + [0, -mw, 0.15], mc + [0, mw, 0.15], 0.2), k=0.3)
        if h["hollow"] > 0:
            for s in (-1, 1):
                head = sdf.subtract(head, E((1.8, 1.3, 2.2), (6.6, s * 5.7, -4.0)), k=1.6)
        for i in range(int(h["wrinkles"])):
            z = 5.4 + 1.3 * i
            head = sdf.subtract(head, sdf.capsule((9.0, -3.6, z), (9.0, 3.6, z + 0.15), 0.15), k=0.25)
    if h["tilt_deg"]:
        head = head.rotate(rotation_matrix("y", h["tilt_deg"]))
    return head


HEAD_DEFAULTS = {"race": "human_m", "voxel": 0.7}


@piece("stylised_head", HEAD_DEFAULTS, {"skin": "Skin_Medium", "lens": "Glass_Leaded", "brows": "Hair_Dark"},
       "Stylised NPC head replacing the mannequin's (hide Body_Head): brow, cheekbones, nose, jaw, ears, recessed sockets with dark lenses, brows, neck stub")
@_colourways
def stylised_head(p, roles, rng):
    race = p["race"]
    h = _head_params(race)
    shape = head_shape(race)
    lo = np.array([-12.5, -13.0 if h["ear_point"] else -10.5, -18.5])
    hi = np.array([14.0, 13.0 if h["ear_point"] else 10.5, 14.0 + 8.0 * h["ear_point"]])
    m = _mesh(shape, p["voxel"], roles["skin"], bounds=(lo, hi))
    parts = [part(m, rng)]
    tilt = rotation_matrix("y", h["tilt_deg"]) if h["tilt_deg"] else np.eye(3)
    for s in (-1, 1):
        sc = np.asarray(h["socket_c"]) * [1, s, 1]
        lens = _ellipsoid_mesh(h["lens_r"], (h["lens_x"], sc[1], sc[2]), roles["lens"], 14)
        lens.positions = lens.positions @ tilt.T
        parts.append(part(lens, rng, ao=0.35))
    if h["brows"]:
        chains = []
        br = h["brow_hair_r"]
        for s in (-1, 1):
            base = np.array([h["brow_x"] + h["brow_r"] * 0.55, 0.0, h["brow_z"] + h["brow_r"] * 0.55])
            pts = np.array([base + [0.0, s * 1.1, 0.1], base + [-0.4, s * 2.6, 0.45], base + [-1.3, s * 4.0, 0.55], base + [-2.6, s * 5.2, 0.25]])
            # Sit the brows on the skin: project along the field gradient, then lift by their radius.
            for _ in range(3):
                d = shape.fn(pts)
                g = sdf.gradient(shape, pts, 0.15)
                g /= np.maximum(np.linalg.norm(g, axis=1, keepdims=True), 1e-9)
                pts = pts - g * (d - br * 0.35)[:, None]
            chains.append((pts, [br * 0.9, br, br * 0.9, br * 0.45]))
        brows = segments(chains, k=0.3)
        bm = _mesh(brows, 0.3, roles["brows"])
        bm.positions = bm.positions @ tilt.T
        bm.compute_normals(80.0) if False else None
        parts.append(part(bm, rng))
    mesh = merge(parts)
    for s in (-1, 1):
        sc = np.asarray(h["socket_c"]) * [1, s, 1]
        c = mesh.positions
        d = np.linalg.norm((c - sc @ tilt.T) / np.asarray(h["socket_r"]), axis=1)
        mesh.colors[:, 0] = np.minimum(mesh.colors[:, 0], np.clip(0.25 + 0.75 * smoothstep(0.75, 1.25, d), 0.0, 1.0))
    return mesh


# ----------------------------------------------------------------------------------- hair

SCALP_C = np.array([-1.2, 0.0, 1.6])
SCALP_R = np.array([10.2, 8.6, 10.9])            # the widest cranium of all variants (dwarf y)


def scalp_point(theta, phi, lift=0.0):
    """Point and normal on the stylised cranium: theta azimuth from +X toward +Y, phi from the
    crown (0) down; lift moves out along the normal."""
    st, ct = math.sin(theta), math.cos(theta)
    sp, cp = math.sin(phi), math.cos(phi)
    u = np.array([sp * ct, sp * st, cp])
    p = SCALP_C + SCALP_R * u
    n = u / SCALP_R
    n /= np.linalg.norm(n)
    return p + n * lift, n


def _hairline(theta):
    """Lowest z of the hair above the face per azimuth (front 6, temples 3, nape -6)."""
    a = abs(math.atan2(math.sin(theta), math.cos(theta))) / math.pi
    return 6.3 - 12.5 * a ** 1.35


def _lock_path(start, flow, length, lift, head, step=1.2, gravity=0.0, steer=None):
    """Walk a lock over the head: each step moves along the tangent of `flow` (a 3-vector field
    function of position) mixed with gravity, then stays at least `lift` off the head SDF."""
    pts = [np.asarray(start, np.float64)]
    travelled = 0.0
    p = pts[0].copy()
    while travelled < length:
        d = head.fn(p[None, :])[0]
        g = sdf.gradient(head, p[None, :], 0.2)[0]
        n = g / max(np.linalg.norm(g), 1e-9)
        f = np.asarray(flow(p), np.float64)
        f = f - np.dot(f, n) * n * (1.0 - gravity)
        f = f / max(np.linalg.norm(f), 1e-9)
        down = np.array([0.0, 0.0, -1.0])
        dirn = f * (1.0 - gravity) + down * gravity
        if steer is not None:
            dirn = dirn + steer(p)
        dirn /= max(np.linalg.norm(dirn), 1e-9)
        p = p + dirn * step
        d = head.fn(p[None, :])[0]
        if d < lift:
            g = sdf.gradient(head, p[None, :], 0.2)[0]
            p = p + g / max(np.linalg.norm(g), 1e-9) * (lift - d)
        pts.append(p.copy())
        travelled += step
    return np.asarray(pts)


def _taper(n, r0, r1, power=1.0):
    t = np.linspace(0.0, 1.0, n)
    return r0 + (r1 - r0) * t ** power


def _ridges(coord, count, sharp=0.6):
    """0..1 ridges across a coordinate (radians): 1 on a clump's crest, 0 in the groove."""
    return 1.0 - np.abs(np.sin(coord * count / 2.0)) ** sharp


def _cranium_d(q, grow=0.0):
    """Approximate distance outside the stylised cranium (scaled ellipsoid)."""
    rel = (q - SCALP_C) / (SCALP_R + grow)
    k = np.linalg.norm(rel, axis=1)
    return (k - 1.0) * (SCALP_R.min() + grow)


def _axis_angle(q, centre, axis):
    """Angle of q around an axis through centre (radians), with a stable basis."""
    axis = np.asarray(axis, np.float64)
    axis = axis / np.linalg.norm(axis)
    ref = np.array([0.0, 1.0, 0.0]) if abs(axis[1]) < 0.9 else np.array([1.0, 0.0, 0.0])
    u = ref - np.dot(ref, axis) * axis
    u /= np.linalg.norm(u)
    v = np.cross(axis, u)
    rel = q - centre
    return np.arctan2(rel @ v, rel @ u)


HAIR = {"style": "crop", "voxel": 0.7, "thickness": 0.95, "locks": 30, "groove": 0.45}


@piece("hair", HAIR, {"hair": "Hair_Dark", "tie": "Leather_Oiled"},
       "H-15 hair on the stylised cranium: crop, long, ponytail, bun, queue or fringe (bald crown); sculpted clumps with grooves")
@_colourways
def hair(p, roles, rng):
    style = p["style"]
    n = Noise(int(p.get("seed", 7)))
    T = p["thickness"]
    A = p["groove"]
    scalp = sdf.union(sdf.ellipsoid(SCALP_R, SCALP_C), sdf.capsule((-3.4, 0, -4.0), (-3.8, 0, -18.5), 5.4), k=2.5)
    whorl = SCALP_C + np.array([-0.55, 0.0, 0.83]) * SCALP_R
    tie = None
    if style in ("ponytail", "bun", "queue"):
        tie = {"ponytail": scalp_point(math.pi, 0.72, 1.2)[0], "bun": scalp_point(math.pi, 1.2, 1.2)[0],
               "queue": scalp_point(math.pi, 1.75, 0.9)[0]}[style]
        focus = tie
        T = T * 0.85                                    # slicked back toward the tie
    else:
        focus = whorl
    axis = focus - SCALP_C

    def hairline(q):
        th = np.arctan2(q[:, 1], q[:, 0] - SCALP_C[0])
        a = np.abs(th) / math.pi
        line = 6.3 - 15.0 * a ** 1.35 + 0.9 * np.exp(-((np.abs(th) - 0.55) / 0.2) ** 2)   # temples recede
        return line + 0.3 * n.fbm3(q, 1.0 / 3.0, 2)

    def cap(q):
        hl = hairline(q)
        t = T * smoothstep(hl - 0.5, hl + 2.5, q[:, 2])
        if style == "fringe":
            t = t * (1.0 - smoothstep(1.5, 4.5, q[:, 2]))        # bald crown
        az = _axis_angle(q, SCALP_C, axis) + 0.25 * n.fbm3(q, 1.0 / 6.0, 2)
        ridge = _ridges(az, p["locks"]) * (0.65 + 0.35 * n.fbm3(q * 1.7, 1.0 / 5.0, 2))
        outside = _cranium_d(q)
        return np.maximum(outside - t - A * (ridge - 0.5) * smoothstep(0.0, 0.8, t), -outside - 0.05)
    lo = SCALP_C - SCALP_R - 3.0
    hi = SCALP_C + SCALP_R + 3.0
    shape = sdf.SDF(cap, (lo, hi))
    if style == "long":
        # A curtain falling from the widest part of the skull to the shoulders, open at the face.
        def curtain(q):
            rel = q - np.array([-1.6, 0.0, 0.0])
            r = np.hypot(rel[:, 0] / 1.06, rel[:, 1])
            th = np.arctan2(q[:, 1], q[:, 0] - SCALP_C[0])
            back = np.abs(th) / math.pi
            outer = 9.9 + 1.6 * smoothstep(0.0, -14.0, q[:, 2]) + 0.5 * n.fbm3(q, 1.0 / 6.0, 2)
            inner = outer - 2.4
            ridge = _ridges(th, 34, 0.5)
            d = np.maximum(r - outer - A * (ridge - 0.5), inner - r)
            end = -15.5 + 2.5 * n.fbm3(q * [1, 1, 0], 1.0 / 4.0, 2) + 2.0 * (1.0 - back)
            d = np.maximum(d, end - q[:, 2])
            d = np.maximum(d, q[:, 2] - 3.0)
            return np.where(back < 0.32, np.maximum(d, 0.3), d)
        shape = sdf.union(shape, sdf.SDF(curtain, (np.array([-15.0, -15.0, -19.0]), np.array([12.0, 15.0, 4.0]))), k=1.5)
    shape = sdf.subtract(shape, scalp)
    voxel = min(p["voxel"], 0.55) if tie is not None else p["voxel"]
    m = _mesh(shape, voxel, roles["hair"], bounds=(np.array([-16.0, -14.0, -19.0 if style == "long" else -11.0]),
                                                        np.array([12.0, 14.0, 16.0])))
    m = _cull_inner(m, scalp)
    parts = [part(m, rng)]
    if style == "ponytail":
        tail = []
        for i in range(7):
            a = 2 * math.pi * i / 7
            off = np.array([0.0, math.cos(a), math.sin(a)]) * 1.2
            c = [tie + off * 0.5, tie + [-5.0, 0, 2.0] + off, tie + [-9.5, 0, -3.5] + off * 1.2, tie + [-11.5, 0, -12.5] + off * 1.0,
                 tie + [-11.0, 0, -21.0] + off * 0.6, tie + [-9.5, 0, -27.0] + off * 0.2]
            tail.append((np.asarray(c), [1.1, 1.3, 1.35, 1.1, 0.7, 0.25]))
        parts.append(part(_mesh(segments(tail, k=0.45), p["voxel"], roles["hair"]), rng))
        parts.append(part(_band(tie + [-0.6, 0, 0.1], (-1, 0, 0.2), 1.8, roles["tie"]), rng))
    elif style == "bun":
        t = np.linspace(0, 4.0 * math.pi, 46)
        rr = 3.3 - 2.0 * t / t[-1]
        ax = np.array([-1.0, 0.0, 0.25])
        ax /= np.linalg.norm(ax)
        u = np.cross(ax, [0, 0, 1.0])
        u /= np.linalg.norm(u)
        v = np.cross(ax, u)
        c = tie[None, :] + rr[:, None] * (np.cos(t)[:, None] * u + np.sin(t)[:, None] * v) + ax * (t / t[-1] * 2.0)[:, None]
        parts.append(part(_mesh(segments([(c, np.full(len(c), 1.2))], k=0.35), p["voxel"], roles["hair"]), rng))
    elif style == "queue":
        tail = []
        for i in range(5):
            a = 2 * math.pi * i / 5
            off = np.array([0.0, math.cos(a), math.sin(a)]) * 0.8
            c = [tie + off * 0.4, tie + [-1.4, 0, -3.0] + off, tie + [-1.9, 0, -9.0] + off * 0.8, tie + [-1.6, 0, -15.0] + off * 0.3]
            tail.append((np.asarray(c), [0.9, 1.0, 0.8, 0.3]))
        parts.append(part(_mesh(segments(tail, k=0.35), 0.45, roles["hair"]), rng))
        bow = []
        for s in (-1, 1):
            bow.append(([tie + [-0.6, 0, 0], tie + [-1.5, s * 2.8, 1.3], tie + [-1.1, s * 3.4, -0.6], tie + [-0.6, 0, 0]], [0.55, 0.8, 0.8, 0.55]))
            bow.append(([tie + [-0.6, 0, 0], tie + [-1.3, s * 1.3, -4.5], tie + [-1.5, s * 1.9, -8.0]], [0.45, 0.4, 0.3]))
        parts.append(part(_mesh(segments(bow, k=0.2), 0.35, roles["tie"]), rng))
    return merge(parts)


class _HairlineSDF(sdf.SDF):
    """Inside where the point is above the hairline (and below `top` for a bald crown)."""

    def __init__(self, offset=0.0, top=None):
        def f(p):
            th = np.arctan2(p[:, 1], p[:, 0] - SCALP_C[0])
            a = np.abs(th) / math.pi
            line = 6.3 - 12.5 * a ** 1.35 + offset
            d = line - p[:, 2]
            if top is not None:
                d = np.maximum(d, p[:, 2] - top)
            return d
        super().__init__(f, (np.full(3, -40.0), np.full(3, 40.0)))


def _band(centre, axis, radius, slot, width=1.0):
    t = np.linspace(0, 2 * math.pi, 25)
    ax = np.asarray(axis, np.float64)
    ax /= np.linalg.norm(ax)
    u = np.cross(ax, [0, 0, 1.0]) if abs(ax[2]) < 0.9 else np.cross(ax, [1.0, 0, 0])
    u /= np.linalg.norm(u)
    v = np.cross(ax, u)
    ring = np.asarray(centre) + radius * (np.cos(t)[:, None] * u + np.sin(t)[:, None] * v)
    return tube(ring, width * 0.5, slot, sides=6, samples=1, closed=True, smooth=False)


# ---------------------------------------------------------------------------------- beards

BEARD = {"style": "full", "race": "human_m", "length": 10.0, "voxel": 0.65, "locks": 26, "groove": 0.5}


@piece("beard", BEARD, {"hair": "Hair_Dark", "ring": "Metal_Bronze"},
       "H-15 beards and moustache on a stylised head: short, full, long braided (dwarf) or moustache only")
@_colourways
def beard(p, roles, rng):
    style = p["style"]
    race = p["race"]
    h = _head_params(race)
    face = sdf.union(head_shape(race), sdf.capsule((-3.0, 0, -6.0), (-3.6, 0, -20.0), 5.4), k=2.0)
    n = Noise(int(p.get("seed", 11)))
    L = p["length"] if style != "short" else 1.2
    A = p["groove"]
    mouth_z = h["lips_c"][2]
    tip = np.asarray(h["nose_tip"])
    parts = []
    if style in ("short", "full", "braided"):
        thick = 1.0 if style == "short" else 1.6

        def zone(q):
            x, y, z = q[:, 0], q[:, 1], q[:, 2]
            top = 1.4 - 0.72 * np.maximum(x + 0.5, 0.0)                         # sideburns down the cheeks
            d = np.maximum(z - top, 0.6 - x)
            mouth = np.maximum(np.maximum(np.abs(y) - (h["mouth_w"] + 0.7), (mouth_z - 1.3) - z), 5.5 - x)
            return np.maximum(d, -mouth)

        chin = np.asarray(h["chin_c"])
        drop_shape = sdf.ellipsoid((3.4 + L * 0.12, 4.6 + L * 0.08, max(L * 0.6, 0.5)), chin + [0.4, 0.0, -L * 0.45])

        def mass(q):
            dface = face.fn(q)
            ridge = _ridges(q[:, 1] * 0.55 + 0.3 * n.fbm3(q, 1.0 / 5.0, 2), p["locks"] * 0.35)
            f = smoothstep(0.8, -2.2, zone(q))                                 # thins out to the skin at the edges
            body = dface - thick * f - A * (ridge - 0.5) * f
            d = body
            if L > 2:
                drop = drop_shape.fn(q) - A * (ridge - 0.5) - 0.6 * n.fbm3(q, 1.0 / 3.0, 2)
                d = _smin(body, drop, 1.5)
            return np.maximum(np.maximum(d, zone(q) - 0.6), -dface)
        shape = sdf.SDF(mass, (np.array([-4.0, -11.0, -14.0 - L]), np.array([15.0, 11.0, 3.0])))
        parts.append(part(_cull_inner(_mesh(shape, p["voxel"], roles["hair"]), face), rng))
    # Moustache: two tapered locks under the nose.
    chains = []
    droop = 1.6 if race == "old" or style == "moustache" else 0.0
    for s in (-1, 1):
        m = [tip + [-0.9, s * 0.4, -1.6], tip + [-1.1, s * 2.0, -2.3], tip + [-1.9, s * 3.5, -3.4 - droop * 0.5], tip + [-2.6, s * 4.4, -5.4 - droop]]
        chains.append((np.asarray(m), [0.7, 0.95, 0.7, 0.28]))
    parts.append(part(_mesh(sdf.subtract(segments(chains, k=0.35), face), 0.38, roles["hair"]), rng))
    if style == "braided":
        chin = np.asarray(h["chin_c"])
        start = chin + [1.6, 0.0, -L * 0.75]
        path = pm.catmull_rom(np.array([start, start + [0.8, 0, -6], start + [0.4, 0, -12], start + [-0.4, 0, -17]]), 4)
        lobes = []
        for i in range(len(path) - 1):
            sd = 1 if i % 2 else -1
            w = 1.6 * (1.0 - 0.5 * i / len(path))
            lobes.append(([path[i] + [0, sd * 0.8, 0], path[i + 1] + [0, -sd * 0.8, 0]], [w, w * 0.9]))
        parts.append(part(_mesh(segments(lobes, k=0.3), 0.45, roles["hair"]), rng))
        parts.append(part(_band(path[-4], path[-3] - path[-5], 1.2, roles["ring"], width=1.4), rng))
        end = path[-1]
        tuft = sdf.union(round_cone(end, end + [-0.2, 0.6, -3.5], 1.0, 0.3), round_cone(end, end + [-0.2, -0.6, -3.5], 1.0, 0.3), k=0.3)
        parts.append(part(_mesh(tuft, 0.38, roles["hair"]), rng))
    return merge(parts)


# ------------------------------------------------------------------------ replacement faces

SKULL = {"voxel": 0.66, "jaw_open": 0.8}


@piece("skull_face", SKULL, {"bone": "Bone_Aged", "eyes": "Glow_Grave", "dark": "Leather_Oiled"},
       "H-13 skull replacing the head (hide Body_Head): cranium, deep sockets with grave-light pins, nasal cavity, cheekbones, teeth, loose jaw, neck vertebrae")
@_colourways
def skull_face(p, roles, rng):
    E = sdf.ellipsoid
    cranium = E((9.8, 7.6, 9.6), (-1.6, 0.0, 3.2))
    brow = sdf.capsule((7.6, -4.6, 2.6), (7.6, 4.6, 2.6), 1.3)
    face = sdf.union(cranium, E((5.4, 6.4, 5.0), (3.6, 0.0, 2.0)), brow, k=2.2)
    maxilla = sdf.round_box((3.2, 3.9, 2.4), 1.4, (6.6, 0.0, -4.4))
    face = sdf.union(face, maxilla, k=1.6)
    for s in (-1, 1):
        face = sdf.union(face, sdf.capsule((5.8, s * 5.0, -1.4), (-0.6, s * 7.0, -1.2), 0.95), k=1.0)     # zygomatic arch
        face = sdf.union(face, E((2.0, 1.7, 1.8), (6.4, s * 4.7, -1.4)), k=1.0)
    for s in (-1, 1):
        face = sdf.subtract(face, E((1.95, 1.75, 1.75), (8.6, s * 3.05, 0.7)), k=0.5)               # 3.5 across
        face = sdf.subtract(face, E((1.7, 1.6, 1.6), (6.4, s * 3.0, 0.7)), k=0.4)                   # 2.5 deep
        face = sdf.subtract(face, E((2.0, 1.2, 2.0), (2.5, s * 7.2, -2.0)), k=1.0)                  # temple hollow
    face = sdf.subtract(face, E((1.6, 0.85, 1.6), (9.3, 0.0, -2.2)), k=0.3)                         # nasal cavity
    face = sdf.subtract(face, E((1.2, 4.2, 0.55), (9.6, 0.0, -6.75)), k=0.2)                        # under the teeth
    shape = face
    m = _mesh(shape, p["voxel"], roles["bone"])
    parts = [part(m, rng)]
    # Teeth: upper row on an arc.
    for i in range(10):
        a = (i - 4.5) / 4.5 * 1.15
        x = 6.0 + 3.4 * math.cos(a)
        y = 3.6 * math.sin(a)
        tooth = pm.bevel_box((0.9, 0.85, 1.35), 0.3, 1, slot=roles["bone"], center=(x, y, -6.6))
        parts.append(part(tooth, rng, ao=0.8))
    # Mandible, slightly dropped.
    jo = p["jaw_open"]
    jaw_path = [(-0.8, -5.6, -2.2), (0.6, -5.4, -7.8), (4.8, -4.2, -9.6 - jo), (8.4, 0.0, -9.4 - jo), (4.8, 4.2, -9.6 - jo),
                (0.6, 5.4, -7.8), (-0.8, 5.6, -2.2)]
    jaw = segments([(pm.catmull_rom(np.asarray(jaw_path), 4), 1.05)], k=0.3)
    jaw = sdf.union(jaw, E((1.4, 2.0, 1.2), (8.3, 0.0, -9.7 - jo)), k=0.8)
    parts.append(part(_mesh(jaw, p["voxel"], roles["bone"]), rng))
    for i in range(8):
        a = (i - 3.5) / 3.5 * 1.05
        x = 5.6 + 3.0 * math.cos(a)
        y = 3.2 * math.sin(a)
        tooth = pm.bevel_box((0.85, 0.8, 1.2), 0.3, 1, slot=roles["bone"], center=(x, y, -8.2 - jo * 0.8))
        parts.append(part(tooth, rng, ao=0.8))
    # Grave light deep in each socket.
    for s in (-1, 1):
        parts.append(part(_ellipsoid_mesh((0.5, 0.55, 0.55), (5.6, s * 3.0, 0.7), roles["eyes"], 10), rng, ao=1.0))
    # Neck vertebrae down into the collar.
    for i in range(5):
        z = -6.5 - 2.6 * i
        vert = pm.lathe([[0, -0.9], [2.2, -0.8], [2.5, 0.0], [2.2, 0.8], [0, 0.9]], 14, slot=roles["bone"])
        vert.translate((-3.2 - 0.2 * i, 0.0, z))
        parts.append(part(vert, rng))
        spine = tube([(-4.6 - 0.2 * i, 0, z), (-7.0 - 0.2 * i, 0, z - 1.2)], 0.6, roles["bone"], sides=6, samples=1, smooth=False)
        parts.append(part(spine, rng))
    mesh = merge(parts)
    c = mesh.positions
    for s in (-1, 1):
        d = np.linalg.norm((c - [7.6, s * 3.05, 0.7]) / [2.6, 2.0, 2.0], axis=1)
        mesh.colors[:, 0] = np.minimum(mesh.colors[:, 0], 0.15 + 0.85 * smoothstep(0.6, 1.1, d))
    return mesh


BEAST = {"voxel": 0.85, "horn_scale": 1.0, "bristle": 1.0, "horn_length": 44.0}


@piece("beast_head", BEAST, {"fur": "Fur_Coarse", "underfur": "Fur_Underfur", "horn": "Horn_Pale", "nose": "Leather_Oiled",
                             "eyes": "Glow_Ember", "teeth": "Bone_Aged"},
       "H-14 beast head replacing the head (hide Body_Head): muzzle, mane hump rising above and ahead of the head, hooked ridged horns, ears, ember eyes")
@_colourways
def beast_head(p, roles, rng):
    E = sdf.ellipsoid
    n = Noise(int(rng.integers(1 << 30)))
    cranium = E((10.5, 9.4, 9.6), (-1.0, 0.0, 2.6))
    muzzle = round_cone((5.0, 0.0, -1.5), (16.5, 0.0, -4.2), 6.0, 3.6)
    lower = round_cone((3.0, 0.0, -7.0), (14.5, 0.0, -8.6), 4.2, 2.3)
    brow = sdf.capsule((8.0, -5.5, 3.8), (8.0, 5.5, 3.8), 2.2)
    head = sdf.union(cranium, muzzle, lower, brow, E((5.0, 7.5, 4.0), (6.0, 0.0, -1.0)), k=3.0)
    head = sdf.union(head, sdf.capsule((-2.0, 0, -4), (-4.5, 0, -18), 6.0), k=3.0)
    head = sdf.subtract(head, sdf.capsule((15.5, -2.5, -6.4), (15.5, 2.5, -6.4), 0.5), k=0.6)          # mouth
    for s in (-1, 1):
        head = sdf.subtract(head, E((2.0, 1.7, 1.2), (9.6, s * 4.2, 1.6)), k=0.8)                     # sockets
    # Fur over the head: ridged tufts.
    fur = head.displace(lambda q: -0.7 * (n.ridged3(q, 1.0 / 3.5, 3) - 0.4), 1.0)
    # The mane: a hump over the crown and nape, rising above and ahead of the head.
    mane = sdf.union(E((11.0, 11.5, 8.5), (-6.5, 0.0, 9.5)), E((10.0, 13.0, 12.0), (-9.5, 0.0, -6.0)),
                     E((6.0, 8.5, 5.0), (0.5, 0.0, 13.5)), k=5.0)
    amp = 2.2 * p["bristle"]
    mane = mane.displace(lambda q: -amp * (n.ridged3(q * [1.0, 1.0, 0.6], 1.0 / 5.0, 4) - 0.35), amp + 0.5)
    face_clear = sdf.intersect(sdf.plane((-1, 0, 0), 1.5), E((30, 8.5, 7.5), (10.0, 0.0, -1.5)))       # keep the face clear
    mane = sdf.subtract(mane, face_clear, k=2.0)
    shape = sdf.union(fur, mane, k=2.0)
    m = _mesh(shape, p["voxel"], roles["fur"], bounds=(np.array([-26.0, -22.0, -28.0]), np.array([22.0, 22.0, 26.0])))
    cen = _centroids(m)
    _slot_where(m, (cen[:, 2] < -7.5) & (cen[:, 0] > 3.0), roles["underfur"])
    parts = [part(m, rng)]
    nose = _ellipsoid_mesh((1.8, 2.6, 1.6), (19.4, 0.0, -3.4), roles["nose"], 14)
    parts.append(part(nose, rng))
    for s in (-1, 1):
        parts.append(part(_ellipsoid_mesh((0.7, 0.9, 0.55), (8.4, s * 4.2, 1.6), roles["eyes"], 10), rng, ao=1.0))
        fang = pm.lathe([[0, 0], [0.7, 0], [0.4, 1.8], [0, 3.0]], 8, slot=roles["teeth"])
        parts.append(part(place(fang, (13.0, s * 2.2, -7.5), (0.2, s * 0.15, 1.0)), rng))
        ear = round_cone((-3.0, s * 8.0, 8.0), (-6.5, s * 13.0, 15.5), 2.6, 0.3)
        ear = sdf.intersect(ear, sdf.plane((1, 0, 0.3), 1.0)) if False else ear
        parts.append(part(_mesh(ear, 0.45, roles["fur"]), rng))
    hs = p["horn_scale"]
    for s in (-1, 1):
        L = p["horn_length"] * hs
        ctrl = np.array([[2.0, 7.5, 9.0], [-2.5, 14.0, 13.0], [-6.0, 22.0, 15.0], [-2.0, 28.0, 21.0], [8.0, 28.0, 25.0], [15.0, 23.0, 22.0]])
        ctrl = ctrl[:1] + (ctrl - ctrl[:1]) * (L / 44.0)
        ctrl[:, 1] *= s
        path = pm.catmull_rom(ctrl, 8)
        seg = np.linalg.norm(np.diff(path, axis=0), axis=1)
        sarc = np.concatenate([[0], np.cumsum(seg)])
        u = sarc / sarc[-1]
        radius = 3.3 * hs * (1.0 - u) ** 0.8 + 0.15
        rings = 1.0 + 0.1 * np.maximum(0, np.sin(sarc / (2.5 * hs) * 2 * math.pi)) ** 3 * (1 - u)
        horn = pm.loft(path, pm.superellipse(1.0, 0.85, 2.0, 14), scale=np.stack([radius * rings] * 2, 1), slot=roles["horn"], crease_deg=60.0)
        parts.append(part(horn, rng))
    mesh = merge(parts)
    c = mesh.positions
    for s in (-1, 1):
        d = np.linalg.norm((c - [9.6, s * 4.2, 1.6]) / [2.4, 2.1, 1.6], axis=1)
        mesh.colors[:, 0] = np.minimum(mesh.colors[:, 0], 0.15 + 0.85 * smoothstep(0.6, 1.1, d))
    return mesh


# --------------------------------------------------------------------------- coverings

@functools.lru_cache(maxsize=8)
def _envelope(grow):
    """Clearance field for coverings: the real mannequin head and neck united with the stylised
    human head, grown by `grow` cm."""
    return sdf.union(mannequin_sdf(grow), head_shape("human_m", grow), k=1.0)


def _drape(grow, z_lo, z_hi, half_y, half_x=17.0, cx=-3.0, back_only=False):
    """Cloth lying on the shoulders: the body grown by `grow`, kept between z_lo and z_hi and
    inside a rounded plan (half_y across, half_x fore and aft), so it follows the trapezius and
    shoulder caps instead of cutting through them."""
    body = mannequin_sdf(grow)

    def plan(q):
        e = np.sqrt((q[:, 1] / half_y) ** 2 + ((q[:, 0] - cx) / half_x) ** 2) - 1.0
        d = np.maximum.reduce([e * min(half_y, half_x), z_lo - q[:, 2], q[:, 2] - z_hi])
        if back_only:
            d = np.maximum(d, q[:, 0] - 3.0)
        return d
    return sdf.intersect(body, sdf.SDF(plan, (np.full(3, -40.0), np.full(3, 40.0))))


def _shell_mesh(outer, thickness, voxel, slot, lining, cut=None, bounds=None, lining_ao=0.2, hidden=None):
    """Mesh a cloth/metal shell: the band between `outer` and outer + thickness inward, minus
    `cut`. Faces on the inner side go to `lining` (dark, low AO); inner faces where
    hidden(centroids) is true (against the head, never seen) are dropped."""
    shell = sdf.subtract(outer, sdf.SDF(lambda q: outer.fn(q) + thickness, outer.bounds))
    if cut is not None:
        shell = sdf.subtract(shell, cut, k=0.3)
    shell = sdf.subtract(shell, mannequin_sdf(0.15))          # never inside the real body
    m = _mesh(shell, voxel, slot, bounds=bounds)
    c = _centroids(m)
    fn, _ = m.face_normals()
    g = sdf.gradient(outer, c, 0.2)
    inner = (outer.fn(c) < -0.5 * thickness) & (np.einsum("ij,ij->i", fn, g) < 0.3)      # the band's far side
    if hidden is not None:
        drop = inner & hidden(c)
        if drop.any():
            m = m.subset(~drop)
            c = _centroids(m)
            fn, _ = m.face_normals()
            g = sdf.gradient(outer, c, 0.2)
            inner = (outer.fn(c) < -0.5 * thickness) & (np.einsum("ij,ij->i", fn, g) < 0.3)
    if lining and lining != slot:
        _slot_where(m, inner, lining)
    vin = np.zeros(m.n_vertices, bool)
    vin[m.faces[inner].reshape(-1)] = True
    m.colors[:, 0] = np.where(vin, lining_ao, 1.0)
    return m


HOOD = {"style": "deep", "voxel": 0.9, "thickness": 1.5, "peak": 8.0, "tip": 0.0, "tail": 0.0, "drape": 1.0, "folds": 0.6}


@piece("hood", HOOD, {"cloth": "Cloth_Violet", "lining": "Cloth_SootCanvas", "hem": "same"},
       "H-05 / H-06 hoods over the head: deep peaked (face in shadow), pointed (+15 cm tip), liripipe (long tail) or short; drapes to the collar line")
@_colourways
def hood(p, roles, rng):
    E = sdf.ellipsoid
    env = _envelope(1.8 if p["style"] != "deep" else 2.4)
    n = Noise(int(rng.integers(1 << 30)))
    deep = p["style"] in ("deep", "pointed")
    peak = p["peak"]
    if deep:
        body = sdf.union(E((14.0, 13.0, 14.5), (-0.5, 0.0, 2.0)), E((6.5 + peak * 0.35, 10.5, 6.5), (3.5 + peak * 0.4, 0.0, 6.5)), k=4.5)
    else:
        body = sdf.union(E((12.6, 11.4, 13.4), (-0.8, 0.0, 1.8)), E((7.0 + peak * 0.4, 9.5, 6.0), (3.5 + peak * 0.35, 0.0, 7.0)), k=3.0)
    drape = _drape(2.0, -15.5, -3.0, 13.0 * p["drape"], half_x=15.0)
    outer = sdf.union(body, env, drape, k=3.0)
    if p["tip"] > 0:
        outer = sdf.union(outer, round_cone((-4.0, 0.0, 12.0), (-9.5, 0.0, 14.0 + p["tip"]), 6.5, 0.6), k=3.0)
    if p["tail"] > 0:
        L = p["tail"]
        tail = pm.catmull_rom(np.array([[-8.0, 0, 11.0], [-14.0, 0.0, 5.0], [-19.0, 0.0, -10.0], [-21.0, 1.0, -10.0 - L * 0.5],
                                        [-21.5, 2.0, -6.0 - L * 0.85]]), 5)
        outer = sdf.union(outer, segments([(tail, _taper(len(tail), 4.2, 0.9, 0.9))], k=0.5), k=2.5)
    outer = outer.displace(lambda q: p["folds"] * n.fbm3(q * [1.0, 1.0, 0.35], 1.0 / 9.0, 3), p["folds"] + 0.1)
    # The face opening: an elliptic tunnel slanting down as it goes forward, so the hood's top
    # overhangs the brow (the peak) and the face sits in its shadow.
    open_w = 9.0 if deep else 8.0
    open_h = 12.0
    beta = math.radians(24.0 if deep else 16.0)
    axis = np.array([math.cos(beta), 0.0, -math.sin(beta)])
    up = np.array([math.sin(beta), 0.0, math.cos(beta)])
    centre = np.array([9.0, 0.0, -2.0])

    def opening(q):
        rel = q - centre
        along = rel @ axis
        w = rel @ up
        inside = np.sqrt((rel[:, 1] / open_w) ** 2 + (w / open_h) ** 2) - 1.0
        return np.maximum(inside * 5.0, -along - 6.0)
    cut = sdf.SDF(opening, (np.array([-5.0, -12.0, -16.0]), np.array([30.0, 12.0, 14.0])))
    lo = np.array([-30.0, -22.0, -22.0])
    hi = np.array([24.0, 22.0, 16.0 + p["tip"]])
    m = _shell_mesh(outer, p["thickness"], p["voxel"], roles["cloth"], roles["lining"], cut=cut, bounds=(lo, hi), lining_ao=0.05,
                    hidden=lambda c: ((c[:, 0] < 1.0) & (c[:, 2] > -12.0)) | ((c[:, 2] < -9.0) & (c[:, 0] < 6.0)))
    # Hem: the bottom edge and opening rim get the hem role (a trim band when it differs).
    c = _centroids(m)
    if roles["hem"] not in ("same", roles["cloth"]):
        rim = (c[:, 2] < -16.0) | ((np.abs(opening(c)) < 1.2) & (c[:, 0] > 5.0))
        _slot_where(m, rim & (m.face_slots == m.slot_names.index(roles["cloth"])), roles["hem"])
    return part(m, rng, variation=0.5) if False else m


COIF = {"voxel": 0.7, "thickness": 1.1}


@piece("mail_coif", COIF, {"mail": "Metal_SteelBare", "edge": "Leather_Oiled"},
       "H-07 mail coif: a close shell (+1.0) over head and neck with a 14 x 18 face opening, flaring onto the shoulders")
@_colourways
def mail_coif(p, roles, rng):
    env = _envelope(p["thickness"] + 0.25)
    outer = sdf.union(env, _drape(p["thickness"] + 0.25, -16.5, -4.0, 13.0, half_x=15.0), k=2.5)
    outer = sdf.intersect(outer, sdf.plane((0, 0, -1), 19.0))

    def opening(q):
        rel = q - np.array([8.0, 0.0, -3.0])
        e = np.sqrt((rel[:, 1] / 7.0) ** 2 + (rel[:, 2] / 9.0) ** 2) - 1.0
        return np.maximum(e * 4.0, -(q[:, 0] - 3.0))
    cut = sdf.SDF(opening, (np.array([-4.0, -9.0, -14.0]), np.array([20.0, 9.0, 8.0])))
    m = _shell_mesh(outer, p["thickness"], p["voxel"], roles["mail"], roles["mail"], cut=cut,
                    bounds=(np.array([-24.0, -20.0, -21.0]), np.array([16.0, 20.0, 15.0])), lining_ao=0.3,
                    hidden=lambda c: opening(c) > 1.5)
    c = _centroids(m)
    rim = np.abs(opening(c)) < 1.0
    _slot_where(m, rim, roles["edge"])
    return m


WIMPLE = {"voxel": 0.9, "veil": True, "cap": False, "thickness": 1.35}


@piece("wimple", WIMPLE, {"linen": "Cloth_Linen", "veil": "Cloth_CharcoalWool", "band": "Cloth_Linen"},
       "H-09 wimple and veil (or a close coif cap tied under the chin): linen framing the face, a veil to the shoulders")
@_colourways
def wimple(p, roles, rng):
    n = Noise(int(rng.integers(1 << 30)))
    if p["cap"]:
        env = _envelope(p["thickness"] + 0.55)
        hem = sdf.SDF(lambda q: np.maximum(q[:, 2] - 20.0, -(q[:, 2] - (2.5 - 7.5 * smoothstep(0.0, -10.0, q[:, 0])))) * 1.0,
                      (np.full(3, -40.0), np.full(3, 40.0)))
        cap = sdf.intersect(sdf.union(env, sdf.ellipsoid((11.0, 9.4, 11.0), (-1.6, 0, 2.6)), k=1.5), hem)
        cap = sdf.SDF(cap.fn, cap.bounds)
        cap = cap.displace(lambda q: 0.3 * n.fbm3(q, 1.0 / 5.0, 3), 0.4)
        m = _shell_mesh(cap, p["thickness"], p["voxel"], roles["linen"], roles["linen"], lining_ao=0.3,
                        hidden=lambda c: c[:, 2] > -2.0)
        frill = [(np.array([[7.5 * math.cos(a) - 1.0, 8.6 * math.sin(a), 2.5 + 0.4 * math.sin(6 * a)] for a in np.linspace(-1.9, 1.9, 40)]), 0.6)]
        parts = [m, _mesh(segments(frill, k=0.3), 0.35, roles["band"])]
        for s in (-1, 1):
            tie = [(-0.5, s * 8.6, 0.0), (1.5, s * 7.9, -6.0), (5.0, s * 5.5, -11.5), (7.0, s * 1.0, -13.0)]
            parts.append(tube(tie, 0.35, roles["band"], sides=5, samples=4))
        return merge(parts)
    env = _envelope(p["thickness"] + 0.25)
    # Wimple: wraps chin, jaw and neck; the face shows from the brow to the lower lip.
    w = sdf.union(env, _drape(p["thickness"] + 0.25, -15.0, -5.0, 11.5, half_x=14.0), k=2.5)
    w = sdf.intersect(w, sdf.plane((0, 0, -1), 18.0))

    def face_open(q):
        rel = q - np.array([9.0, 0.0, -1.0])
        e = np.sqrt((rel[:, 1] / 5.6) ** 2 + (rel[:, 2] / 6.6) ** 2) - 1.0
        return np.maximum(e * 4.0, -(q[:, 0] - 2.0))
    cut = sdf.SDF(face_open, (np.array([0.0, -8.0, -9.0]), np.array([20.0, 8.0, 7.0])))
    parts = [_shell_mesh(w, p["thickness"], p["voxel"], roles["linen"], roles["linen"], cut=cut, lining_ao=0.3,
                         bounds=(np.array([-22.0, -20.0, -20.0]), np.array([16.0, 20.0, 15.0])),
                         hidden=lambda c: (face_open(c) > 1.5) & (c[:, 2] < 2.0))]
    if p["veil"]:
        veil = sdf.union(_envelope(2.0), _drape(2.0, -18.0, -2.0, 14.0, half_x=15.0, back_only=True), k=2.5)
        veil = veil.displace(lambda q: 0.5 * n.fbm3(q * [1, 1, 0.3], 1.0 / 7.0, 3), 0.6)
        keep = sdf.SDF(lambda q: np.maximum(q[:, 0] - 5.5, -(q[:, 2] + 22.0)), (np.full(3, -40.0), np.full(3, 40.0)))
        veil = sdf.intersect(veil, keep)
        parts.append(_shell_mesh(veil, p["thickness"], p["voxel"], roles["veil"], roles["veil"], lining_ao=0.25,
                                 hidden=lambda c: c[:, 0] < 3.0,
                                 bounds=(np.array([-26.0, -22.0, -24.0]), np.array([10.0, 22.0, 16.0]))))
        band = [(np.array([[1.0 + 9.6 * math.cos(a), 9.4 * math.sin(a), 5.0 + 1.2 * math.cos(a)] for a in np.linspace(-1.75, 1.75, 30)]), 0.75)]
        parts.append(_mesh(segments(band, k=0.2), 0.35, roles["band"]))
    return merge(parts)


KERCHIEF = {"voxel": 0.55, "tails": 20.0, "plume": False, "thickness": 0.85}


@piece("kerchief", KERCHIEF, {"cloth": "Cloth_Navy", "plume": "Cloth_SootCanvas"},
       "H-10 kerchief or head-wrap: a cloth cap knotted at the back with two tails (the pirate variant adds a 20 cm black plume)")
@_colourways
def kerchief(p, roles, rng):
    n = Noise(int(rng.integers(1 << 30)))
    env = _envelope(p["thickness"] + 0.6)
    cap = sdf.union(env, sdf.ellipsoid((11.3, 9.7, 11.3), (-1.4, 0, 2.4)), k=1.5)

    def hem(q):
        line = 5.0 - 10.0 * smoothstep(4.0, -10.0, q[:, 0])          # brow at the front, nape at the back
        return np.maximum(line - q[:, 2], q[:, 2] - 16.0)
    cap = sdf.intersect(cap, sdf.SDF(hem, (np.full(3, -40.0), np.full(3, 40.0))))
    cap = cap.displace(lambda q: 0.35 * n.fbm3(q, 1.0 / 4.0, 3), 0.4)
    knot_c = np.array([-13.2, 0.0, -0.5])
    knot = sdf.union(sdf.ellipsoid((2.6, 3.2, 2.4), knot_c), sdf.ellipsoid((1.8, 2.2, 1.8), knot_c + [-1.0, -2.2, 0.6]), k=1.0)
    m = _shell_mesh(cap, p["thickness"], p["voxel"], roles["cloth"], roles["cloth"], lining_ao=0.3,
                    bounds=(np.array([-16.0, -13.0, -9.0]), np.array([14.0, 13.0, 16.0])), hidden=lambda c: c[:, 2] > -100.0)
    parts = [m, _mesh(sdf.subtract(knot, mannequin_sdf(0.1)), 0.4, roles["cloth"])]
    for s in (-1, 1):
        L = p["tails"] * (1.0 if s > 0 else 0.85)
        path = pm.catmull_rom(np.array([knot_c + [-1.0, s * 1.0, -0.5], knot_c + [-2.6, s * 3.0, -L * 0.35],
                                        knot_c + [-3.8, s * 3.6, -L * 0.7], knot_c + [-4.6, s * 4.4, -L]]), 5)
        u = np.linspace(0, 1, len(path))
        rib = pm.loft(path, pm.rounded_rect(4.0, 0.35, 0.15, 2), scale=np.stack([1.0 - 0.45 * u, np.ones_like(u)], 1),
                      up=(1.0, 0.0, 0.0), slot=roles["cloth"], crease_deg=60.0)
        parts.append(rib)
    if p["plume"]:
        from .gear_headwear import _plume
        base = knot_c + [0.5, 1.5, 2.0]
        parts.append(_plume([base, base + [-2.0, 1.0, 7.0], base + [-8.0, 1.5, 15.0], base + [-15.0, 1.0, 19.0]], 22.0, 4.5, roles["plume"], rng))
    return merge(parts)


SCARF = {"voxel": 0.55, "tails": 14.0, "thickness": 0.85}


@piece("face_scarf", SCARF, {"cloth": "Cloth_CharcoalWool"},
       "H-12 face scarf: covers the nose to the chin and wraps the neck, knotted at the back")
@_colourways
def face_scarf(p, roles, rng):
    n = Noise(int(rng.integers(1 << 30)))
    env = _envelope(p["thickness"] + 0.6)
    s = sdf.union(env, round_cone((-2.5, 0, -7.0), (-3.0, 0, -15.0), 8.0, 10.0), k=3.0)

    def band(q):
        top = 0.4 - 6.5 * smoothstep(8.0, -6.0, q[:, 0])        # over the nose bridge in front, under the ears behind
        bottom = -14.5 + 1.5 * smoothstep(8.0, -6.0, q[:, 0])
        return np.maximum(q[:, 2] - top, bottom - q[:, 2])
    s = sdf.intersect(s, sdf.SDF(band, (np.full(3, -40.0), np.full(3, 40.0))))
    s = s.displace(lambda q: 0.45 * n.fbm3(q * [1, 1, 2.0], 1.0 / 4.5, 3), 0.5)
    m = _shell_mesh(s, p["thickness"], p["voxel"], roles["cloth"], roles["cloth"], lining_ao=0.25, hidden=lambda c: c[:, 2] > -11.0,
                    bounds=(np.array([-17.0, -15.0, -17.0]), np.array([15.0, 15.0, 3.0])))
    knot_c = np.array([-12.6, 0.0, -6.5])
    parts = [m, _mesh(sdf.subtract(sdf.ellipsoid((2.0, 2.6, 1.9), knot_c), mannequin_sdf(0.1)), 0.4, roles["cloth"])]
    for k in (-1, 1):
        path = pm.catmull_rom(np.array([knot_c + [-0.8, k * 0.8, -0.5], knot_c + [-2.4, k * 2.0, -6.0], knot_c + [-2.2, k * 2.8, -p["tails"]]]), 5)
        u = np.linspace(0, 1, len(path))
        parts.append(pm.loft(path, pm.rounded_rect(3.4, 0.3, 0.12, 2), scale=np.stack([1.0 - 0.4 * u, np.ones_like(u)], 1),
                             up=(1.0, 0.0, 0.0), slot=roles["cloth"], crease_deg=60.0))
    return merge(parts)


MASK = {"voxel": 0.5, "thickness": 0.75}


@piece("iron_mask", MASK, {"iron": "Metal_SteelBlackened", "edge": "Metal_SteelBare", "strap": "Leather_Oiled", "dark": "Metal_IronCast"},
       "H-12 blank iron mask: a smooth face plate with a crescent cut across the eyes, worn on a strap")
@_colourways
def iron_mask(p, roles, rng):
    E = sdf.ellipsoid
    env = _envelope(1.2)
    plate = env

    def region(q):
        e = np.sqrt((q[:, 1] / 8.3) ** 2 + ((q[:, 2] + 1.5) / 11.0) ** 2) - 1.0
        return np.maximum(e * 4.0, -(q[:, 0] - 2.5))
    plate = sdf.intersect(plate, sdf.SDF(region, (np.array([-5.0, -10.0, -14.0]), np.array([20.0, 10.0, 12.0]))))
    # Crescent cut: a wide arc over the eyes (outer circle minus an offset inner circle).
    def crescent(q):
        yz = q[:, [1, 2]]
        outer = np.linalg.norm(yz - [0.0, -5.0], axis=1) - 7.0
        inner = np.linalg.norm(yz - [0.0, -7.4], axis=1) - 7.0
        d = np.maximum(outer, -inner)
        return np.maximum(d, np.maximum(-(q[:, 2] - (-2.5)), -(q[:, 0] - 3.0)))
    cut = sdf.SDF(crescent, (np.array([3.0, -8.0, -1.0]), np.array([20.0, 8.0, 6.0])))
    m = _shell_mesh(plate, p["thickness"], p["voxel"], roles["iron"], roles["dark"], cut=cut, lining_ao=0.05,
                    bounds=(np.array([1.0, -11.0, -15.0]), np.array([16.0, 11.0, 11.0])))
    parts = [m]
    strap = np.array([[2.0 + 8.6 * math.cos(a) - 1.4 * (math.cos(a) < 0), 9.5 * math.sin(a), 3.0] for a in np.linspace(0.75 * math.pi, 1.25 * math.pi + 2 * math.pi * 0, 2)])
    t = np.linspace(-2.1, 2.1, 40) + math.pi
    ring = np.stack([-1.2 + 11.0 * np.cos(t), 9.6 * np.sin(t), np.full_like(t, 3.0)], 1)
    parts.append(pm.loft(ring, pm.rounded_rect(0.35, 2.2, 0.12, 2), slot=roles["strap"], caps=True))
    return merge(parts)


RESP = {"voxel": 0.55, "canister_r": 2.5, "canister_len": 7.0}


@piece("respirator", RESP, {"leather": "Leather_Oiled", "brass": "Metal_Brass", "copper": "Metal_Copper", "glass": "Glass_Leaded"},
       "H-17 respirator half-mask: a leather snout over nose and mouth with two brass canisters, strapped round the head")
@_colourways
def respirator(p, roles, rng):
    E = sdf.ellipsoid
    env = _envelope(1.0)
    snout = sdf.union(env, E((6.5, 7.2, 6.0), (9.5, 0.0, -5.0)), round_cone((10.0, 0, -4.5), (14.5, 0, -6.0), 4.2, 2.6), k=2.0)

    def region(q):
        top = 0.6 - 6.0 * smoothstep(7.0, -2.0, q[:, 0])
        return np.maximum(np.maximum(q[:, 2] - top, -(q[:, 2] + 11.0)), -(q[:, 0] - 3.5))
    snout = sdf.intersect(snout, sdf.SDF(region, (np.full(3, -40.0), np.full(3, 40.0))))
    m = _shell_mesh(snout, 0.8, p["voxel"], roles["leather"], roles["leather"], lining_ao=0.1,
                    bounds=(np.array([2.0, -11.0, -13.0]), np.array([19.0, 11.0, 2.0])))
    parts = [m]
    grille = pm.lathe([[0, 0], [2.0, 0], [2.0, 0.8], [1.6, 1.0], [0, 1.0]], 16, slot=roles["brass"],
                      modulate=lambda tt, zz, rr: 1.0 - 0.06 * (np.cos(tt * 10) > 0.5) * (rr > 1.0))
    parts.append(place(grille, (14.4, 0.0, -6.2), (1.0, 0.0, -0.25), (0, 0, 1)))
    for s in (-1, 1):
        base = np.array([11.5, s * 4.6, -6.8])
        axis = np.array([0.55, s * 0.75, -0.35])
        axis /= np.linalg.norm(axis)
        R, L = p["canister_r"], p["canister_len"]
        can = pm.lathe([[0, 0], [R * 0.6, 0], [R * 0.75, 0.8], [R, 1.2], [R, L - 1.2], [R * 0.95, L - 0.5], [R * 0.55, L], [0, L]], 16,
                       slot=roles["brass"], modulate=lambda tt, zz, rr: 1.0 + 0.04 * (np.abs(zz - L * 0.5) < 0.6))
        parts.append(place(can, base, axis, (0, 0, 1)))
        cap = pm.lathe([[0, 0], [R * 0.7, 0], [R * 0.7, 0.4], [0, 0.4]], 14, slot=roles["copper"])
        parts.append(place(cap, base + axis * L, axis, (0, 0, 1)))
    t = np.linspace(-2.4, 2.4, 44) + math.pi
    for z, tilt in ((-4.0, 0.0), (2.0, 0.0)):
        ring = np.stack([-1.0 + 10.8 * np.cos(t), 9.3 * np.sin(t), np.full_like(t, z) + 1.5 * np.cos(t)], 1)
        parts.append(pm.loft(ring, pm.rounded_rect(0.3, 1.8, 0.1, 2), slot=roles["leather"], caps=True))
    return merge(parts)


AVIATOR = {"voxel": 0.55, "goggles": True, "flaps": True, "thickness": 0.85}


@piece("aviator_cap", AVIATOR, {"leather": "Leather_Umber", "lining": "Fur_Underfur", "brass": "Metal_Brass", "lens": "Glass_Leaded",
                                "strap": "Leather_Oiled"},
       "H-16 aviator cap with ear flaps and goggles pushed up onto the brow (lenses Glass_Leaded or Glow_Aether)")
@_colourways
def aviator_cap(p, roles, rng):
    env = _envelope(p["thickness"] + 0.25)
    cap = sdf.union(env, sdf.ellipsoid((11.4, 9.8, 11.4), (-1.4, 0, 2.5)), k=1.5)

    def hem(q):
        front = 5.3
        flap = -9.5 * np.exp(-((np.abs(q[:, 1]) - 8.0) ** 2) / 8.0) * smoothstep(5.0, 0.0, np.abs(q[:, 0] + 0.5))
        line = front - 9.0 * smoothstep(3.0, -9.0, q[:, 0]) + flap
        return np.maximum(line - q[:, 2], q[:, 2] - 16.0)
    cap = sdf.intersect(cap, sdf.SDF(hem, (np.full(3, -40.0), np.full(3, 40.0))))
    m = _shell_mesh(cap, p["thickness"], p["voxel"], roles["leather"], roles["lining"], lining_ao=0.35,
                    bounds=(np.array([-15.0, -13.0, -14.0]), np.array([14.0, 13.0, 16.0])), hidden=lambda c: c[:, 2] > 2.0)
    parts = [m]
    if p["goggles"]:
        for s in (-1, 1):
            c = np.array([9.0, s * 3.6, 7.2])
            axis = np.array([0.75, s * 0.2, 0.65])
            cup = pm.lathe([[2.4, 0.0], [2.5, 1.5], [2.3, 3.0], [2.0, 3.0], [2.0, 2.7], [0.0, 2.7]], 18, slot=roles["brass"])
            parts.append(place(cup, c, axis, (0, 0, 1)))
            lens = pm.lathe([[2.0, 0.0], [1.6, 0.3], [0.0, 0.45]], 16, slot=roles["lens"])
            parts.append(part(place(lens, c + axis / np.linalg.norm(axis) * 2.75, axis, (0, 0, 1)), rng, ao=1.0))
        t = np.linspace(-1.9, 1.9, 40)
        band = np.stack([-0.8 + 11.4 * np.cos(t), 10.4 * np.sin(t), 6.6 - 1.2 * np.cos(t)], 1)
        parts.append(pm.loft(band, pm.rounded_rect(0.35, 2.0, 0.12, 2), slot=roles["strap"], caps=True))
        bridge = [(10.0, -1.6, 7.6), (10.6, 0.0, 7.9), (10.0, 1.6, 7.6)]
        parts.append(tube(bridge, 0.4, roles["brass"], sides=6, samples=3))
    if p["flaps"]:
        for s in (-1, 1):
            strap = [(0.5, s * 9.0, -7.0), (3.0, s * 7.6, -11.0), (6.0, s * 4.6, -13.0)]
            parts.append(tube(strap, 0.45, roles["strap"], sides=5, samples=3))
            buckle = pm.bevel_box((1.4, 0.4, 1.4), 0.15, 1, slot=roles["brass"], center=(0, 0, 0))
            parts.append(place(buckle, (0.5, s * 9.3, -7.0), (0, s, 0), (1, 0, 0)))
    return merge(parts)


MONOCLE = {"side": 1.0}


@piece("monocle", MONOCLE, {"brass": "Metal_Brass", "lens": "Glow_Aether", "strap": "Leather_Oiled"},
       "H-16 single monocle goggle over the right eye on a head strap")
@_colourways
def monocle(p, roles, rng):
    s = p["side"]
    c = np.array([10.2, s * 3.2, 0.4])
    axis = np.array([1.0, s * 0.1, 0.0])
    cup = pm.lathe([[2.5, 0.0], [2.6, 1.0], [2.4, 2.6], [2.1, 2.6], [2.1, 2.3], [0.0, 2.3]], 20, slot=roles["brass"],
                   modulate=lambda tt, zz, rr: 1.0 + 0.05 * (np.abs(zz - 1.2) < 0.3))
    parts = [place(cup, c, axis, (0, 0, 1))]
    lens = pm.lathe([[2.1, 0.0], [1.7, 0.35], [0.0, 0.5]], 18, slot=roles["lens"])
    parts.append(part(place(lens, c + axis * 2.35, axis, (0, 0, 1)), rng, ao=1.0))
    ring = pm.lathe([[2.7, -0.3], [3.1, -0.2], [3.1, 0.4], [2.7, 0.5]], 20, slot=roles["brass"])
    parts.append(place(ring, c + axis * 1.4, axis, (0, 0, 1)))
    t = np.linspace(-2.3, 2.3, 44) + math.pi
    band = np.stack([-0.6 + 11.6 * np.cos(t), 9.9 * np.sin(t), np.full_like(t, 1.2) + 1.5 * np.cos(t)], 1)
    parts.append(pm.loft(band, pm.rounded_rect(0.35, 1.8, 0.12, 2), slot=roles["strap"], caps=True))
    return merge(parts)
