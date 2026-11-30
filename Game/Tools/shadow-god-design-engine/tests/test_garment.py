"""Skinned garments: the glb skin round trip, closest points, and (when the exported mannequin is
available under the art root) a real garment's fit, weights and coverage."""
import json
import struct
import tempfile
import unittest
from pathlib import Path

import numpy as np

from sgde import parametric as pm
from sgde.gltf import _ARRAY_BUFFER, _Builder, _ELEMENT_ARRAY_BUFFER, _UBYTE, ue_to_gltf
from sgde.generators import deep_merge
from sgde.generators import garment as g
from sgde.skinning import SkinnedBody, write_skinned_glb

MANNY = g.bodies_dir() / "SKM_Manny_Simple.glb"


def _synthetic_body(path):
    """A two-joint skinned box (root at the origin, 'bone' 50 cm up), as Unreal's exporter
    lays it out: a mesh node holding the skin, the joints below it."""
    box = pm.bevel_box((20.0, 20.0, 100.0), 2.0, 2, center=(0.0, 0.0, 50.0))
    builder = _Builder()
    ibm = np.stack([np.eye(4), np.eye(4)])
    ibm[1][1, 3] = -0.5                       # glTF Y up: the bone sits 0.5 m up
    ibm_acc = builder.add(ibm.transpose(0, 2, 1).reshape(-1, 16).astype(np.float32), "MAT4", None)
    builder.views[-1].pop("target", None)
    pos = ue_to_gltf(box.positions).astype(np.float32)
    nrm = ue_to_gltf(box.normals, 1.0).astype(np.float32)
    upper = (box.positions[:, 2] > 50.0).astype(np.float64)
    joints = np.zeros((box.n_vertices, 4), np.uint8)
    joints[:, 1] = 1
    weights = np.zeros((box.n_vertices, 4), np.float32)
    weights[:, 0] = 1.0 - upper * 0.8
    weights[:, 1] = upper * 0.8
    attrs = {"POSITION": builder.add(pos, "VEC3", _ARRAY_BUFFER, minmax=True), "NORMAL": builder.add(nrm, "VEC3", _ARRAY_BUFFER),
             "TEXCOORD_0": builder.add(box.uvs.astype(np.float32), "VEC2", _ARRAY_BUFFER),
             "JOINTS_0": builder.add(joints, "VEC4", _ARRAY_BUFFER, component=_UBYTE),
             "WEIGHTS_0": builder.add(weights, "VEC4", _ARRAY_BUFFER)}
    idx = builder.add(box.faces[:, [0, 2, 1]].reshape(-1).astype(np.uint32), "SCALAR", _ELEMENT_ARRAY_BUFFER, component=5125)
    doc = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}],
           "nodes": [{"mesh": 0, "skin": 0, "children": [1]}, {"name": "root", "children": [2]},
                     {"name": "bone", "translation": [0.0, 0.5, 0.0]}],
           "skins": [{"joints": [1, 2], "inverseBindMatrices": ibm_acc, "skeleton": 0}],
           "meshes": [{"primitives": [{"attributes": attrs, "indices": idx, "material": 0}]}],
           "materials": [{"name": "Skin"}], "accessors": builder.accessors, "bufferViews": builder.views,
           "buffers": [{"byteLength": len(builder.blob)}]}
    payload = json.dumps(doc).encode()
    payload += b" " * ((4 - len(payload) % 4) % 4)
    blob = bytes(builder.blob) + b"\x00" * ((4 - len(builder.blob) % 4) % 4)
    with open(path, "wb") as handle:
        handle.write(struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(payload) + 8 + len(blob)))
        handle.write(struct.pack("<I4s", len(payload), b"JSON") + payload)
        handle.write(struct.pack("<I4s", len(blob), b"BIN\x00") + blob)


class SkinRoundTrip(unittest.TestCase):
    def test_writer_keeps_the_skeleton_and_the_skin(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "body.glb"
            _synthetic_body(src)
            body = SkinnedBody(src)
            self.assertEqual(body.joint_names, ["root", "bone"])
            self.assertTrue(np.allclose(body.bone_position("bone"), [0.0, 0.0, 50.0]))
            mesh = body.mesh.copy()
            mesh.positions = mesh.positions * 1.1
            mesh.slot_names = ["Cloth_Linen"]
            out = Path(tmp) / "garment.glb"
            joints = np.concatenate([body.joints, np.zeros((len(body.joints), 4), np.int64)], 1)[:, :6]
            weights = np.concatenate([body.weights, np.zeros((len(body.weights), 4))], 1)[:, :6]
            write_skinned_glb(out, src, mesh, joints, weights, "SKM_Test")
            back = SkinnedBody(out)
            self.assertEqual(back.joint_names, body.joint_names)
            self.assertTrue(np.allclose(back.bind, body.bind, atol=1e-5))
            self.assertTrue(np.allclose(back.mesh.positions, mesh.positions, atol=1e-3))
            self.assertEqual(back.joints.shape[1], 8)
            dense = np.zeros((back.mesh.n_vertices, 2))
            for k in range(8):
                np.add.at(dense, (np.arange(len(dense)), back.joints[:, k]), back.weights[:, k])
            expected = np.zeros_like(dense)
            for k in range(4):
                np.add.at(expected, (np.arange(len(expected)), body.joints[:, k]), body.weights[:, k])
            self.assertTrue(np.allclose(dense, expected, atol=1e-5))
            self.assertEqual(back.mesh.slot_names, ["Cloth_Linen"])


class ClosestPoints(unittest.TestCase):
    def test_matches_brute_force(self):
        rng = np.random.default_rng(1)
        mesh = pm.bevel_box((10, 14, 8), 2.0, 2)
        points = rng.uniform(-12, 12, (300, 3))
        tri, bc, dist = g.closest_points(mesh, points, k=len(mesh.faces) if len(mesh.faces) < 64 else 64)
        a, b, c = (mesh.positions[mesh.faces[tri, k]] for k in range(3))
        q = bc[:, 0:1] * a + bc[:, 1:2] * b + bc[:, 2:3] * c
        self.assertTrue(np.allclose(np.linalg.norm(q - points, axis=1), dist))
        self.assertTrue((bc >= -1e-9).all() and np.allclose(bc.sum(1), 1.0))
        # Dense surface samples can only be farther than the true closest point.
        samples, _ = g._surface_samples(mesh, 0.3)
        brute = np.min(np.linalg.norm(points[:, None, :] - samples[None, :, :], axis=2), axis=1)
        self.assertTrue((dist <= brute + 1e-6).all())
        self.assertLess(np.max(brute - dist), 0.35)


@unittest.skipUnless(MANNY.exists(), "exported mannequin not available (art root)")
class MannequinGarment(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.body = SkinnedBody(MANNY)
        cls.field = g.BodyField(cls.body)

    def test_regions_split_the_whole_body(self):
        regions = g.face_regions(self.body)
        counts = np.bincount(regions, minlength=len(g.REGION_NAMES))
        self.assertTrue((counts > 100).all(), dict(zip(g.REGION_NAMES, counts.tolist())))

    def test_boots_fit_weigh_and_cover(self):
        prm = deep_merge(g.PIECE_DEFAULTS["boots"], {})
        mesh, joints, weights = g.build_garment(self.body, self.field, "boots", prm, seed=2)
        self.assertEqual(mesh.validate(winding_tolerance=0.02), [])
        self.assertTrue(8000 <= mesh.n_faces <= 25000, mesh.n_faces)
        self.assertEqual(joints.shape[1], 8)
        self.assertTrue(np.allclose(weights.sum(1), 1.0))
        foot = self.body.joint("foot_r")
        self.assertGreater(weights[joints == foot].sum(), 100.0)
        # The shell stands off the body (the caps the cuts leave inside it excepted).
        d = self.field.distance(mesh.positions)
        _, idx = self.field.tree.query(mesh.positions)
        shell = np.einsum("ij,ij->i", mesh.normals, self.field.normals[idx]) > 0.8
        self.assertGreater(np.percentile(d[shell], 2), 0.5)
        lo, hi = g._garment_bounds("boots", prm, self.body)
        voxel = prm["voxel"]
        dims = tuple(int(np.ceil((h - l) / voxel)) + 1 for l, h in zip(lo, hi))
        values, _ = g.garment_field("boots", prm, self.body, self.field, lo, voxel, dims, 2)
        self.assertIn("Body_Feet", g.coverage(self.body, g.face_regions(self.body), [(values, lo, voxel)]))


if __name__ == "__main__":
    unittest.main()
