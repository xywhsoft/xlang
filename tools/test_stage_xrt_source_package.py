"""Staging handles alternate path spellings and validates optional sources."""

import json
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import stage_xrt_source_package as staging


class SourcePackageTests(unittest.TestCase):
    def test_same_root_via_parent(self):
        with TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "nested").mkdir()
            staged = staging.stage("xrudp", root / "nested" / ".." / "packages")
            self.assertTrue((staged / "native/xrudp.c").is_file())

    def test_grouped_source_must_be_a_staged_file(self):
        with TemporaryDirectory() as temp:
            root = Path(temp)
            relative = Path("lib/bindings/xmail")
            folder = shutil.copytree(staging.ROOT / relative, root / relative)
            file = folder / "xlang.package.json"
            manifest = json.loads(file.read_bytes())
            packages = root / "packages"
            outside = root / "outside.c"
            outside.touch()
            with patch.object(staging, "ROOT", root):
                for path in ("native/missing.c", "native", str(outside.resolve())):
                    with self.subTest(path=path):
                        manifest["artifact"]["cSourceGroups"][0]["source"] = path
                        file.write_text(json.dumps(manifest), encoding="utf8")
                        with self.assertRaisesRegex(ValueError, "unavailable package input"):
                            staging.stage("xmail", packages)
                        self.assertFalse((packages / "xmail").exists())


if __name__ == "__main__":
    unittest.main()
