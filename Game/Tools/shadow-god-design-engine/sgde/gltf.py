"""glTF 2.0 binary (.glb) export and import for SGDE meshes.

Axis and unit mapping (checked against UE 5.8's Interchange glTF importer: GLTFCore's
ConversionUtilities.h ConvertVec3 returns (x, z, y) and InterchangeGltfMesh.cpp scales by 100):

    Unreal (X, Y, Z) cm   ->   glTF (x, y, z) m = (X, Z, Y) / 100

glTF is right-handed with +Y up; swapping Y and Z is a reflection, so the importer's
(x, z, y) * 100 lands every vertex back on its original Unreal coordinates. A reflection also
reverses the apparent winding, so every triangle (a, b, c) is written as (a, c, b): glTF then
sees counter-clockwise front faces (its rule), and Unreal, which keeps the index order and
computes face normals as (C - A) x (B - A), sees the outward side as the front.

Attributes: POSITION, NORMAL (both swapped), TEXCOORD_0 (UV0 in centimetres, unchanged),
COLOR_0 (float RGBA, unchanged: the importer pre-converts to compensate the build's sRGB
encoding, so materials read exactly these values). One primitive per material slot; each
references a glTF material named after the slot. One mesh and one node, both named after the
asset; per-asset metadata goes into the node's extras.
"""
import json
import struct

import numpy as np

from .mesh import Mesh

GENERATOR = "shadow-god-design-engine gltf.py"
_ARRAY_BUFFER = 34962
_ELEMENT_ARRAY_BUFFER = 34963
_FLOAT = 5126
_UINT = 5125
_USHORT = 5123
_UBYTE = 5121
_COMPONENTS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
_DTYPES = {_FLOAT: np.float32, _UINT: np.uint32, _USHORT: np.uint16, _UBYTE: np.uint8}


def ue_to_gltf(vectors, scale=0.01):
    v = np.asarray(vectors, np.float64)
    return np.stack([v[:, 0], v[:, 2], v[:, 1]], axis=1) * scale


def gltf_to_ue(vectors, scale=100.0):
    v = np.asarray(vectors, np.float64)
    return np.stack([v[:, 0], v[:, 2], v[:, 1]], axis=1) * scale


class _Builder:
    def __init__(self):
        self.blob = bytearray()
        self.views = []
        self.accessors = []

    def add(self, array, kind, target, component=_FLOAT, minmax=False, normalized=False):
        data = np.ascontiguousarray(array, dtype=_DTYPES[component])
        while len(self.blob) % 4:
            self.blob.append(0)
        offset = len(self.blob)
        raw = data.tobytes()
        self.blob.extend(raw)
        self.views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(raw), "target": target})
        accessor = {"bufferView": len(self.views) - 1, "componentType": component,
                    "count": int(data.shape[0]), "type": kind}
        if normalized:
            accessor["normalized"] = True
        if minmax:
            flat = data.reshape(data.shape[0], -1)
            accessor["min"] = [float(x) for x in flat.min(axis=0)]
            accessor["max"] = [float(x) for x in flat.max(axis=0)]
        self.accessors.append(accessor)
        return len(self.accessors) - 1


def write_glb(path, mesh, name, materials=None, extras=None):
    """Write mesh as a .glb with one primitive per slot.

    materials: optional {slot: {"base_color": (r, g, b) linear, "roughness": r, "metallic": m}}
    used for the glTF material factors (Unreal ignores them: SGDE assigns its own instances).
    Returns the byte size written."""
    builder = _Builder()
    primitives = []
    gl_materials = []
    for slot_index, (slot, part) in enumerate(mesh.slot_meshes()):
        positions = ue_to_gltf(part.positions).astype(np.float32)
        normals = ue_to_gltf(part.normals, 1.0)
        length = np.linalg.norm(normals, axis=1, keepdims=True)
        normals = (normals / np.maximum(length, 1e-12)).astype(np.float32)
        faces = part.faces[:, [0, 2, 1]]
        attributes = {
            "POSITION": builder.add(positions, "VEC3", _ARRAY_BUFFER, minmax=True),
            "NORMAL": builder.add(normals, "VEC3", _ARRAY_BUFFER),
            "TEXCOORD_0": builder.add(part.uvs.astype(np.float32), "VEC2", _ARRAY_BUFFER),
            "COLOR_0": builder.add(np.clip(part.colors, 0.0, 1.0).astype(np.float32), "VEC4", _ARRAY_BUFFER),
        }
        index_type = _USHORT if part.n_vertices < 65536 else _UINT
        indices = builder.add(faces.reshape(-1), "SCALAR", _ELEMENT_ARRAY_BUFFER, component=index_type)
        info = (materials or {}).get(slot, {})
        rgb = info.get("base_color", (0.5, 0.5, 0.5))
        gl_materials.append({
            "name": slot,
            "pbrMetallicRoughness": {
                "baseColorFactor": [float(rgb[0]), float(rgb[1]), float(rgb[2]), 1.0],
                "metallicFactor": float(info.get("metallic", 0.0)),
                "roughnessFactor": float(info.get("roughness", 0.8)),
            },
        })
        primitives.append({"attributes": attributes, "indices": indices, "material": slot_index, "mode": 4})
    node = {"name": name, "mesh": 0}
    if extras:
        node["extras"] = extras
    document = {
        "asset": {"version": "2.0", "generator": GENERATOR},
        "scene": 0,
        "scenes": [{"name": name, "nodes": [0]}],
        "nodes": [node],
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
    with open(path, "wb") as handle:
        handle.write(struct.pack("<4sII", b"glTF", 2, total))
        handle.write(struct.pack("<I4s", len(payload), b"JSON"))
        handle.write(payload)
        handle.write(struct.pack("<I4s", len(blob), b"BIN\x00"))
        handle.write(blob)
    return total


def read_glb(path):
    """Read a .glb written by write_glb (or any triangle-list glTF binary with these attributes)
    back into Unreal space. Returns (mesh, info) where info holds the node name and extras."""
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
            blob = chunk
        offset += 8 + length
    if document is None:
        raise ValueError(f"{path}: no JSON chunk")

    def accessor(index):
        acc = document["accessors"][index]
        view = document["bufferViews"][acc["bufferView"]]
        dtype = _DTYPES[acc["componentType"]]
        comps = _COMPONENTS[acc["type"]]
        start = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
        count = acc["count"]
        stride = view.get("byteStride")
        itemsize = np.dtype(dtype).itemsize * comps
        if stride and stride != itemsize:
            raw = np.frombuffer(blob, np.uint8, count * stride, start).reshape(count, stride)[:, :itemsize]
            arr = np.frombuffer(raw.tobytes(), dtype).reshape(count, comps)
        else:
            arr = np.frombuffer(blob, dtype, count * comps, start).reshape(count, comps)
        arr = arr.astype(np.float64) if dtype == np.float32 else arr
        if acc.get("normalized"):
            arr = arr.astype(np.float64) / np.iinfo(dtype).max
        return arr

    parts = []
    materials = document.get("materials", [])
    for prim in document["meshes"][0]["primitives"]:
        attrs = prim["attributes"]
        positions = gltf_to_ue(accessor(attrs["POSITION"]))
        normals = gltf_to_ue(accessor(attrs["NORMAL"]), 1.0) if "NORMAL" in attrs else None
        uvs = accessor(attrs["TEXCOORD_0"]) if "TEXCOORD_0" in attrs else None
        colors = None
        if "COLOR_0" in attrs:
            colors = accessor(attrs["COLOR_0"]).astype(np.float64)
            if colors.shape[1] == 3:
                colors = np.concatenate([colors, np.ones((len(colors), 1))], axis=1)
        indices = accessor(prim["indices"]).reshape(-1, 3).astype(np.int64)[:, [0, 2, 1]]
        slot = materials[prim["material"]]["name"] if "material" in prim and materials else "Default"
        parts.append(Mesh(positions, indices, normals, uvs, colors, slot=slot))
    from .mesh import merge
    node = document["nodes"][0] if document.get("nodes") else {}
    info = {"name": node.get("name"), "extras": node.get("extras", {}), "generator": document.get("asset", {}).get("generator")}
    return merge(parts), info
