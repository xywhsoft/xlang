"""Exercise preview isolation, dependency versions and compiler-selected package paths."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile

from stage_core_extlibs import MANIFEST, check_sources, resolve_dependencies, sha, unpack


class StagingTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.work = Path(scratch.name).resolve()
        self.extlibs = self.work / "extlibs"
        self.runtime = self.work / "runtime"
        self.spec = {"name": "pkg", "version": "2.0", "abiVersion": "1"}
        self.manifest = self.extlibs / "pkg" / MANIFEST

    def archive(self, extra=None):
        path = self.work / "test.zip"
        with zipfile.ZipFile(path, "w") as output:
            output.writestr(f"extlibs/pkg/{MANIFEST}", json.dumps(self.spec))
            output.writestr("extlibs/pkg/LICENSE", b"notice\n")
            if extra:
                output.writestr(extra, b"other")
        return path

    def test_metadata_and_existing_files(self):
        path = self.archive()
        package = unpack(path, sha(path), "pkg", self.work)
        self.assertEqual(json.loads(self.manifest.read_bytes()), self.spec)
        self.assertEqual((package / "LICENSE").read_bytes(), b"notice\n")
        with self.assertRaises(FileExistsError):
            unpack(path, sha(path), "pkg", self.work)

    def test_wrong_hash(self):
        with self.assertRaises(ValueError):
            unpack(self.archive(), "0" * 64, "pkg", self.work)
        self.assertFalse(self.extlibs.exists())

    def test_other_package_and_ambiguous_paths(self):
        for i, path in enumerate(["extlibs/other/file", "extlibs/pkg/../other", "extlibs/pkg/license",
                                  "extlibs/pkg/CON:other", "extlibs/pkg/a./b"]):
            with self.subTest(path=path), self.assertRaises(ValueError):
                archive = self.archive(path)
                unpack(archive, sha(archive), "pkg", self.work / str(i))

    def test_runtime_dependency_and_abi(self):
        dependency = {"name": "zip", "version": "1.0", "abiVersion": "1"}
        (self.runtime / "zip").mkdir(parents=True)
        (self.runtime / "zip" / MANIFEST).write_text(json.dumps(dependency), encoding="utf-8")
        self.spec["dependencies"] = [dependency]
        specs = {"pkg": self.spec}
        records = resolve_dependencies(self.extlibs, specs, self.runtime)
        self.assertEqual(set(records), {"zip"})
        dependency["abiVersion"] = "2"
        with self.assertRaises(ValueError):
            resolve_dependencies(self.extlibs, specs, self.runtime)

    @patch("stage_core_extlibs.command")
    @patch("stage_core_extlibs.XL")
    def test_csv_runtime_dependency_is_required_at_its_own_path(self, xl, command):
        xl.parent = self.runtime
        folder = self.runtime / "extlibs/csv"
        folder.mkdir(parents=True)
        manifest = folder / MANIFEST
        manifest.write_text("{}", encoding="utf-8")
        item = {"path": str(manifest), "rawSha256": sha(manifest)}
        report = {"ok": True, "sourceReport": {"complete": True, "files": [item]}}
        args = (self.work / "test.xl", self.work, {}, ["csv"], {}, {"csv": {}})
        command.return_value = json.dumps(report)
        self.assertEqual(check_sources(*args), {"csv"})
        item["rawSha256"] = "0" * 64
        command.return_value = json.dumps(report)
        with self.assertRaises(ValueError):
            check_sources(*args)
        report["sourceReport"]["files"] = []
        command.return_value = json.dumps(report)
        with self.assertRaises(ValueError):
            check_sources(*args)

    @patch("stage_core_extlibs.command")
    def test_reject_selected_runtime_copy_even_when_identical(self, command):
        path = self.archive()
        unpack(path, sha(path), "pkg", self.work)
        item = {"path": str(self.manifest), "rawSha256": sha(self.manifest)}
        result = {"ok": True, "sourceReport": {"complete": True, "files": [item]}}
        args = (self.work / "test.xl", self.work, {}, ["pkg"], {"pkg": self.spec}, {})
        command.return_value = json.dumps(result)
        self.assertEqual(check_sources(*args), {"pkg"})
        item["path"] = str(self.runtime / "pkg" / MANIFEST)
        command.return_value = json.dumps(result)
        with self.assertRaises(ValueError):
            check_sources(*args)
        result["sourceReport"]["files"] = []
        command.return_value = json.dumps(result)
        with self.assertRaises(ValueError):
            check_sources(*args)


if __name__ == "__main__":
    unittest.main()
