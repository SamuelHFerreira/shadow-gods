"""Machine-readable command output (--json), the size guard and the mask export that tools such as
the Control Plane's Design Engine tab rely on."""
import contextlib
import io
import json
import tempfile
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

from sgde import cli
from tests.test_reference import airship_image, ellipse_image


def run(argv):
    """(exit code, stdout, stderr) of `sgde <argv>`."""
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = cli.main(argv)
    return code, out.getvalue(), err.getvalue()


class RefsJsonTests(unittest.TestCase):
    def test_show_writes_the_mask(self):
        with tempfile.TemporaryDirectory() as folder:
            path = ellipse_image(Path(folder) / "ellipse.png")
            mask_path = Path(folder) / "out" / "mask.png"
            code, out, _ = run(["refs", "show", str(path), "--root", folder, "--json", "--mask", str(mask_path), "--max-side", "1000"])
            self.assertEqual(code, 0)
            data = json.loads(out)
            self.assertEqual(data["analysis"]["original_size"], [400, 300])
            with Image.open(mask_path) as image:
                mask = np.asarray(image)
            self.assertEqual(mask.shape, (300, 400))
            self.assertEqual(set(np.unique(mask)), {0, 255})
            # The ellipse (240 x 120 px) is the subject.
            self.assertAlmostEqual(float((mask > 0).mean()), np.pi * 120 * 60 / (400 * 300), delta=0.03)

    def test_max_side_refuses_large_images(self):
        with tempfile.TemporaryDirectory() as folder:
            path = ellipse_image(Path(folder) / "ellipse.png")
            for command in (["refs", "show", str(path), "--json"], ["refs", "propose", "--kind", "prop", str(path), "--json"]):
                with self.subTest(command[1]), self.assertRaisesRegex(ValueError, "400x300 px, above the 399 px limit"):
                    run(command + ["--root", folder, "--max-side", "399"])

    def test_propose_json(self):
        with tempfile.TemporaryDirectory() as folder:
            path = airship_image(Path(folder) / "airship.png")
            out_path = Path(folder) / "job" / "spec.json"
            code, out, _ = run(["refs", "propose", "--kind", "airship", str(path), "--root", folder, "--region", "galeport",
                                "--out", str(out_path), "--preview", "--json"])
            self.assertEqual(code, 0)
            data = json.loads(out)
            self.assertEqual(data["spec_path"], str(out_path))
            self.assertTrue(Path(data["preview_path"]).exists())
            self.assertEqual(data["spec"], json.loads(out_path.read_text(encoding="utf-8")))
            self.assertEqual(data["spec"]["kind"], "airship")


class BuildJsonTests(unittest.TestCase):
    def _spec(self, folder, **fields):
        spec = {"kind": "crate", "name": "Crate_Json", "kit": "Props", "seed": 3, "params": {}}
        spec.update(fields)
        path = Path(folder) / "spec.json"
        path.write_text(json.dumps(spec), encoding="utf-8")
        return path

    def test_build_json_summary(self):
        with tempfile.TemporaryDirectory() as folder:
            spec = self._spec(folder)
            out = Path(folder) / "out"
            code, stdout, stderr = run(["build", str(spec), "--out", str(out), "--preview", "--json"])
            self.assertEqual(code, 0)
            data = json.loads(stdout)                       # stdout is only the JSON summary
            self.assertIn("Crate_Json (crate)", stderr)     # progress went to stderr
            self.assertEqual([a["name"] for a in data["assets"]], ["Crate_Json"])
            self.assertGreater(data["assets"][0]["triangles"], 0)
            self.assertEqual(data["manifest"], str(out / "manifest.json"))
            self.assertEqual([Path(p).name for p in data["previews"]], ["Crate_Json.png"])
            self.assertTrue(all(Path(p).exists() for p in data["previews"]))

    def test_check_validates_without_building(self):
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder) / "out"
            code, stdout, _ = run(["build", str(self._spec(folder)), "--out", str(out), "--check", "--json"])
            self.assertEqual(code, 0)
            self.assertEqual(json.loads(stdout)["specs"][0]["kind"], "crate")
            self.assertFalse(out.exists())
            code, _, stderr = run(["build", str(self._spec(folder, kind="no_such_kind")), "--check"])
            self.assertEqual(code, 1)
            self.assertIn("unknown kind 'no_such_kind'", stderr)
            with self.assertRaisesRegex(ValueError, "unknown fields"):
                run(["build", str(self._spec(folder, colour="red")), "--check"])

    def test_kinds_json(self):
        code, stdout, _ = run(["kinds", "--json"])
        self.assertEqual(code, 0)
        kinds = {k["kind"]: k["description"] for k in json.loads(stdout)}
        for kind in ("airship", "crate", "rock"):
            self.assertIn(kind, kinds)


if __name__ == "__main__":
    unittest.main()
