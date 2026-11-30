"""Skinned garments fitted to the mannequin: kind "garment" (writes skinned .glb, not static meshes).

A garment is an offset shell of a body region, built as a field on a voxel grid around the body
in its bind pose (Unreal component space: +Y front, +X the character's left, Z up, cm):

    F(p) = blur(d_body(p)) - thickness(p) - folds(p),   then cut by the garment's half-spaces

d_body is the signed distance to the mannequin's surface (dense surface samples, sign from their
normals); the Gaussian blur takes the mannequin's muscle definition out of the cloth, the
thickness can grow toward a hem (a flare), and each cut (neckline, cuffs, hem, waist, boot top)
gets a raised rolled bead. Surface nets mesh F; the vertices are projected onto the zero level,
then pushed out wherever the blur brought them closer to the body than the minimum offset.

Skin weights come from the closest point on the body's surface (barycentric over the triangle's
eight influences each), are smoothed over the garment's edge graph, cut to the top eight and
renormalised; below the crotch they blend toward the pelvis near the centre lines so a skirt
panel never tears between the legs. The garment keeps the body's skeleton exactly (see
skinning.write_skinned_glb), so Unreal imports it on SK_Mannequin.

Spec (specs/garments/*.json):

    {"kind": "garment", "name": "Undersuit_Linen", "kit": "Garments", "seed": 3,
     "params": {"bodies": ["Manny", "Quinn"], "body_split": true,
                "pieces": [{"name": "Tunic", "type": "tunic", "slot": "Cloth_Linen", ...}, ...]}}

Writes <art root>/Source/Design/Garments/<Body>/SKM_Garment_<Body>_<Name>.glb (and
SKM_SGBody_<Body>.glb: the mannequin with one material slot per body region, so the game can
hide what a garment covers with ShowMaterialSection) plus Garments/manifest.json, and preview
renders posed in the idle clip. CLI: python3 -m sgde.generators.garment [spec ...] [--no-preview]
"""
import argparse
import copy
import hashlib
import json
import math
import sys
import time
from pathlib import Path

import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree

from .. import paths
from ..mesh import Mesh, merge, smoothstep
from ..mesher import surface_nets
from ..noise import Noise
from . import deep_merge, generator

UE_DIR = "/ShadowGodsArt/Meshes/Garments"

# Body regions (material slots of SKM_SGBody_<Body>) by bone.
REGIONS = {
    "Body_Head": ("head",),
    "Body_Neck": ("neck_01", "neck_02"),
    "Body_Torso": ("spine_01", "spine_02", "spine_03", "spine_04", "spine_05", "clavicle_l", "clavicle_r"),
    "Body_Pelvis": ("pelvis", "root"),
    "Body_UpperArms": ("upperarm_l", "upperarm_r", "upperarm_twist_01_l", "upperarm_twist_02_l",
                       "upperarm_twist_01_r", "upperarm_twist_02_r"),
    "Body_Forearms": ("lowerarm_l", "lowerarm_r", "lowerarm_twist_01_l", "lowerarm_twist_02_l",
                      "lowerarm_twist_01_r", "lowerarm_twist_02_r"),
    "Body_Hands": ("hand_l", "hand_r"),        # plus every finger bone (see _region_of)
    "Body_Thighs": ("thigh_l", "thigh_r", "thigh_twist_01_l", "thigh_twist_02_l", "thigh_twist_01_r", "thigh_twist_02_r"),
    "Body_Shins": ("calf_l", "calf_r", "calf_twist_01_l", "calf_twist_02_l", "calf_twist_01_r", "calf_twist_02_r"),
    "Body_Feet": ("foot_l", "foot_r", "ball_l", "ball_r"),
}
REGION_NAMES = list(REGIONS)
FINGERS = ("thumb", "index", "middle", "ring", "pinky")

PIECE_DEFAULTS = {
    "tunic": {"slot": "Cloth_Linen", "offset": 1.25, "hem_offset": 2.6, "hem_z": 89.0, "flare_height": 16.0,
              "neck_radius": 8.6, "bead": 0.45, "folds": 0.25, "voxel": 1.25, "blur": 1.6,
              "cuff_at": 1.02},
    "trousers": {"slot": "Cloth_CharcoalWool", "offset": 0.75, "waist_z": 100.0, "bead": 0.2, "folds": 0.3,
                 "voxel": 1.1, "blur": 1.4, "ankle_above": -1.2},
    "boots": {"slot": "Leather_Oiled", "offset": 1.35, "top_z": 38.0, "cuff": 0.9, "sole": 0.8, "folds": 0.2,
              "voxel": 0.8, "blur": 1.0},
    "robe_skirt": {"slot": "Cloth_Violet", "offset": 1.6, "top_z": 104.0, "hem_z": 8.0, "flare": 0.12,
                   "bead": 0.5, "folds": 0.9, "voxel": 1.25, "blur": 1.8},
}
GARMENT_DEFAULTS = {"bodies": ["Manny", "Quinn"], "body_split": True, "pieces": [], "preview": True}


# ------------------------------------------------------------------------------------ body

class BodyField:
    """Signed distance to a body (dense surface samples, sign by the nearest samples' normals)."""

    def __init__(self, body, spacing=0.45):
        self.body = body
        mesh = body.mesh.copy()
        mesh.compute_normals()   # smooth across UV seams
        self.mesh = mesh
        pts, nrm = _surface_samples(mesh, spacing)
        self.points = pts
        self.normals = nrm
        self.tree = cKDTree(pts)

    def distance(self, p, k=4):
        p = np.asarray(p, np.float64)
        d, i = self.tree.query(p, k=k, workers=-1)
        q = self.points[i]
        n = self.normals[i]
        side = np.einsum("nkj,nkj->nk", p[:, None, :] - q, n)
        w = 1.0 / np.maximum(d, 1e-3)
        sign = np.sign((side * w).sum(axis=1))
        sign[sign == 0] = 1.0
        return d[:, 0] * sign


def _surface_samples(mesh, spacing):
    p, f = mesh.positions, mesh.faces
    fn, area = mesh.face_normals()
    per = np.maximum(1, np.ceil(area / (spacing * spacing))).astype(np.int64)
    tri = np.repeat(np.arange(len(f)), per)
    rng = np.random.default_rng(5)
    r1 = np.sqrt(rng.random(len(tri)))
    r2 = rng.random(len(tri))
    wa, wb, wc = 1 - r1, r1 * (1 - r2), r1 * r2
    pts = p[f[tri, 0]] * wa[:, None] + p[f[tri, 1]] * wb[:, None] + p[f[tri, 2]] * wc[:, None]
    nrm = mesh.normals[f[tri, 0]] * wa[:, None] + mesh.normals[f[tri, 1]] * wb[:, None] + mesh.normals[f[tri, 2]] * wc[:, None]
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-12)
    pts = np.concatenate([p, pts])
    nrm = np.concatenate([mesh.normals, nrm])
    return pts, nrm


# ------------------------------------------------------------------------------- regions

def _region_of(name):
    for region, bones in REGIONS.items():
        if name in bones:
            return region
    if name.startswith(FINGERS):
        return "Body_Hands"
    return "Body_Pelvis"


NECK_RADIUS = 8.6


def neckline_field(body, p, radius=NECK_RADIUS):
    """> 0 inside the neck zone: a vertical cylinder round the neck above a neckline plane that
    dips 2.5 cm to the front, and everything above the neck's base. Shared by the body split
    (Body_Neck) and every collar cut, so a garment's neckline always covers the torso section."""
    neck = body.bone_position("neck_01")
    x, y, z = p[:, 0], p[:, 1], p[:, 2]
    horiz = np.hypot(x - neck[0], (y - neck[1]) * 0.9)
    neck_z = neck[2] - 4.5 - 2.5 * smoothstep(0.0, 8.0, y - neck[1])
    collar = np.minimum(z - neck_z, radius - horiz)
    return np.maximum(collar, z - (neck[2] + NECK_TOP))


NECK_TOP = 1.5


def face_regions(body):
    """Region index per body triangle: the region holding most of its vertices' weight; the
    neck zone (neckline_field) up to the base of the skull is Body_Neck whatever the weights."""
    region_of_joint = np.array([REGION_NAMES.index(_region_of(n)) for n in body.joint_names])
    nv = body.mesh.n_vertices
    acc = np.zeros((nv, len(REGION_NAMES)))
    for k in range(body.joints.shape[1]):
        np.add.at(acc, (np.arange(nv), region_of_joint[body.joints[:, k]]), body.weights[:, k])
    face = acc[body.mesh.faces].sum(axis=1)
    regions = np.argmax(face, axis=1)
    centroids = body.mesh.positions[body.mesh.faces].mean(axis=1)
    zone = neckline_field(body, centroids, NECK_RADIUS + 0.4) > 0
    neck = body.bone_position("neck_01")
    head, torso = REGION_NAMES.index("Body_Head"), REGION_NAMES.index("Body_Torso")
    # Torso faces in the zone are neck; head faces only behind the jaw and below the skull's base,
    # so the chin and jaw stay with the head.
    behind_jaw = (centroids[:, 1] - neck[1] < 4.0) & (centroids[:, 2] < body.bone_position("head")[2] - 1.0)
    to_neck = zone & ((regions == torso) | ((regions == head) & behind_jaw))
    regions[to_neck] = REGION_NAMES.index("Body_Neck")
    return regions


def split_body(body):
    """The body mesh with one slot per region (same vertices, weights and UVs)."""
    mesh = body.mesh.copy()
    mesh.slot_names = list(REGION_NAMES)
    mesh.face_slots = face_regions(body).astype(np.int32)
    mesh.colors = np.tile(np.array([1.0, 0.0, 0.5, 0.0]), (mesh.n_vertices, 1))
    return mesh


# ------------------------------------------------------------------------------- garments

class Landmarks:
    def __init__(self, body):
        self.b = body

    def p(self, bone):
        return self.b.bone_position(bone)


def _limb_cut(p, start, end, at, radius):
    """Half-space field cutting a limb at fraction `at` from start to end: > 0 beyond the cut,
    only within `radius` of the limb's axis (elsewhere -inf, i.e. no cut)."""
    axis = end - start
    length = np.linalg.norm(axis)
    axis = axis / length
    cut = start + axis * (length * at)
    along = (p - cut) @ axis
    rel = p - start
    t = rel @ axis
    radial = np.linalg.norm(rel - np.outer(t, axis), axis=1)
    near = (radial < radius) & (t > length * 0.2)
    return np.where(near, along, -1e3), cut, axis


def _bead(dist_to_cut, width, height):
    """A rolled hem: extra thickness close to a cut."""
    return height * np.exp(-(np.maximum(dist_to_cut, 0.0) / width) ** 2)


def garment_field(kind, prm, body, field, lo, voxel, dims, seed):
    """F on the grid (negative inside the garment) and the per-point minimum offset."""
    nx, ny, nz = dims
    xs = lo[0] + np.arange(nx) * voxel
    ys = lo[1] + np.arange(ny) * voxel
    zs = lo[2] + np.arange(nz) * voxel
    g = np.stack(np.meshgrid(xs, ys, zs, indexing="ij"), -1).reshape(-1, 3)
    d = field.distance(g).reshape(dims)
    d = np.clip(d, -6.0, 12.0)
    if prm.get("blur", 0) > 0:
        d = ndimage.gaussian_filter(d, prm["blur"] / voxel, mode="nearest")
    d = d.reshape(-1)
    L = Landmarks(body)
    noise = Noise(seed)
    cuts = []           # (field: >0 removes, bead width, bead height)
    thick = np.full(len(g), prm["offset"])
    folds = np.zeros(len(g))
    x, y, z = g[:, 0], g[:, 1], g[:, 2]
    if kind == "tunic":
        neck = L.p("neck_01")
        # Neckline: the neck zone the body split calls Body_Neck, so the torso is fully covered.
        # (1.2 cm into the zone, so the boundary vertices of the torso section are covered too).
        cuts.append((neckline_field(body, g, prm["neck_radius"]) - 1.2, 1.0, prm["bead"]))
        cuts.append((np.minimum(z - (neck[2] - 2.3), (y - neck[1]) - 7.0), 0.5, 0.0))   # clear of the chin
        for side in ("l", "r"):
            f, cut, axis = _limb_cut(g, L.p(f"lowerarm_{side}"), L.p(f"hand_{side}"), prm.get("cuff_at", 0.97), 9.0)
            cuts.append((f, 1.0, prm["bead"] * 1.4))
            # Folds where the sleeve bunches above the cuff and at the elbow.
            along = (g - L.p(f"lowerarm_{side}")) @ axis
            near = np.exp(-((g - L.p(f"lowerarm_{side}")) ** 2).sum(1) / 60.0)
            folds += near * np.sin(along * 1.3 + noise.noise3(x * 0.1, y * 0.1, z * 0.1) * 2.0)
        hem = prm["hem_z"] - z
        cuts.append((hem, 1.2, prm["bead"]))
        flare = smoothstep(prm["hem_z"] + prm["flare_height"], prm["hem_z"], z)
        thick = thick + (prm["hem_offset"] - prm["offset"]) * flare
        # Waist folds under a belt line.
        folds += np.exp(-((z - 101.0) / 4.0) ** 2) * np.sin(np.arctan2(y, x) * 9.0 + noise.noise3(x * 0.07, y * 0.07, z * 0.07) * 3.0)
    elif kind == "trousers":
        waist = prm["waist_z"]
        cuts.append((z - waist, 1.0, prm["bead"] * 1.5))
        ankle_z = min(L.p("foot_l")[2], L.p("foot_r")[2]) + prm.get("ankle_above", 3.0)
        cuts.append((ankle_z - z, 0.8, prm["bead"]))
        for side in ("l", "r"):
            knee = L.p(f"calf_{side}")
            folds += np.exp(-((g - knee) ** 2).sum(1) / 70.0) * np.sin((z - knee[2]) * 1.2 + noise.noise3(x * 0.1, y * 0.1, z * 0.1) * 2.5)
        cuts.append((np.abs(x) - 24.0, 0.5, 0.0))         # arms and hands stay out
        folds += np.exp(-((z - 88.0) / 5.0) ** 2) * noise.noise3(x * 0.15, y * 0.15, z * 0.05)
    elif kind == "boots":
        top = prm["top_z"]
        cuts.append((z - top, 1.4, prm["cuff"]))
        cuts.append((np.abs(x) - 30.0, 0.5, 0.0))
        cuts.append((-1.5 - z, 0.5, 0.0))
        # A welted sole: thicker and squared off in the lowest 2.5 cm.
        sole = smoothstep(3.0, 0.5, z)
        thick = thick + prm["sole"] * sole
        for side in ("l", "r"):
            ankle = L.p(f"foot_{side}")
            folds += np.exp(-((g - ankle - [0, 2.0, 4.0]) ** 2).sum(1) / 40.0) * np.sin((z - ankle[2]) * 1.6)
    elif kind == "robe_skirt":
        # A skirt that hangs from the hips and stands off the legs: offset grows with the drop.
        top = prm["top_z"]
        cuts.append((z - top, 1.0, prm["bead"]))
        cuts.append((prm["hem_z"] - z, 1.2, prm["bead"]))
        # Bridge the legs: the body's distance united with an elliptical cone hanging from the
        # hips and widening to the hem, so the cloth spans the gap between the legs.
        hips = L.p("pelvis")
        drop = np.clip(top - z, 0.0, None)
        rx = 19.0 + prm["flare"] * drop
        ry = 15.0 + prm["flare"] * drop
        cy = hips[1] + 1.0
        cone = (np.hypot((x - hips[0]) / rx, (y - cy) / ry) - 1.0) * np.minimum(rx, ry)
        d = np.minimum(d, np.where(z < top, cone, 1e3))
        theta = np.arctan2(y - cy, x - hips[0])
        folds += smoothstep(top - 15.0, prm["hem_z"], z) * np.sin(theta * 9.0 + noise.noise3(x * 0.04, y * 0.04, z * 0.015) * 2.5)
    F = d - thick - prm.get("folds", 0.0) * folds
    for cut, width, height in cuts:
        if height > 0:
            F = F - _bead(-cut, width, height) * (cut < 0.5)
        F = np.maximum(F, cut)
    return F.reshape(dims).astype(np.float32), thick


def _interp(values, lo, voxel):
    def f(p):
        q = ((np.asarray(p) - lo) / voxel).T
        return ndimage.map_coordinates(values, q, order=1, mode="nearest")
    return f


MANNY_PELVIS_Z = 95.9


def fit_params(kind, prm, body):
    """Heights tied to the hips (tunic hem, trouser waist, skirt top) are written for Manny;
    move them with this body's pelvis."""
    out = dict(prm)
    shift = body.bone_position("pelvis")[2] - MANNY_PELVIS_Z
    for key in {"tunic": ("hem_z",), "trousers": ("waist_z",), "robe_skirt": ("top_z",)}.get(kind, ()):
        out[key] = prm[key] + shift
    return out


def build_garment(body, field, kind, prm, seed=0):
    """A garment Mesh (bind pose, CS) with skin joints/weights (N, 8)."""
    prm = fit_params(kind, prm, body)
    voxel = float(prm["voxel"])
    lo, hi = _garment_bounds(kind, prm, body)
    dims = tuple(int(math.ceil((h - l) / voxel)) + 1 for l, h in zip(lo, hi))
    values, _ = garment_field(kind, prm, body, field, lo, voxel, dims, seed)
    positions, faces = surface_nets(values, lo, voxel)
    if not len(faces):
        raise RuntimeError(f"{kind}: empty garment")
    F = _interp(values, lo, voxel)
    h = voxel * 0.5
    for _ in range(3):
        v = F(positions)
        grad = np.stack([(F(positions + e) - F(positions - e)) / (2 * h) for e in np.eye(3) * h], 1)
        g2 = np.maximum((grad ** 2).sum(1), 1e-9)
        step = (v / g2)[:, None] * grad
        n = np.linalg.norm(step, axis=1, keepdims=True)
        positions = positions - step * np.minimum(1.0, 0.5 * voxel / np.maximum(n, 1e-9))
    grad = np.stack([(F(positions + e) - F(positions - e)) / (2 * h) for e in np.eye(3) * h], 1)
    normals = grad / np.maximum(np.linalg.norm(grad, axis=1, keepdims=True), 1e-12)
    mesh = Mesh(positions, faces, normals=normals, slot=prm["slot"])
    mesh.remove_degenerate(voxel * voxel * 1e-5)
    mesh.remove_unused()
    _keep_largest(mesh)
    # Never closer to the body than 60% of the offset (the blur pulls cloth into hollows).
    # Only the shell is pushed, not the caps the cuts leave inside the body (their normals run
    # across the body's surface normal).
    min_off = 0.6 * prm["offset"]
    d = field.distance(mesh.positions)
    _, idx = field.tree.query(mesh.positions, k=1, workers=-1)
    facing = np.einsum("ij,ij->i", mesh.normals, field.normals[idx])
    push = np.clip(min_off - d, 0.0, 3.0) * smoothstep(0.5, 0.8, facing)
    mesh.positions = mesh.positions + field.normals[idx] * push[:, None]
    _smooth_positions(mesh, 1, 0.35)
    mesh.remove_degenerate(1e-5)
    mesh.remove_unused()
    mesh.compute_normals(70.0)
    mesh.box_uvs()
    joints, weights = transfer_weights(body, field, mesh, kind)
    _vertex_colors(mesh, kind)
    return mesh, joints, weights


def _garment_bounds(kind, prm, body):
    p = body.mesh.positions
    pad = 6.0
    if kind == "tunic":
        sel = (p[:, 2] > prm["hem_z"] - 4.0) & (p[:, 2] < body.bone_position("head")[2])
    elif kind == "trousers":
        sel = (p[:, 2] < prm["waist_z"] + 3.0) & (np.abs(p[:, 0]) < 26.0)
    elif kind == "boots":
        sel = p[:, 2] < prm["top_z"] + 3.0
    else:
        sel = (p[:, 2] < prm["top_z"] + 3.0) & (np.abs(p[:, 0]) < 30.0)
    lo = p[sel].min(0) - pad
    hi = p[sel].max(0) + pad
    if kind == "robe_skirt":
        hips = body.bone_position("pelvis")
        reach = 19.0 + prm["flare"] * (prm["top_z"] - prm["hem_z"]) + 4.0
        lo[:2] = np.minimum(lo[:2], hips[:2] - reach)
        hi[:2] = np.maximum(hi[:2], hips[:2] + reach)
        lo[2] = prm["hem_z"] - 3.0
    return lo, hi


def _keep_largest(mesh):
    """Drop small floating islands (surface nets fragments between fingers and so on)."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    f = mesh.faces
    n = mesh.n_vertices
    rows = np.concatenate([f[:, 0], f[:, 1], f[:, 2]])
    cols = np.concatenate([f[:, 1], f[:, 2], f[:, 0]])
    graph = coo_matrix((np.ones(len(rows)), (rows, cols)), shape=(n, n))
    count, labels = connected_components(graph, directed=False)
    if count <= 1:
        return mesh
    sizes = np.bincount(labels[f[:, 0]], minlength=count)
    keep_labels = np.nonzero(sizes >= max(200, 0.02 * sizes.max()))[0]
    keep = np.isin(labels[f[:, 0]], keep_labels)
    mesh.faces = f[keep]
    mesh.face_slots = mesh.face_slots[keep]
    mesh.remove_unused()
    return mesh


def _smooth_positions(mesh, iterations, alpha):
    e, pid, npid = mesh.neighbor_pairs()
    for _ in range(iterations):
        count = np.maximum(np.bincount(pid, minlength=npid), 1)
        pos = np.stack([np.bincount(pid, weights=mesh.positions[:, k], minlength=npid) for k in range(3)], 1) / count[:, None]
        deg = np.bincount(e.reshape(-1), minlength=npid).astype(np.float64)
        acc = np.zeros_like(pos)
        for k in range(3):
            acc[:, k] = np.bincount(e[:, 0], weights=pos[e[:, 1], k], minlength=npid) + np.bincount(e[:, 1], weights=pos[e[:, 0], k], minlength=npid)
        avg = np.where(deg[:, None] > 0, acc / np.maximum(deg, 1)[:, None], pos)
        pos = pos + alpha * (avg - pos)
        mesh.positions = pos[pid]


# ---------------------------------------------------------------------------- weights

def closest_points(body_mesh, points, k=12):
    """Closest point on the body's triangles for each point: (triangle index, barycentrics)."""
    p, f = body_mesh.positions, body_mesh.faces
    centroids = p[f].mean(axis=1)
    tree = cKDTree(centroids)
    _, cand = tree.query(points, k=k, workers=-1)
    a, b, c = p[f[cand, 0]], p[f[cand, 1]], p[f[cand, 2]]
    q = np.repeat(points[:, None, :], k, axis=1)
    bary = _closest_on_triangle(q.reshape(-1, 3), a.reshape(-1, 3), b.reshape(-1, 3), c.reshape(-1, 3))
    closest = bary[:, 0:1] * a.reshape(-1, 3) + bary[:, 1:2] * b.reshape(-1, 3) + bary[:, 2:3] * c.reshape(-1, 3)
    dist = np.linalg.norm(closest - q.reshape(-1, 3), axis=1).reshape(-1, k)
    best = np.argmin(dist, axis=1)
    tri = cand[np.arange(len(points)), best]
    bc = bary.reshape(-1, k, 3)[np.arange(len(points)), best]
    return tri, bc, dist[np.arange(len(points)), best]


def _closest_on_triangle(p, a, b, c):
    """Barycentric coordinates of the closest point on triangles (a, b, c) to points p (Ericson)."""
    ab, ac, ap = b - a, c - a, p - a
    d1 = np.einsum("ij,ij->i", ab, ap)
    d2 = np.einsum("ij,ij->i", ac, ap)
    bp = p - b
    d3 = np.einsum("ij,ij->i", ab, bp)
    d4 = np.einsum("ij,ij->i", ac, bp)
    cp = p - c
    d5 = np.einsum("ij,ij->i", ab, cp)
    d6 = np.einsum("ij,ij->i", ac, cp)
    va = d3 * d6 - d5 * d4
    vb = d5 * d2 - d1 * d6
    vc = d1 * d4 - d3 * d2
    denom = np.maximum(va + vb + vc, 1e-18)
    v = vb / denom
    w = vc / denom
    out = np.stack([1 - v - w, v, w], 1)
    # Vertex regions.
    m = (d1 <= 0) & (d2 <= 0)
    out[m] = [1, 0, 0]
    m = (d3 >= 0) & (d4 <= d3)
    out[m] = [0, 1, 0]
    m = (d6 >= 0) & (d5 <= d6)
    out[m] = [0, 0, 1]
    # Edge regions.
    m = (vc <= 0) & (d1 >= 0) & (d3 <= 0)
    t = d1 / np.where(d1 - d3 == 0, 1, d1 - d3)
    out[m] = np.stack([1 - t[m], t[m], np.zeros(m.sum())], 1)
    m = (vb <= 0) & (d2 >= 0) & (d6 <= 0)
    t = d2 / np.where(d2 - d6 == 0, 1, d2 - d6)
    out[m] = np.stack([1 - t[m], np.zeros(m.sum()), t[m]], 1)
    m = (va <= 0) & ((d4 - d3) >= 0) & ((d5 - d6) >= 0)
    t = (d4 - d3) / np.where((d4 - d3) + (d5 - d6) == 0, 1, (d4 - d3) + (d5 - d6))
    out[m] = np.stack([np.zeros(m.sum()), 1 - t[m], t[m]], 1)
    return out


def dense_weights(body):
    nv = body.mesh.n_vertices
    dense = np.zeros((nv, len(body.joint_names)))
    for k in range(body.joints.shape[1]):
        np.add.at(dense, (np.arange(nv), body.joints[:, k]), body.weights[:, k])
    return dense


def transfer_weights(body, field, mesh, kind, smooth_rings=3, influences=8):
    """Skin weights for mesh vertices from the closest body points; returns (joints, weights)
    as (N, influences) arrays (int, float), rows summing to 1."""
    dense_body = dense_weights(body)
    tri, bc, _ = closest_points(body.mesh, mesh.positions)
    fv = body.mesh.faces[tri]
    w = (dense_body[fv[:, 0]] * bc[:, 0:1] + dense_body[fv[:, 1]] * bc[:, 1:2] + dense_body[fv[:, 2]] * bc[:, 2:3])
    # Smooth over the garment's (position-welded) edges.
    e, pid, npid = mesh.neighbor_pairs()
    count = np.maximum(np.bincount(pid, minlength=npid), 1)
    acc = np.zeros((npid, w.shape[1]))
    np.add.at(acc, pid, w)
    acc /= count[:, None]
    deg = np.bincount(e.reshape(-1), minlength=npid).astype(np.float64)
    for _ in range(smooth_rings):
        nb = np.zeros_like(acc)
        np.add.at(nb, e[:, 0], acc[e[:, 1]])
        np.add.at(nb, e[:, 1], acc[e[:, 0]])
        acc = np.where(deg[:, None] > 0, 0.5 * acc + 0.5 * nb / np.maximum(deg, 1)[:, None], acc)
    w = acc[pid]
    if kind == "robe_skirt":
        w = _blend_to_pelvis(body, mesh.positions, w)
    order = np.argsort(-w, axis=1)[:, :influences]
    top = np.take_along_axis(w, order, axis=1)
    top = np.where(top > 1e-4, top, 0.0)
    top /= np.maximum(top.sum(axis=1, keepdims=True), 1e-12)
    return order.astype(np.int64), top


def _blend_to_pelvis(body, positions, w):
    """Below the crotch, near the centre front and back lines, move weight from the thighs and
    calves to the pelvis so the cloth between the legs follows both."""
    crotch = 84.0
    x = positions[:, 0]
    below = smoothstep(crotch + 4.0, crotch - 8.0, positions[:, 2])
    centre = 1.0 - smoothstep(4.0, 16.0, np.abs(x))
    f = below * centre
    pelvis = np.zeros(w.shape[1])
    pelvis[body.joint("pelvis")] = 1.0
    return w * (1 - f)[:, None] + pelvis[None, :] * f[:, None]


def _vertex_colors(mesh, kind):
    ao = mesh.ambient_occlusion(4.0, steps=4, strength=1.0)
    convex = mesh.convexity(smoothing=1)
    wear = smoothstep(0.05, 0.5, convex)
    mesh.colors[:, 0] = np.clip(ao, 0, 1)
    mesh.colors[:, 1] = np.clip(wear, 0, 1)
    mesh.colors[:, 2] = 0.5
    z = mesh.positions[:, 2]
    mesh.colors[:, 3] = np.clip(1.0 - smoothstep(0.0, 28.0, z), 0, 1) * (0.9 if kind in ("boots", "trousers", "robe_skirt") else 0.0)


# ----------------------------------------------------------------------------- coverage

def coverage(body, regions, garments_values):
    """Regions (by name) whose every vertex lies inside at least one of the garments' solids.
    garments_values: list of (values, lo, voxel)."""
    p = body.mesh.positions
    inside = np.zeros(len(p), bool)
    for values, lo, voxel in garments_values:
        f = _interp(values, lo, voxel)
        q = (p - lo) / voxel
        within = (q >= 0).all(1) & (q <= np.array(values.shape) - 1).all(1)
        v = np.full(len(p), 1.0)
        v[within] = f(p[within])
        inside |= v < 0.0
    covered = []
    fr = regions
    for index, name in enumerate(REGION_NAMES):
        verts = np.unique(body.mesh.faces[fr == index])
        if len(verts) and inside[verts].all():
            covered.append(name)
    return covered


# ------------------------------------------------------------------------------- pose

def idle_matrices(body_name, body):
    """CS matrices of the body's joints in the idle clip (gear_body's data)."""
    from . import gear_body
    data = gear_body.load()
    b = data["bodies"][body_name]
    out = []
    for name in body.joint_names:
        if name in data["idle"] and name in b["bind"]:
            out.append(gear_body._idle_matrix(data, b, name))
        else:
            out.append(body.bind[body.joint(name)])
    return np.stack(out)


def pose_garment(body, mesh, joints, weights, matrices):
    skin = np.einsum("jab,jbc->jac", matrices, np.linalg.inv(body.bind))
    p = np.concatenate([mesh.positions, np.ones((mesh.n_vertices, 1))], 1)
    out = np.zeros((mesh.n_vertices, 3))
    nrm = np.zeros((mesh.n_vertices, 3))
    for k in range(joints.shape[1]):
        m = skin[joints[:, k]]
        w = weights[:, k][:, None]
        out += w * np.einsum("nab,nb->na", m[:, :3, :], p)
        nrm += w * np.einsum("nab,nb->na", m[:, :3, :3], mesh.normals)
    posed = mesh.copy()
    posed.positions = out
    posed.normals = nrm / np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-12)
    return posed


# ------------------------------------------------------------------------------- build

def garments_dir():
    return paths.design_dir() / "Garments"


def bodies_dir():
    return paths.design_dir() / "Bodies"


def _hash(path):
    h = hashlib.sha1()
    h.update(Path(path).read_bytes())
    return h.hexdigest()


def build(spec, params, out_dir=None, log=print, preview=True):
    from ..skinning import SkinnedBody, write_skinned_glb
    out_dir = Path(out_dir) if out_dir else garments_dir()
    entries = []
    previews = []
    for body_name in params["bodies"]:
        src = bodies_dir() / f"SKM_{body_name}_Simple.glb"
        body = SkinnedBody(src)
        t0 = time.time()
        field = BodyField(body)
        regions = face_regions(body)
        log(f"{body_name}: body field {time.time() - t0:.1f}s")
        built = []
        if params.get("body_split", True):
            split = split_body(body)
            name = f"SKM_SGBody_{body_name}"
            glb = out_dir / body_name / f"{name}.glb"
            write_skinned_glb(glb, src, split, body.joints, body.weights, name)
            entries.append(_entry(name, body_name, glb, out_dir, split, [], "body"))
            log(f"  {name}: {split.n_faces:,} tris, slots {', '.join(split.slot_names)}")
        for index, piece in enumerate(params["pieces"]):
            kind = piece["type"]
            prm = deep_merge(PIECE_DEFAULTS[kind], {k: v for k, v in piece.items() if k not in ("name", "type")})
            t0 = time.time()
            mesh, joints, weights = build_garment(body, field, kind, prm, seed=spec.seed * 31 + index)
            prm = fit_params(kind, prm, body)
            lo, hi = _garment_bounds(kind, prm, body)
            voxel = float(prm["voxel"])
            dims = tuple(int(math.ceil((h - l) / voxel)) + 1 for l, h in zip(lo, hi))
            values, _ = garment_field(kind, prm, body, field, lo, voxel, dims, spec.seed * 31 + index)
            covers = coverage(body, regions, [(values, lo, voxel)])
            name = f"SKM_Garment_{body_name}_{piece['name']}"
            glb = out_dir / body_name / f"{name}.glb"
            write_skinned_glb(glb, src, mesh, joints, weights, name)
            entry = _entry(name, body_name, glb, out_dir, mesh, covers, kind)
            entry["garment"] = piece["name"]
            entries.append(entry)
            built.append((mesh, joints, weights, (values, lo, voxel), piece["name"]))
            log(f"  {name}: {mesh.n_faces:,} tris, covers {covers} ({time.time() - t0:.1f}s)")
        if len(built) > 1:
            union = coverage(body, regions, [b[3] for b in built])
            for e in entries:
                if e["body"] == body_name and e.get("kind") != "body":
                    e["covers_with_set"] = union
            log(f"  {body_name} set covers {union}")
        if preview and params.get("preview", True):
            previews.append(_preview(body_name, body, built, spec.name))
    manifest = _update_manifest(out_dir, entries)
    log(f"manifest {manifest}")
    for p in previews:
        log(f"preview {p}")
    return entries


CHECK_BONES = ("pelvis", "spine_05", "head", "hand_r", "lowerarm_l", "foot_l", "ball_r", "calf_r")


def _entry(name, body_name, glb, out_dir, mesh, covers, kind):
    from ..skinning import SkinnedBody
    body = SkinnedBody(bodies_dir() / f"SKM_{body_name}_Simple.glb")
    return {
        "check_bones": {b: [round(float(v), 4) for v in body.bone_position(b)] for b in CHECK_BONES},
        "name": name, "body": body_name, "kind": kind,
        "glb": Path(glb).relative_to(out_dir).as_posix(),
        "ue_path": f"{UE_DIR}/{name}",
        "skeleton": "/ShadowGodsArt/Characters/Mannequins/Meshes/SK_Mannequin",
        "slots": list(mesh.slot_names), "covers": covers,
        "triangles": int(mesh.n_faces), "vertices": int(mesh.n_vertices),
        "hash": _hash(glb),
    }


def _update_manifest(out_dir, entries):
    path = Path(out_dir) / "manifest.json"
    existing = []
    if path.exists():
        try:
            existing = json.loads(path.read_text()).get("assets", [])
        except ValueError:
            existing = []
    names = {e["name"] for e in entries}
    assets = sorted([e for e in existing if e["name"] not in names and (Path(out_dir) / e["glb"]).exists()] + entries,
                    key=lambda e: e["name"])
    from .. import __version__
    doc = {"generator": f"shadow-god-design-engine {__version__} garment.py", "version": 1,
           "units": "centimetres; mannequin component space (+Y front, +X left, Z up)",
           "skeleton": "/ShadowGodsArt/Characters/Mannequins/Meshes/SK_Mannequin",
           "regions": REGION_NAMES, "materials": material_hints(assets), "assets": assets}
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(doc, indent=1))
    return path


def material_hints(assets):
    """Blueprint hints (as specs.py writes for static meshes) for every family a garment may be
    recoloured to - all Cloth_, Leather_ and Fur_ families - plus the garments' own slots, so the
    Unreal step can create each MI_SGDE_<Family> the game asks for."""
    from .. import palette, specs
    names = set()
    try:
        from ..blueprint import load_blueprint
        names |= {n for n in load_blueprint().families if n.split("_")[0] in ("Cloth", "Leather", "Fur")}
    except Exception:  # no blueprint: only the slots
        pass
    for entry in assets:
        names |= {s for s in entry.get("slots", []) if not s.startswith("Body_")}
    return {n: specs._material_hint(palette.family(n)) for n in sorted(names) if palette.family(n).get("known")}


def _preview(body_name, body, built, title):
    """Front, side and back of the body plus garments in the idle pose."""
    from .. import preview as pv
    from PIL import Image, ImageDraw
    mats = idle_matrices(body_name, body)
    posed_body = body.pose(mats)
    posed_body.slot_names = ["Skin_Light"] * len(posed_body.slot_names)
    parts = [posed_body]
    for mesh, joints, weights, _, _ in built:
        parts.append(pose_garment(body, mesh, joints, weights, mats))
    scene = merge(parts)
    # Mannequin CS faces +Y: turn it to face +X for the preview's "front".
    scene.rotate("z", -90.0)
    lo, hi = scene.bounds()
    tiles = []
    for label, yaw, pitch in (("front", 0.0, 6.0), ("three-quarter", 40.0, 10.0), ("side", 90.0, 6.0), ("back", 180.0, 6.0)):
        cam = pv.frame_bounds(lo, hi, yaw, pitch, fov_deg=30.0, margin=1.05)
        img = Image.fromarray(pv.render(scene, cam, 420, 640, 2))
        ImageDraw.Draw(img).text((8, 6), f"{body_name} {label}", fill=(235, 235, 235))
        tiles.append(img)
    sheet = Image.new("RGB", (420 * len(tiles), 640), (20, 20, 22))
    for k, t in enumerate(tiles):
        sheet.paste(t, (420 * k, 0))
    out = paths.design_dir() / "previews" / "gear" / f"garment_{title}_{body_name}.png"
    pv.save_png(sheet, out)
    # The bind pose too, where the fit is easiest to judge.
    bind_scene = merge([body.mesh.copy().set_slot("Skin_Light")] + [b[0] for b in built])
    bind_scene.rotate("z", -90.0)
    lo, hi = bind_scene.bounds()
    cam = pv.frame_bounds(lo, hi, 25.0, 8.0, fov_deg=30.0, margin=1.05)
    pv.save_png(pv.render(bind_scene, cam, 700, 700, 2), paths.design_dir() / "previews" / "gear" / f"garment_{title}_{body_name}_bind.png")
    return out


@generator("garment", GARMENT_DEFAULTS, "skinned garments fitted to the mannequin (writes skinned glb + Garments/manifest.json, no static assets)")
def build_spec(spec, params):
    build(spec, params, preview=params.get("preview", True))
    return []


def verify(out_dir=None, log=print):
    """Compare what Unreal imported (exported back by skinning_ue.py into Garments/_verify) with
    the source .glb: same joints and bind pose, same surface (nearest-vertex distance), same
    dominant joint per vertex. Returns {asset: result}."""
    from ..skinning import SkinnedBody
    out_dir = Path(out_dir) if out_dir else garments_dir()
    manifest = json.loads((out_dir / "manifest.json").read_text())
    results = {}
    for entry in manifest["assets"]:
        exported = out_dir / "_verify" / f"{entry['name']}.glb"
        if not exported.exists():
            results[entry["name"]] = {"status": "not exported"}
            continue
        src = SkinnedBody(out_dir / entry["glb"])
        imp = SkinnedBody(exported)
        common = [n for n in src.joint_names if n in imp.joint_names]
        bind_err = max(float(np.abs(src.bind[src.joint(n)] - imp.bind[imp.joint(n)]).max()) for n in common)
        tree = cKDTree(imp.mesh.positions)
        d, i = tree.query(src.mesh.positions)
        dom_src = np.array(src.joint_names)[src.joints[np.arange(len(src.joints)), np.argmax(src.weights, 1)]]
        dom_imp = np.array(imp.joint_names)[imp.joints[np.arange(len(imp.joints)), np.argmax(imp.weights, 1)]][i]
        agree = float((dom_src == dom_imp).mean())
        res = {"status": "ok" if bind_err < 0.05 and d.max() < 0.1 and agree > 0.97 else "mismatch",
               "joints_source": len(src.joint_names), "joints_imported": len(imp.joint_names), "joints_common": len(common),
               "bind_max_error_cm": round(bind_err, 5), "surface_max_error_cm": round(float(d.max()), 5),
               "dominant_joint_agreement": round(agree, 4), "triangles_source": src.mesh.n_faces,
               "triangles_imported": imp.mesh.n_faces, "slots_imported": imp.mesh.slot_names}
        results[entry["name"]] = res
        log(f"{entry['name']}: {json.dumps(res)}")
    (out_dir / "verify_report.json").write_text(json.dumps(results, indent=1))
    return results


def main(argv=None):
    from .. import specs as specs_mod
    parser = argparse.ArgumentParser(description="build skinned garments")
    parser.add_argument("specs", nargs="*", default=[str(paths.SPECS_DIR / "garments")])
    parser.add_argument("--no-preview", action="store_true")
    parser.add_argument("--bodies", default="", help="comma list overriding each spec's bodies")
    parser.add_argument("--verify", action="store_true", help="compare Unreal's import (Garments/_verify) with the sources")
    args = parser.parse_args(argv)
    if args.verify:
        results = verify()
        return 0 if all(r.get("status") == "ok" for r in results.values()) else 1
    for target in args.specs:
        for path in specs_mod.find_specs(target):
            spec = specs_mod.load_spec(path)
            if spec.kind != "garment":
                continue
            params = deep_merge(GARMENT_DEFAULTS, spec.params)
            if args.bodies:
                params["bodies"] = [b for b in args.bodies.split(",") if b]
            print(f"{spec.name}")
            build(spec, params, preview=not args.no_preview)
    return 0


if __name__ == "__main__":
    sys.exit(main())
