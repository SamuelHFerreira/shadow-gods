"""Skinned glTF bodies: read the mannequin exported from Unreal (GLTFExporter) into Unreal space.

The body is the reference for character gear and garments: vertex positions in the bind pose,
skin weights, and the skeleton's bind pose (component space, from the inverse bind matrices).

Axes follow sgde/gltf.py: glTF (x, y, z) m -> Unreal (x, z, y) cm, and the reverse for writing,
so a body read here and a garment written by the garment pipeline land on the same numbers that
Unreal's importer produces. Triangles are reversed on the way in (glTF counter-clockwise to the
mesh.py rule).
"""
import json
import struct

import numpy as np

from .gltf import _COMPONENTS, _DTYPES, gltf_to_ue
from .mesh import Mesh, merge

# glTF (x, y, z) -> Unreal (x, z, y): a reflection; as a matrix acting on column vectors.
SWAP = np.array([[1.0, 0.0, 0.0], [0.0, 0.0, 1.0], [0.0, 1.0, 0.0]])


def read_glb_document(path):
    """(json document, binary chunk) of a .glb file."""
    with open(path, "rb") as handle:
        data = handle.read()
    magic, version, total = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF" or version != 2:
        raise ValueError(f"{path}: not a glTF 2.0 binary")
    offset = 12
    document, blob = None, b""
    while offset < total:
        length, kind = struct.unpack_from("<I4s", data, offset)
        chunk = data[offset + 8: offset + 8 + length]
        if kind == b"JSON":
            document = json.loads(chunk.decode("utf-8"))
        elif kind == b"BIN\x00":
            blob = bytes(chunk)
        offset += 8 + length
    if document is None:
        raise ValueError(f"{path}: no JSON chunk")
    return document, blob


def accessor(document, blob, index):
    """An accessor as a numpy array (count, components); normalized integers become floats."""
    acc = document["accessors"][index]
    dtype = _DTYPES[acc["componentType"]]
    comps = _COMPONENTS[acc["type"]] if acc["type"] in _COMPONENTS else {"MAT4": 16, "MAT3": 9}[acc["type"]]
    count = acc["count"]
    if "bufferView" not in acc:
        return np.zeros((count, comps), dtype)
    view = document["bufferViews"][acc["bufferView"]]
    start = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
    stride = view.get("byteStride")
    itemsize = np.dtype(dtype).itemsize * comps
    if stride and stride != itemsize:
        raw = np.frombuffer(blob, np.uint8, count * stride, start).reshape(count, stride)[:, :itemsize]
        arr = np.frombuffer(raw.tobytes(), dtype).reshape(count, comps)
    else:
        arr = np.frombuffer(blob, dtype, count * comps, start).reshape(count, comps)
    if acc.get("normalized"):
        arr = arr.astype(np.float64) / np.iinfo(dtype).max
    return arr


def node_matrix(node):
    """A glTF node's local 4x4 matrix (column vectors)."""
    if "matrix" in node:
        return np.asarray(node["matrix"], np.float64).reshape(4, 4).T
    t = np.asarray(node.get("translation", [0, 0, 0]), np.float64)
    q = np.asarray(node.get("rotation", [0, 0, 0, 1]), np.float64)
    s = np.asarray(node.get("scale", [1, 1, 1]), np.float64)
    m = np.eye(4)
    m[:3, :3] = quat_to_matrix(q) @ np.diag(s)
    m[:3, 3] = t
    return m


def quat_to_matrix(q):
    """(x, y, z, w) -> 3x3 rotation acting on column vectors."""
    x, y, z, w = np.asarray(q, np.float64) / max(np.linalg.norm(q), 1e-12)
    return np.array([
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
    ])


def matrix_to_quat(m):
    """3x3 rotation (column vectors) -> (x, y, z, w), w >= 0."""
    m = np.asarray(m, np.float64)
    trace = m[0, 0] + m[1, 1] + m[2, 2]
    if trace > 0:
        s = 0.5 / np.sqrt(trace + 1.0)
        w = 0.25 / s
        x = (m[2, 1] - m[1, 2]) * s
        y = (m[0, 2] - m[2, 0]) * s
        z = (m[1, 0] - m[0, 1]) * s
    elif m[0, 0] > m[1, 1] and m[0, 0] > m[2, 2]:
        s = 2.0 * np.sqrt(1.0 + m[0, 0] - m[1, 1] - m[2, 2])
        w = (m[2, 1] - m[1, 2]) / s
        x = 0.25 * s
        y = (m[0, 1] + m[1, 0]) / s
        z = (m[0, 2] + m[2, 0]) / s
    elif m[1, 1] > m[2, 2]:
        s = 2.0 * np.sqrt(1.0 + m[1, 1] - m[0, 0] - m[2, 2])
        w = (m[0, 2] - m[2, 0]) / s
        x = (m[0, 1] + m[1, 0]) / s
        y = 0.25 * s
        z = (m[1, 2] + m[2, 1]) / s
    else:
        s = 2.0 * np.sqrt(1.0 + m[2, 2] - m[0, 0] - m[1, 1])
        w = (m[1, 0] - m[0, 1]) / s
        x = (m[0, 2] + m[2, 0]) / s
        y = (m[1, 2] + m[2, 1]) / s
        z = 0.25 * s
    q = np.array([x, y, z, w])
    q /= np.linalg.norm(q)
    return q if q[3] >= 0 else -q


def gltf_matrix_to_ue(m, scale=100.0):
    """A glTF transform (4x4, metres, Y up) as the same transform in Unreal space (cm, Z up)."""
    out = np.eye(4)
    out[:3, :3] = SWAP @ m[:3, :3] @ SWAP
    out[:3, 3] = SWAP @ m[:3, 3] * scale
    return out


class SkinnedBody:
    """A skinned mesh from a .glb in Unreal space.

    mesh        sgde Mesh (positions cm, normals, UV0 as exported, faces by the mesh.py rule;
                one slot per glTF primitive material).
    joints      (N, K) joint indices into joint_names (K = 4 per JOINTS_n set; Unreal exports 8);
    weights     (N, K), rows sum to 1.
    joint_names bone names in skin order; parents: index of each joint's parent joint (-1 root).
    bind        (J, 4, 4) component-space bind pose per joint (Unreal space, cm).
    document, blob  the source glTF, for writers that keep its skeleton.
    """

    def __init__(self, path):
        self.path = str(path)
        self.document, self.blob = read_glb_document(path)
        doc = self.document
        skin = doc["skins"][0]
        self.skin = skin
        self.joint_nodes = list(skin["joints"])
        self.joint_names = [doc["nodes"][n].get("name", f"joint{n}") for n in self.joint_nodes]
        node_to_joint = {n: i for i, n in enumerate(self.joint_nodes)}
        parent_node = {}
        for index, node in enumerate(doc["nodes"]):
            for child in node.get("children", []):
                parent_node[child] = index
        self.parents = np.array([node_to_joint.get(parent_node.get(n, -1), -1) for n in self.joint_nodes])
        ibm = accessor(doc, self.blob, skin["inverseBindMatrices"]).astype(np.float64).reshape(-1, 4, 4).transpose(0, 2, 1)
        self.bind = np.stack([gltf_matrix_to_ue(np.linalg.inv(m)) for m in ibm])
        parts, joints, weights = [], [], []
        mesh_index = next(i for i, n in enumerate(doc["nodes"]) if "mesh" in n and "skin" in n)
        gl_mesh = doc["meshes"][doc["nodes"][mesh_index]["mesh"]]
        materials = doc.get("materials", [])
        for prim_index, prim in enumerate(gl_mesh["primitives"]):
            attrs = prim["attributes"]
            pos = gltf_to_ue(accessor(doc, self.blob, attrs["POSITION"]).astype(np.float64))
            nrm = gltf_to_ue(accessor(doc, self.blob, attrs["NORMAL"]).astype(np.float64), 1.0) if "NORMAL" in attrs else None
            uv = accessor(doc, self.blob, attrs["TEXCOORD_0"]).astype(np.float64) if "TEXCOORD_0" in attrs else None
            idx = accessor(doc, self.blob, prim["indices"]).reshape(-1, 3).astype(np.int64)[:, [0, 2, 1]]
            name = materials[prim["material"]].get("name", f"Mat{prim_index}") if "material" in prim and materials else f"Mat{prim_index}"
            parts.append(Mesh(pos, idx, nrm, uv, slot=name))
            j = [accessor(doc, self.blob, attrs["JOINTS_0"]).astype(np.int64)]
            w = [accessor(doc, self.blob, attrs["WEIGHTS_0"]).astype(np.float64)]
            k = 1
            while f"JOINTS_{k}" in attrs and f"WEIGHTS_{k}" in attrs:
                j.append(accessor(doc, self.blob, attrs[f"JOINTS_{k}"]).astype(np.int64))
                w.append(accessor(doc, self.blob, attrs[f"WEIGHTS_{k}"]).astype(np.float64))
                k += 1
            joints.append(np.concatenate(j, axis=1))
            w = np.concatenate(w, axis=1)
            weights.append(w / np.maximum(w.sum(axis=1, keepdims=True), 1e-12))
        self.mesh = merge(parts)
        self.joints = np.concatenate(joints)
        self.weights = np.concatenate(weights)

    def joint(self, name):
        return self.joint_names.index(name)

    def bone_position(self, name):
        return self.bind[self.joint(name)][:3, 3].copy()

    def bone_matrix(self, name):
        return self.bind[self.joint(name)].copy()

    def pose(self, bone_matrices):
        """Linear blend skinning: positions and normals for CS bone matrices (J, 4, 4)."""
        skin = np.einsum("jab,jbc->jac", bone_matrices, np.linalg.inv(self.bind))
        p = np.concatenate([self.mesh.positions, np.ones((self.mesh.n_vertices, 1))], 1)
        out = np.zeros((self.mesh.n_vertices, 3))
        nrm = np.zeros((self.mesh.n_vertices, 3))
        for k in range(self.joints.shape[1]):
            m = skin[self.joints[:, k]]
            w = self.weights[:, k][:, None]
            out += w * np.einsum("nab,nb->na", m[:, :3, :], p)
            nrm += w * np.einsum("nab,nb->na", m[:, :3, :3], self.mesh.normals)
        mesh = self.mesh.copy()
        mesh.positions = out
        mesh.normals = nrm / np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-12)
        return mesh

    def influence(self, names):
        """Per-vertex total weight of the named bones."""
        ids = [self.joint(n) for n in names if n in self.joint_names]
        total = np.zeros(len(self.weights))
        for k in range(self.joints.shape[1]):
            total += np.where(np.isin(self.joints[:, k], ids), self.weights[:, k], 0.0)
        return total


# ------------------------------------------------------------------------------------ writer

def write_skinned_glb(path, source, mesh, joints, weights, name, materials=None):
    """Write mesh as a skinned .glb on the skeleton of `source` (a .glb path or SkinnedBody):
    the source's nodes, skin and inverse bind matrices are copied unchanged, so the result binds
    to exactly the same skeleton; only the mesh (one primitive per slot) is new.

    mesh      sgde Mesh in Unreal space (cm), faces by the mesh.py rule.
    joints    (N, K) indices into the source skin's joint list; weights (N, K), K <= 8 (padded
              to a multiple of 4: JOINTS_0/WEIGHTS_0, JOINTS_1/WEIGHTS_1).
    materials optional {slot: {"base_color": (r, g, b) linear, "roughness", "metallic"}}.
    Returns the byte size written."""
    import copy
    import struct
    from pathlib import Path
    from .gltf import _ARRAY_BUFFER, _Builder, _ELEMENT_ARRAY_BUFFER, _UBYTE, _UINT, _USHORT, ue_to_gltf
    if isinstance(source, SkinnedBody):
        src_doc, src_blob = source.document, source.blob
    else:
        src_doc, src_blob = read_glb_document(source)
    joints = np.asarray(joints, np.int64)
    weights = np.asarray(weights, np.float64)
    k = joints.shape[1]
    sets = (k + 3) // 4
    if sets > 2:
        raise ValueError("at most 8 influences")
    pad = sets * 4 - k
    if pad:
        joints = np.concatenate([joints, np.zeros((len(joints), pad), np.int64)], 1)
        weights = np.concatenate([weights, np.zeros((len(weights), pad))], 1)
    weights = np.where(weights > 0, weights, 0.0)
    weights = weights / np.maximum(weights.sum(1, keepdims=True), 1e-12)
    joints = np.where(weights > 0, joints, 0)
    n_joints = len(src_doc["skins"][0]["joints"])
    if joints.max() >= n_joints:
        raise ValueError(f"joint index {joints.max()} beyond the source skin's {n_joints} joints")
    joint_type = _UBYTE if n_joints < 256 else _USHORT

    builder = _Builder()
    # Skeleton: the inverse bind matrices' values, unchanged.
    skin = copy.deepcopy(src_doc["skins"][0])
    ibm = accessor(src_doc, src_blob, skin["inverseBindMatrices"]).astype(np.float32)
    skin["inverseBindMatrices"] = builder.add(ibm.reshape(-1, 16), "MAT4", None)
    builder.views[-1].pop("target", None)
    primitives, gl_materials = [], []
    for slot_index, slot in enumerate(mesh.slot_names):
        mask = mesh.face_slots == slot_index
        if not mask.any():
            continue
        faces = mesh.faces[mask]
        used = np.unique(faces)
        remap = np.full(mesh.n_vertices, -1, np.int64)
        remap[used] = np.arange(len(used))
        f = remap[faces][:, [0, 2, 1]]
        pos = ue_to_gltf(mesh.positions[used]).astype(np.float32)
        nrm = ue_to_gltf(mesh.normals[used], 1.0)
        nrm = (nrm / np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-12)).astype(np.float32)
        attributes = {
            "POSITION": builder.add(pos, "VEC3", _ARRAY_BUFFER, minmax=True),
            "NORMAL": builder.add(nrm, "VEC3", _ARRAY_BUFFER),
            "TEXCOORD_0": builder.add(mesh.uvs[used].astype(np.float32), "VEC2", _ARRAY_BUFFER),
            "COLOR_0": builder.add(np.clip(mesh.colors[used], 0, 1).astype(np.float32), "VEC4", _ARRAY_BUFFER),
        }
        for s in range(sets):
            attributes[f"JOINTS_{s}"] = builder.add(joints[used][:, s * 4:(s + 1) * 4], "VEC4", _ARRAY_BUFFER, component=joint_type)
            attributes[f"WEIGHTS_{s}"] = builder.add(weights[used][:, s * 4:(s + 1) * 4].astype(np.float32), "VEC4", _ARRAY_BUFFER)
        index_type = _USHORT if len(used) < 65536 else _UINT
        indices = builder.add(f.reshape(-1), "SCALAR", _ELEMENT_ARRAY_BUFFER, component=index_type)
        info = (materials or {}).get(slot, {})
        rgb = info.get("base_color", (0.5, 0.5, 0.5))
        gl_materials.append({"name": slot, "pbrMetallicRoughness": {
            "baseColorFactor": [float(rgb[0]), float(rgb[1]), float(rgb[2]), 1.0],
            "metallicFactor": float(info.get("metallic", 0.0)), "roughnessFactor": float(info.get("roughness", 0.8))}})
        primitives.append({"attributes": attributes, "indices": indices, "material": len(gl_materials) - 1, "mode": 4})
    nodes = copy.deepcopy(src_doc["nodes"])
    for node in nodes:
        if "mesh" in node:
            node["mesh"] = 0
            node["skin"] = 0
            node["name"] = name
    document = {
        "asset": {"version": "2.0", "generator": "shadow-god-design-engine skinning.py"},
        "scene": src_doc.get("scene", 0),
        "scenes": copy.deepcopy(src_doc["scenes"]),
        "nodes": nodes,
        "skins": [skin],
        "meshes": [{"name": name, "primitives": primitives}],
        "materials": gl_materials,
        "accessors": builder.accessors,
        "bufferViews": builder.views,
        "buffers": [{"byteLength": len(builder.blob)}],
    }
    payload = json.dumps(document, separators=(",", ":")).encode("utf-8")
    payload += b" " * ((4 - len(payload) % 4) % 4)
    blob = bytes(builder.blob) + b"\x00" * ((4 - len(builder.blob) % 4) % 4)
    total = 12 + 8 + len(payload) + 8 + len(blob)
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    with open(path, "wb") as handle:
        handle.write(struct.pack("<4sII", b"glTF", 2, total))
        handle.write(struct.pack("<I4s", len(payload), b"JSON"))
        handle.write(payload)
        handle.write(struct.pack("<I4s", len(blob), b"BIN\x00"))
        handle.write(blob)
    return total
