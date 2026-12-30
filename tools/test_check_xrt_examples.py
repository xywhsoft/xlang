"""Check the SDK inputs required by the isolated XRT example runner."""

import io
import json
import os
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from check_xrt_examples import (
    check, check_combined_imports, check_kit_lessons, copy_kit, digest, stage_toolchain,
)


class ToolchainStagingTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.xl = root / "sdk/xl"
        self.runtime = root / "test"
        self.include = self.xl.parent / "include"
        self.include.mkdir(parents=True)
        self.runtime.mkdir()
        self.xl.write_bytes(b"compiler")
        self.headers = ("xrt.h", "xl_foreign_net.h", "xl_foreign_error.h")
        for name in self.headers:
            (self.include / name).write_bytes(name.encode("ascii"))

    @patch("check_xrt_examples.subprocess.run")
    def test_combined_imports_use_one_unit_in_stable_order(self, run):
        run.return_value = subprocess.CompletedProcess([], 0, b"ok\n")
        env = {"TEST": "test"}
        result = check_combined_imports(self.xl, ["xwork", "xhttp-server"], self.runtime, env, 42)
        probe = self.runtime / "combined-imports.xl"
        self.assertEqual(probe.read_text().splitlines()[:2], [
            'import "xhttp-server" as xrt_pkg_0', 'import "xwork" as xrt_pkg_1'])
        self.assertEqual(result, dict(packages=["xhttp-server", "xwork"], sha256=digest(probe), passed=True))
        run.assert_called_once_with([self.xl, "check", probe], cwd=self.xl.parent, env=env,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=42)

    @patch("check_xrt_examples.subprocess.run")
    def test_combined_imports_reject_collisions_timeout_or_unexpected_output(self, run):
        args = (self.xl, ["xhttp-client", "xhttp-server"], self.runtime, {}, 30)
        for code, text in ((1, "HttpWorkerStats"), (7, "ok"), (0, "bad output")):
            run.return_value = subprocess.CompletedProcess([], code, text.encode())
            with self.assertRaisesRegex(ValueError, f"combined XRT imports failed .*{code}.*{text}"):
                check_combined_imports(*args)
        run.side_effect = subprocess.TimeoutExpired("xl", 30)
        self.assertRaisesRegex(ValueError, "timeout", check_combined_imports, *args)

    def test_invalid_combined_imports_are_never_written(self):
        for names in ([], ['xhttp"'], ["xhttp\nxwork"]):
            self.assertRaisesRegex(ValueError, "invalid XRT", check_combined_imports,
                                   self.xl, names, self.runtime, {}, 30)
        self.assertFalse((self.runtime / "combined-imports.xl").exists())

    def test_compiler_headers_in_input_report(self):
        (self.include / "unrelated.h").write_bytes(b"other")
        tools = stage_toolchain(self.xl, self.runtime)
        self.assertEqual(set(tools), {"xl", *("include/" + n for n in self.headers)})
        for key, value in tools.items():
            self.assertEqual(value, digest(self.xl.parent / key))
            self.assertEqual(value, digest(self.runtime / key))
        self.assertFalse((self.runtime / "include/unrelated.h").exists())

    def test_incomplete_sdk_fails_before_staging(self):
        (self.include / "xl_foreign_error.h").unlink()
        with self.assertRaisesRegex(ValueError, r"xl_foreign_error\.h"):
            stage_toolchain(self.xl, self.runtime)
        self.assertEqual(list(self.runtime.iterdir()), [])

    def test_kit_checks_sdk_and_copies_exact_files(self):
        from eco_packages import digest as tree_hash

        kit = self.runtime / "kit"
        src = kit / "runtime"
        target = self.runtime / ("win_x64" if os.name == "nt" else "linux_x64")
        header = self.include / "xrt.h"
        doc = src / "examples/README.md"
        doc.parent.mkdir(parents=True)
        doc.write_bytes(b"guide")
        package = src / "extlibs/xwork"
        package.mkdir(parents=True)
        library = package / "lib.so"
        archive = package / "lib.a"
        library.write_bytes(b"shared")
        archive.write_bytes(b"static")
        info = dict(sdkXrtHeaderSha256=digest(header), platform=target.name,
                    shared=dict(file=library.name, sha256=digest(library)),
                    static=dict(file=archive.name, sha256=digest(archive)))
        inputs = dict(revision="1", products={"xwork": {}})
        data = dict(revision="1", packages={"xwork": dict(sha256=tree_hash(package), native=info)},
                    runtimeSha256=tree_hash(src))
        (kit / "report.json").write_text(json.dumps(data), encoding="utf8")
        wrong = self.include / "xl_foreign_net.h"
        self.assertRaisesRegex(ValueError, "SDK", copy_kit, kit, target, inputs, wrong)
        archive.write_bytes(b"changed")
        self.assertRaisesRegex(ValueError, "differs", copy_kit, kit, target, inputs, header)
        self.assertFalse(target.exists())
        archive.write_bytes(b"static")
        # Even matching provider and SDK hashes cannot qualify XWORK without its five peers.
        with self.assertRaises(FileNotFoundError):
            copy_kit(kit, target, inputs, header)
        self.assertFalse(target.exists())
        with patch("check_xwork.check_work_contract") as verify_work:
            self.assertEqual(copy_kit(kit, target, inputs, header), data)
            verify_work.assert_called_once_with(src / "extlibs")
        self.assertEqual(tree_hash(target), tree_hash(src))

    def test_lesson_line_endings_are_symmetric_but_contents_must_match(self):
        source = self.runtime / "bindings/xhttp-client/examples/request.xl"
        source.parent.mkdir(parents=True)
        package = self.runtime / "kit/xhttp-client"
        lesson = package / "examples/request.xl"
        lesson.parent.mkdir(parents=True)
        original = b"import xhttp\n// \xe8\xaf\xb7\xe6\xb1\x82\n"
        windows = original.replace(b"\n", b"\r\n")
        with patch("check_xrt_examples.BINDINGS", self.runtime / "bindings"):
            for a, b in ((original, windows), (windows, original), (original, original)):
                source.write_bytes(a)
                lesson.write_bytes(b)
                check_kit_lessons(package, [lesson], {"examples": 1})
            for changed in (original.rstrip(), original.replace(b"\n", b"\r"), b"\xef\xbb\xbf" + original,
                            original.replace(b"xhttp", b"xmail"), original + b"\n"):
                with self.subTest(value=changed), self.assertRaisesRegex(ValueError, "stale"):
                    lesson.write_bytes(changed)
                    check_kit_lessons(package, [lesson], {"examples": 1})

    def test_lessons_match_both_mqtt_directories_and_tls_fixture(self):
        with patch("check_xrt_examples.ROOT", self.runtime), \
             patch("check_xrt_examples.BINDINGS", self.runtime / "bindings"):
            pkg = self.runtime / "out/xmqtt"
            sources = ["bindings/xmqtt/examples/plain.xl", "bindings/xmqtt/hosted/examples/message.xl",
                       "examples/learn/stdlib/21-tls/tls_lesson_identity.xl"]
            paths = []
            for key in sources:
                original = self.runtime / key
                original.parent.mkdir(parents=True)
                original.write_bytes(b"test\r\n")
                path = pkg / "examples" / original.name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"test\n")
                paths.append(path)
            row = dict(native=True, examples=3)
            check_kit_lessons(pkg, paths, row)
            self.assertRaisesRegex(ValueError, "incomplete", check_kit_lessons, pkg, paths[:-1], row)
            paths[1].write_bytes(b"stale")
            self.assertRaisesRegex(ValueError, "stale", check_kit_lessons, pkg, paths, row)


class ExampleCleanupTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.out = self.root / "result"
        self.compiler = self.root / "xl"
        self.compiler.write_bytes(b"compiler")
        self.inputs = {"revision": "1", "products": {"xa": {"manifestSha256": digest(self.compiler)}}}
        self.temporary = []

    def stage(self, name, base):
        package = base / name
        (package / "examples").mkdir(parents=True)
        (package / "xlang.package.json").write_bytes(b"compiler")
        (package / "examples/run.xl").write_bytes(b"test")
        return package

    def invoke(self, response):
        with patch("check_xrt_examples.audit", return_value=self.inputs), \
                patch("check_xrt_examples.stage", side_effect=self.stage), \
                patch("check_xrt_examples.stage_toolchain", return_value={}), \
                patch("check_xrt_examples.BINDINGS", self.root / "bindings"), \
                patch("check_xrt_examples.example_layout", return_value=(
                    None, None, set(), {"xa": {"programs": 1, "support": 0}})), \
                patch("check_xrt_examples.subprocess.run", side_effect=response):
            self.stage("xa", self.root / "bindings")
            return check(self.compiler, self.root, self.out, 1, report_only=self.report_only)

    def exercise(self, cmd, *, env, **options):
        tmp = Path(env["TMP"])
        self.assertEqual(env["TEMP"], env["TMPDIR"])
        self.assertEqual(env["TEMP"], str(tmp))
        self.assertTrue(tmp.resolve().is_relative_to(self.root.resolve()))
        self.assertFalse(any(p.exists() for p in self.temporary))
        self.temporary.append(tmp)
        (tmp / "compiler.tmp").write_bytes(b"temporary")
        if cmd[2].name == "run.xl" and self.failure:
            raise self.failure
        return subprocess.CompletedProcess(cmd, 0, b"ok\n")

    def assert_clean(self):
        self.assertEqual(len(self.temporary), 2)
        self.assertFalse(any(p.parent.exists() for p in self.temporary))
        self.assertEqual(self.compiler.read_bytes(), b"compiler")
        self.assertEqual((self.root / "bindings/xa/examples/run.xl").read_bytes(), b"test")

    def test_report_only_discards_compiler_and_sources(self):
        self.report_only, self.failure = True, None
        self.assertTrue(self.invoke(self.exercise))
        self.assertEqual(list(self.out.iterdir()), [self.out / "report.json"])
        self.assert_clean()

    def test_checked_stage_remains_usable_for_followup_tools(self):
        self.report_only, self.failure = False, None
        self.assertTrue(self.invoke(self.exercise))
        runtime = self.out / ("win_x64" if os.name == "nt" else "linux_x64")
        self.assertTrue((runtime / "extlibs/xa/examples/run.xl").is_file())
        report = json.loads((self.out / "report.json").read_bytes())
        self.assertEqual(report["combinedImports"]["sha256"], digest(self.out / "combined-imports.xl"))
        self.assert_clean()

    def test_timeout_retains_only_diagnostics(self):
        self.report_only, self.failure = False, subprocess.TimeoutExpired("xl", 1)
        self.assertFalse(self.invoke(self.exercise))
        self.assertEqual(list(self.out.iterdir()), [self.out / "report.json"])
        report = json.loads((self.out / "report.json").read_bytes())
        self.assertEqual(report["examples"]["extlibs/xa/examples/run.xl"]["diagnostic"], "timeout")
        self.assert_clean()

    def test_interrupted_run_does_not_publish(self):
        self.report_only, self.failure = False, KeyboardInterrupt()
        with self.assertRaises(KeyboardInterrupt):
            self.invoke(self.exercise)
        self.assertFalse(self.out.exists())
        self.assert_clean()

    def test_preexisting_directory_is_not_reused(self):
        self.out.mkdir()
        data = self.out / "report.json"
        data.write_bytes(b"keep")
        with self.assertRaises(FileExistsError):
            check(self.compiler, self.root, self.out, 1, report_only=True)
        self.assertEqual(data.read_bytes(), b"keep")


class RestoreKitTests(unittest.TestCase):
    def setUp(self):
        from eco_packages import digest as tree_hash

        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.compiler = self.root / "sdk/xl"
        self.compiler.parent.mkdir()
        self.compiler.write_bytes(b"compiler")
        headers = self.compiler.parent / "include"
        headers.mkdir()
        for name in ("xrt.h", "xl_foreign_net.h", "xl_foreign_error.h"):
            (headers / name).write_text(name, encoding="ascii")
        self.kit = self.root / "kit"
        runtime = self.kit / "runtime"
        (runtime / "examples").mkdir(parents=True)
        package = runtime / "extlibs/xa"
        (package / "examples").mkdir(parents=True)
        for name in ("first.xl", "helper.xl", "second.xl"):
            (package / "examples" / name).write_text(name, encoding="ascii")
        (package / "xlang.package.json").write_bytes(b"package")
        self.inputs = dict(revision="rev", products={"xa": {}})
        self.packages = runtime / "extlibs"
        report = dict(revision="rev", runtimeSha256=tree_hash(runtime),
                      packages={"xa": dict(sha256=tree_hash(package), examples=3)})
        (self.kit / "report.json").write_text(json.dumps(report), encoding="utf8")
        self.layout = (None, None, {"xa/examples/helper.xl"}, {"xa": {"programs": 2, "support": 1}})
        self.out = self.root / "new"
        self.prior = self.root / "initial/report.json"
        self.calls = []
        self.invoke(self.prior.parent)
        self.assertEqual(self.calls, ["combined-imports.xl", "first.xl", "helper.xl", "second.xl"])
        self.assertIn("Checked 2/3 lesson files", self.log.getvalue())
        self.assertIn("Checked 3/3 lesson files", self.log.getvalue())
        self.calls.clear()

    def invoke(self, out, prior=None, *, fail_import=False, report_only=True):
        def run(command, **kwargs):
            self.calls.append(command[2].name)
            return subprocess.CompletedProcess(command, int(fail_import), b"ok")

        self.log = io.StringIO()
        with patch("check_xrt_examples.audit", return_value=self.inputs), \
                patch("check_xrt_examples.BINDINGS", self.packages), \
                patch("check_xrt_examples.example_layout", return_value=self.layout), \
                patch("check_xrt_examples.subprocess.run", side_effect=run), patch("sys.stdout", self.log):
            self.assertTrue(check(self.compiler, self.root, out, 1, kit=self.kit,
                                  report_only=report_only, restore_from=prior, progress_every=2))

    def test_restore_reruns_imports_and_attributes_only_the_original_lesson_results(self):
        original = self.prior.read_bytes()
        self.invoke(self.out, self.prior, report_only=False)
        self.assertEqual(self.calls, ["combined-imports.xl"])
        self.assertIn("Compared 3/3 lesson files", self.log.getvalue())
        self.assertNotIn("passed xl check", self.log.getvalue())
        report = json.loads((self.out / "report.json").read_bytes())
        self.assertEqual(report.pop("restoredFromSha256"), digest(self.prior))
        self.assertEqual(report, json.loads(original))
        self.assertEqual(original, self.prior.read_bytes())
        self.assertEqual(report["combinedImports"]["sha256"], digest(self.out / "combined-imports.xl"))
        self.assertTrue((self.out / ("win_x64" if os.name == "nt" else "linux_x64") / "xl").exists())
        self.assertFalse(list(self.root.glob("lessons-*")))

    def test_restore_requires_kit_and_rechecks_combined_before_publishing(self):
        with self.assertRaisesRegex(ValueError, "requires the original kit"):
            check(self.compiler, self.root, self.out, 1, restore_from=self.prior)
        with self.assertRaisesRegex(ValueError, "combined XRT imports failed"):
            self.invoke(self.out, self.prior, fail_import=True)
        self.assertEqual(self.calls, ["combined-imports.xl"])
        self.assertFalse(self.out.exists())
        self.assertFalse(list(self.root.glob("lessons-*")))

    def test_reject_drift_failure_extra_lessons_and_second_hand_results(self):
        bad = self.root / "bad.json"
        for key, value in (("revision", "other"), ("kitSha256", "other"), ("toolchain", {}),
                           ("combinedImports", {}), ("passed", 2), ("packages", {}), ("total", 4),
                           ("restoredFromSha256", "old"), ("examples", {}), ("exampleCounts", {})):
            with self.subTest(key=key), self.assertRaises(ValueError):
                bad.write_text(json.dumps(dict(json.loads(self.prior.read_bytes()), **{key: value})), encoding="utf8")
                self.invoke(self.out, bad)
        for key, value in (("role", "program"), ("sha256", "other"), ("passed", False),
                           ("passed", 1), ("diagnostic", "timeout"), ("extra", True)):
            with self.subTest(key=key, value=value), self.assertRaises(ValueError):
                prior = json.loads(self.prior.read_bytes())
                rows = prior["examples"]
                row = rows["extlibs/xa/examples/helper.xl"]
                if key == "extra":
                    rows["extra.xl"] = row
                else:
                    row[key] = value
                bad.write_text(json.dumps(prior), encoding="utf8")
                self.invoke(self.out, bad)
        self.assertFalse(self.out.exists())
        self.assertFalse(list(self.root.glob("lessons-*")))

    def test_changed_compiler_requires_a_fresh_check(self):
        self.compiler.write_bytes(b"new compiler")
        with self.assertRaisesRegex(ValueError, "prior report differs"):
            self.invoke(self.out, self.prior)
        self.assertFalse(self.out.exists())
        self.assertFalse(list(self.root.glob("lessons-*")))


if __name__ == "__main__":
    unittest.main()
