"""glb export: round trip, axis and unit mapping, winding."""
import json
import struct
import tempfile
import unittest
from pathlib import Path

import numpy as np

from sgde import gltf
from sgde import parametric as pm
from sgde.mesh import merge


class GltfTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def mesh(self):
        a = pm.bevel_box((100, 60, 40), 4, 3, slot="Wood_Weathered", center=(0, 0, 20))
        b = pm.lathe([[0, 0], [20, 0], [22, 30], [0, 30]], 24, slot="Metal_IronCast")
        b.translate((0, 80, 0))
        m = merge([a, b])
        m.colors = np.random.default_rng(1).random((m.n_vertices, 4))
        return m

    def test_round_trip(self):
        m = self.mesh()
        path = self.dir / "SM_Test.glb"
        gltf.write_glb(path, m, "SM_Test", extras={"sgde": {"kind": "test"}})
        back, info = gltf.read_glb(path)
        self.assertEqual(info["name"], "SM_Test")
        self.assertEqual(info["extras"]["sgde"]["kind"], "test")
        self.assertEqual(back.slot_names, ["Wood_Weathered", "Metal_IronCast"])
        self.assertEqual(back.n_faces, m.n_faces)
        ordered = merge([part for _, part in m.slot_meshes()])
        np.testing.assert_allclose(back.positions, ordered.positions, atol=1e-3)
        np.testing.assert_allclose(back.normals, ordered.normals, atol=1e-5)
        np.testing.assert_allclose(back.uvs, ordered.uvs, atol=1e-3)
        np.testing.assert_allclose(back.colors, ordered.colors, atol=1e-6)
        np.testing.assert_array_equal(back.faces, ordered.faces)
        self.assertAlmostEqual(back.volume(), m.volume(), delta=abs(m.volume()) * 1e-5)

    def test_axis_and_winding_mapping(self):
        """Unreal (X, Y, Z) cm -> glTF (X, Z, Y) m, and faces counter-clockwise in glTF."""
        m = pm.bevel_box((100, 200, 300), 1, 1, center=(50, 100, 150))
        path = self.dir / "box.glb"
        gltf.write_glb(path, m, "box")
        data = path.read_bytes()
        length = struct.unpack_from("<I", data, 12)[0]
        doc = json.loads(data[20:20 + length])
        acc = doc["accessors"][doc["meshes"][0]["primitives"][0]["attributes"]["POSITION"]]
        np.testing.assert_allclose(acc["max"], [1.0, 3.0, 2.0], atol=1e-5)
        np.testing.assert_allclose(acc["min"], [0.0, 0.0, 0.0], atol=1e-5)
        # glTF's own convention: the volume computed in glTF space with its index order is positive.
        blob_start = 20 + length + 8
        prim = doc["meshes"][0]["primitives"][0]
        view = doc["bufferViews"][doc["accessors"][prim["attributes"]["POSITION"]]["bufferView"]]
        pos = np.frombuffer(data, np.float32, view["byteLength"] // 4, blob_start + view["byteOffset"]).reshape(-1, 3)
        iacc = doc["accessors"][prim["indices"]]
        iview = doc["bufferViews"][iacc["bufferView"]]
        dtype = np.uint16 if iacc["componentType"] == 5123 else np.uint32
        idx = np.frombuffer(data, dtype, iacc["count"], blob_start + iview["byteOffset"]).reshape(-1, 3).astype(int)
        a, b, c = pos[idx[:, 0]], pos[idx[:, 1]], pos[idx[:, 2]]
        volume = np.einsum("ij,ij->i", a, np.cross(b, c)).sum() / 6.0
        self.assertAlmostEqual(volume, 6.0, delta=0.05)  # 1 x 2 x 3 m (slightly rounded edges)

    def test_unreal_import_mapping_restores_coordinates(self):
        """Interchange maps glTF (x, y, z) m to Unreal (x, z, y) * 100 and keeps index order; its
        face normal is (C - A) x (B - A). That must point outward for our meshes."""
        m = pm.bevel_box((100, 60, 40), 4, 3)
        path = self.dir / "box.glb"
        gltf.write_glb(path, m, "box")
        back, _ = gltf.read_glb(path)  # read_glb applies the same mapping and undoes the reversal
        # Simulate Unreal: re-reverse to the file's index order, and compute UE's face normal.
        file_faces = back.faces[:, [0, 2, 1]]
        p = back.positions
        a, b, c = p[file_faces[:, 0]], p[file_faces[:, 1]], p[file_faces[:, 2]]
        ue_normals = np.cross(c - a, b - a)
        centroid = (a + b + c) / 3.0
        self.assertTrue((np.einsum("ij,ij->i", ue_normals, centroid) > 0).mean() > 0.99)


if __name__ == "__main__":
    unittest.main()
