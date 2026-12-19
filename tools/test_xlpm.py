"""Smoke-test the installed xlpm command without using network or installed packages."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from runtime_layout import runtime_directory


XL = runtime_directory(Path(__file__).resolve().parents[1]) / ("xl.exe" if os.name == "nt" else "xl")


class PackageCommands(unittest.TestCase):
    def invoke(self, *args, success=True):
        result = subprocess.run([XL, *args], capture_output=True, timeout=30)
        self.assertEqual(result.returncode == 0, success, (result.stderr + result.stdout)[:1024])
        return result.stdout if success else result.stderr

    def test_help_and_errors(self):
        for command in [("--help",), ("pm",), ("pm", "--help"), ("pm", "-h")]:
            out = self.invoke(*command)
            self.assertIn(b"xl pm explain", out)
            self.assertNotIn(b"xl pkg explain", out)
        for args in [("explain",), ("explain", "bad/name"), ("unknown", "example")]:
            self.assertIn(b"xl pm explain", self.invoke("pm", *args, success=False))

    def test_local_package_and_legacy_alias(self):
        with tempfile.TemporaryDirectory() as tmp:
            package = Path(tmp) / "sample"
            package.mkdir()
            (package / "api.xl").write_text(
                "export func sampleValue() as int\n    return 42\nend\n", encoding="utf8")
            manifest = package / "xlang.package.json"
            manifest.write_text(json.dumps({
                "format": "xlang-package-1", "name": "sample", "version": "1.0.0",
                "abiVersion": "1", "artifact": {"kind": "source", "xlSources": ["api.xl"]},
            }), encoding="utf8")
            for command in ("pm", "pkg"):
                report = json.loads(self.invoke(command, "explain", "sample", "--extlibs", tmp))
                self.assertTrue(report["ok"])
                paths = {Path(f["path"]) for f in report["sourceReport"]["files"]}
                self.assertIn(manifest, paths)


if __name__ == "__main__":
    unittest.main()
