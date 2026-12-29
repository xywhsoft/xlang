"""Exercise preview isolation, dependency versions and compiler-selected package paths."""
import json
import sys
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile

from stage_core_extlibs import MANIFEST, main, check_sources, read_diagnostics, resolve_dependencies, sha, unpack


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

    def preview(self, verify_only, error=False):
        def verify(work, store):
            self.scratch = work
            (work / "workflow.exe").write_bytes(b"temporary")
            if error:
                raise RuntimeError("compiler error")
            (work / "extlibs").mkdir()
            (work / "extlibs/pkg").write_bytes(b"package")
            return {"packages": {"pkg": {}}, "runtimeDependencies": {}}

        args = ["stage_core_extlibs.py", "--work", str(self.work)]
        if verify_only:
            args.append("--verify-only")
        with patch.object(sys, "argv", args), patch("stage_core_extlibs.WINDOWS", True), \
                patch("stage_core_extlibs.verify_preview", side_effect=verify):
            main()

    def test_export_without_compilation_files(self):
        self.preview(False)
        self.assertFalse(self.scratch.exists())
        destination, = self.work.iterdir()
        self.assertEqual({p.name for p in destination.iterdir()}, {"extlibs", "verification.json"})
        self.assertEqual((destination / "extlibs/pkg").read_bytes(), b"package")

    def test_verify_only_leaves_a_receipt(self):
        self.preview(True)
        self.assertFalse(self.scratch.exists())
        receipt, = self.work.iterdir()
        data = json.loads(receipt.read_bytes())
        self.assertTrue(data["scratchRemoved"])
        self.assertIsNone(data["preview"])

    def test_compiler_error_cleans_workspace(self):
        with self.assertRaisesRegex(RuntimeError, "compiler error"):
            self.preview(False, error=True)
        self.assertFalse(list(self.work.iterdir()))

    def test_metadata_and_existing_files(self):
        path = self.archive()
        package = unpack(path, sha(path), "pkg", self.work)
        self.assertEqual(json.loads(self.manifest.read_bytes()), self.spec)
        self.assertEqual((package / "LICENSE").read_bytes(), b"notice\n")
        with self.assertRaises(FileExistsError):
            unpack(path, sha(path), "pkg", self.work)

    def test_diagnostics_requires_an_editable_table_with_every_reading(self):
        target = self.work / "diagnostics.pptx"

        def table(last):
            rows = [["批次", "最近图样", "均方偏差"], ["1", "平稳", "0"], ["2", "整体偏高", "4"], ["3", "单点突增", last]]
            cells = ["".join(f"<a:tc><a:t>{value}</a:t></a:tc>" for value in row) for row in rows]
            return "<a:tbl>" + "".join(f"<a:tr>{row}</a:tr>" for row in cells) + "</a:tbl>"

        def write(body):
            with zipfile.ZipFile(target, "w") as archive:
                archive.writestr("ppt/slides/slide1.xml",
                                 f'<root xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main">{body}</root>')

        write(table("16"))
        self.assertEqual(read_diagnostics(target), {"sha256": sha(target), "dataRows": 3})
        for bad in ("<a:t>16</a:t>", table("16") * 2, table("8")):
            write(bad)
            with self.assertRaises(ValueError):
                read_diagnostics(target)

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
