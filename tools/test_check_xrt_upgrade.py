"""Verify that the global migration exercises exactly the installed XRT packages."""

import json
import os
import shutil
from pathlib import Path
from subprocess import CompletedProcess
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from check_xrt_upgrade import check_combined, check_lesson, check_upgrade_inputs, digest, tree_hash, verify


class UpgradeInputTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name).resolve()
        self.upgrade = root / "upgrade"
        self.source = self.upgrade / "runtime"
        self.sdk = root / "sdk"
        self.installed = root / "installed"
        self.lesson = "examples/learn/intro.xl"
        self.package = "extlibs/xhttp/src/http.xl"
        for name in (self.lesson, self.package):
            path = self.source / name
            path.parent.mkdir(parents=True)
            path.write_text(name, encoding="utf8")
        self.runtime_hash = tree_hash(self.source)
        self.report = self.upgrade / "report.json"
        self.report.write_text(json.dumps(dict(runtimeSha256=self.runtime_hash)), encoding="utf8")
        self.report_hash = digest(self.report)
        shutil.copytree(self.source, self.installed)
        self.tools = {}
        for name in ("xl", "include/xrt.h"):
            for folder in (self.sdk, self.installed):
                path = folder / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(name, encoding="utf8")
            self.tools[name] = digest(path)

    def check(self):
        check_upgrade_inputs(self.upgrade, self.report_hash, self.runtime_hash, self.sdk, self.tools, self.installed)

    def test_compiler_scratch_is_not_a_lesson(self):
        (self.installed / "tmp").mkdir()
        (self.installed / "tmp/work.c").write_bytes(b"scratch")
        self.check()

    def test_changed_installed_lesson_or_package_rejected(self):
        for name in (self.lesson, self.package):
            path = self.installed / name
            path.write_bytes(b"edited")
            with self.assertRaisesRegex(ValueError, "installed .* changed"):
                self.check()
            shutil.copyfile(self.source / name, path)

    def test_equal_changes_on_both_sides_do_not_match_the_original(self):
        for tree in (self.installed, self.source):
            (tree / self.package).write_bytes(b"replacement")
        with self.assertRaisesRegex(ValueError, "staged migration changed"):
            self.check()

    def test_toolchain_change_on_either_side_rejected(self):
        for name in self.tools:
            for directory in (self.installed, self.sdk):
                path = directory / name
                before = path.read_bytes()
                path.write_bytes(b"replacement")
                with self.assertRaisesRegex(ValueError, "toolchain changed"):
                    self.check()
                path.write_bytes(before)

    def test_host_only_detects_report_change_before_writing_a_receipt(self):
        out = self.sdk.parent / "out"

        def change(*args):
            self.report.write_bytes(self.report.read_bytes() + b" ")
            return dict(runtimeSymbols={}, nativePackages=0)

        with patch("check_xrt_upgrade.check_host", side_effect=change):
            with self.assertRaisesRegex(ValueError, "upgrade report changed"):
                verify(self.sdk / "xl", self.upgrade, out, 1, 30, host_only=True)
        self.assertFalse(out.exists())


class ImportTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.xl = self.root / "sdk/xl"
        self.packages = self.xl.parent / "extlibs"
        self.work = self.root / "work"
        self.work.mkdir()
        self.names = {"xhttp", "xhttp-server"}
        for name in (*self.names, "other", "volc.core"):
            folder = self.packages / name
            folder.mkdir(parents=True)
            (folder / "xlang.package.json").write_text(json.dumps({"name": name}), encoding="utf8")
        self.selected = set(self.names)
        self.calls = []

    def run_compiler(self, command, *, cwd, env, timeout, capture_output):
        self.assertTrue(capture_output)
        self.assertNotIn("XLANG_PACKAGE_PATH", env)
        self.assertNotIn("XLANG_SDK_ROOT", env)
        self.assertEqual(timeout, 60)
        self.assertTrue(cwd.is_relative_to(self.work))
        operation = command[1] if len(command) > 1 else "aot"
        self.calls.append(operation)
        output = b"xrt import check\n"
        if operation == "check":
            output = b"ok\n"
        elif operation == "build":
            files = [command[2], *(self.packages / name / "xlang.package.json" for name in self.selected)]
            report = dict(complete=True, files=[dict(path=str(p), sha256=digest(p)) for p in files])
            command[command.index("--input-report") + 1].write_text(json.dumps(report), encoding="utf8")
            command[-1].write_bytes(b"binary")
            output = b""
        return CompletedProcess(command, 0, output, b"")

    def combined(self, native=None):
        with patch("check_xrt_upgrade.XRT_BINDINGS", sorted(self.names)), \
             patch("check_xrt_upgrade.subprocess.run", side_effect=self.run_compiler):
            return check_combined(self.xl, self.packages, self.work, 60, native or {})

    @patch.dict(os.environ, XLANG_PACKAGE_PATH="outside", XLANG_SDK_ROOT="another-sdk")
    def test_combined_source_kit_runs_in_isolation(self):
        result = self.combined()
        self.assertEqual(result["packages"], sorted(self.names))
        self.assertEqual(result["archives"], {})
        self.assertEqual(self.calls, ["check", "run", "build", "aot"])

    def test_partial_imports_rejected_before_standalone(self):
        self.selected.remove("xhttp")
        with self.assertRaisesRegex(ValueError, "missing installed packages .*xhttp"):
            self.combined()
        self.assertNotIn("aot", self.calls)

    def test_unexpected_consumers_rejected(self):
        self.selected.add("other")
        with self.assertRaisesRegex(ValueError, "unexpected package or archive"):
            self.combined()

    def test_expected_archive_cannot_be_replaced_by_sources(self):
        with self.assertRaisesRegex(ValueError, "unexpected package or archive"):
            self.combined({"xhttp": {}})

    def test_volc_lesson_still_needs_http_dependencies(self):
        self.selected = {"volc.core", "xhttp"}
        fixture = self.work / "lesson.xl"
        fixture.write_bytes(b"")
        lesson = dict(extension=dict(name="volc.core"), stdout="xrt import check\n")
        with patch("check_xrt_upgrade.subprocess.run", side_effect=self.run_compiler):
            with self.assertRaisesRegex(ValueError, "xhttp-client, xhttp-policy"):
                check_lesson(self.xl, fixture, self.packages, lesson, self.work, 60)

    def test_diagnostic_includes_exit_code_and_compiler_error(self):
        result = CompletedProcess([], 3, b"", b"malformed type")
        with patch("check_xrt_upgrade.subprocess.run", return_value=result):
            with self.assertRaisesRegex(ValueError, r"(?s)check failed \(exit 3\).*malformed type"):
                check_combined(self.xl, self.packages, self.work, 60, {})
        self.assertEqual((self.work / "combined/check.err").read_bytes(), result.stderr)


if __name__ == "__main__":
    unittest.main()
