"""Scope the learning checker without hiding problems in the requested chapters."""

import json
import os
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_learning_examples as lessons


class ChapterTests(unittest.TestCase):
    def setUp(self):
        work = TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name).resolve()
        source = patch.object(lessons, "SOURCE", self.root)
        source.start()
        self.addCleanup(source.stop)
        self.mail = "extlibs/xmail/message.xl"
        self.http = "extlibs/xhttp/body.xl"
        self.other = "extlibs/xhttp-body/chunk.xl"
        self.rows = [
            dict(path=key, title=key, stdout="ok\n", extension={"name": "demo", "version": "1"})
            for key in (self.mail, self.http, self.other)
        ]
        self.rows[0]["files"] = ["helper.xl"]
        for key in (self.mail, self.http, self.other, "extlibs/xmail/helper.xl"):
            path = self.root / key
            path.parent.mkdir(exist_ok=True, parents=True)
            path.touch()
        self.index = self.root / "extlibs/index/README.md"
        self.index.parent.mkdir()
        self.index.write_text("".join(f"[lesson](../{row['path'][8:]})\n" for row in self.rows), encoding="utf8")
        self.save()

    def save(self):
        (self.root / "catalog.json").write_text(json.dumps(dict(schema=1, lessons=self.rows)), encoding="utf8")

    def test_full_catalog_and_shared_index(self):
        self.assertEqual(lessons.load_catalog(), self.rows)
        picked = lessons.load_catalog(["extlibs/xhttp", "extlibs/xmail", "extlibs/xmail"])
        self.assertEqual(picked, self.rows[:2])

    def test_exact_chapter_scope_keeps_default_strict(self):
        (self.root / self.other).unlink()
        self.assertEqual(lessons.load_catalog(["extlibs/xhttp"]), [self.rows[1]])
        with self.assertRaisesRegex(ValueError, "Catalog/source mismatch"):
            lessons.load_catalog()
        with self.assertRaisesRegex(ValueError, "Catalog/source mismatch"):
            lessons.load_catalog(["extlibs/xhttp-body"])

    def test_reject_unknown_chapter(self):
        for value in ("extlibs", "xmail", "extlibs/xmai", "../extlibs/xmail", self.mail):
            with self.subTest(value=value), self.assertRaisesRegex(ValueError, "Unknown chapter"):
                lessons.load_catalog(["extlibs/xhttp", value])

    def test_install_always_checks_the_full_catalog_first(self):
        (self.root / self.other).unlink()
        (self.root / ("xl.exe" if os.name == "nt" else "xl")).touch()
        argv = ["check_learning_examples.py", "--runtime", str(self.root), "--chapter", "extlibs/xmail", "--install"]
        with patch.object(sys, "argv", argv), patch.object(lessons, "install_lessons") as install:
            with self.assertRaisesRegex(ValueError, "Catalog/source mismatch"):
                lessons.main()
            install.assert_not_called()

    def test_reject_missing_companion(self):
        (self.root / "extlibs/xmail/helper.xl").unlink()
        with self.assertRaisesRegex(ValueError, "Catalog/source mismatch"):
            lessons.load_catalog(["extlibs/xmail"])

    def test_reject_unlisted_file(self):
        (self.root / "extlibs/xmail/spare.xl").touch()
        with self.assertRaisesRegex(ValueError, "Catalog/source mismatch"):
            lessons.load_catalog(["extlibs/xmail"])

    def test_reject_missing_and_broken_links(self):
        for links in ("", "[ok](../xmail/message.xl)\n[bad](../xmail/missing.xl)"):
            self.index.write_text(links, encoding="utf8")
            with self.subTest(links=links), self.assertRaisesRegex(ValueError, "Learning index mismatch"):
                lessons.load_catalog(["extlibs/xmail"])

    def prepare_demo_runtime(self):
        runtime = TemporaryDirectory()
        self.addCleanup(runtime.cleanup)
        self.runtime = Path(runtime.name).resolve()
        for binary in (("xl.exe", "xl.dll", "xlc.dll") if os.name == "nt" else ("xl", "libxl.so", "libxlc.so")):
            (self.runtime / binary).touch()
        package = self.runtime / "extlibs/demo"
        package.mkdir(parents=True)
        manifest = dict(name="demo", version="1")
        (package / "xlang.package.json").write_text(json.dumps(manifest), encoding="utf8")

    def test_work_is_released_after_both_failed_and_successful_lessons(self):
        self.prepare_demo_runtime()
        builds = []

        def run(command, work, env, **options):
            if command[1] == "check":
                self.assertFalse(any(path.exists() for path in builds))
                artifact = work / "artifact"
                artifact.touch()
                builds.append(artifact)
                if len(builds) == 1:
                    raise ValueError("first check failed")
            return "ok\n"

        argv = ["check_learning_examples.py", "--runtime", str(self.runtime)]
        with patch.object(sys, "argv", argv), patch.object(lessons, "run_command", side_effect=run):
            self.assertEqual(lessons.main(), 1)
        self.assertEqual(len(builds), len(self.rows))
        self.assertFalse(any(path.exists() for path in builds))

    def test_workspace_failure_is_recorded_in_the_report(self):
        self.prepare_demo_runtime()
        report = self.runtime / "report.json"
        argv = ["check_learning_examples.py", "--runtime", str(self.runtime), "--report", str(report)]
        with patch.object(sys, "argv", argv), patch.object(
            lessons.tempfile, "TemporaryDirectory", side_effect=OSError("workspace unavailable")
        ), patch.object(lessons, "run_command") as run:
            self.assertEqual(lessons.main(), 1)
            run.assert_not_called()
        result = json.loads(report.read_text(encoding="utf8"))
        self.assertFalse(result["passed"])
        self.assertEqual([item["error"] for item in result["lessons"]], ["workspace unavailable"] * len(self.rows))

    def test_package_root_applies_to_checks_runs_and_transitive_manifests(self):
        for binary in (("xl.exe", "xl.dll", "xlc.dll") if os.name == "nt" else ("xl", "libxl.so", "libxlc.so")):
            (self.root / binary).touch()
        alternate = self.root / "bindings"
        for name in ("demo", "support"):
            folder = alternate / name
            folder.mkdir(parents=True)
            deps = [dict(name="support", version="1")] if name == "demo" else []
            manifest = dict(name=name, version="1", dependencies=deps)
            (folder / "xlang.package.json").write_text(json.dumps(manifest), encoding="utf8")

        report = self.root / "report.json"
        argv = ["check_learning_examples.py", "--runtime", str(self.root), "--chapter", "extlibs/xmail",
                "--package-root", str(alternate), "--report", str(report)]
        with patch.object(sys, "argv", argv), patch.object(lessons, "run_command", return_value="ok\n") as run:
            self.assertEqual(lessons.main(), 0)
        self.assertEqual(run.call_count, 2)
        for call in run.call_args_list:
            self.assertEqual(call.args[2]["XLANG_PACKAGE_PATH"], str(alternate))
        data = json.loads(report.read_text(encoding="utf8"))
        self.assertEqual(data["packageRoot"], str(alternate))
        self.assertEqual(sorted(data["lessons"][0]["packageInputs"]), ["demo", "support"])
        with self.assertRaisesRegex(ValueError, "Install demo"):
            lessons.extension_inputs(self.root, self.rows[0]["extension"])

    def test_stdin_requires_text_but_accepts_explicit_eof(self):
        self.rows[0]["stdin"] = ""
        self.save()
        self.assertEqual(lessons.load_catalog()[0]["stdin"], "")
        for bad in (None, 0, ["one line"]):
            self.rows[0]["stdin"] = bad
            self.save()
            with self.assertRaisesRegex(ValueError, "stdin"):
                lessons.load_catalog()

    def test_only_execution_gets_the_same_input_in_both_modes(self):
        self.prepare_demo_runtime()
        self.rows[0]["stdin"] = "tea\n茶\n"
        self.rows[1]["stdin"] = ""
        self.save()
        argv = ["check_learning_examples.py", "--runtime", str(self.runtime), "--aot"]
        with patch.object(sys, "argv", argv), patch.object(lessons, "run_command", return_value="ok\n") as run:
            self.assertEqual(lessons.main(), 0)
        calls = run.call_args_list
        self.assertEqual(len(calls), 4 * len(self.rows))
        for i, expected in enumerate(("tea\n茶\n", "", None)):
            check, jit, build, program = calls[i * 4:i * 4 + 4]
            self.assertNotIn("stdin_text", check.kwargs)
            self.assertNotIn("stdin_text", build.kwargs)
            self.assertEqual(jit.kwargs.get("stdin_text"), expected)
            self.assertEqual(program.kwargs.get("stdin_text"), expected)

    def test_real_stdin_delivers_utf8_blank_lines_and_eof(self):
        command = [sys.executable, "-X", "utf8", "-c", "import sys; print(repr(sys.stdin.read()))"]
        for sample in ("", "\ntea\n茶", "last line\n"):
            self.assertEqual(lessons.run_command(command, self.root, os.environ, stdin_text=sample),
                             repr(sample) + "\n")

    def test_platform_stderr_requires_explicit_default_and_valid_platform(self):
        self.rows[0]["alternateStderr"] = {"win_x64": "known warning\n"}
        self.save()
        with self.assertRaisesRegex(ValueError, "stderr alternative"):
            lessons.load_catalog(["extlibs/xmail"])
        self.rows[0]["stderr"] = ""
        self.save()
        lessons.load_catalog(["extlibs/xmail"])
        for bad in ({"typo": "known warning\n"}, {"win_x64": "missing newline"}, ["anything"]):
            self.rows[0]["alternateStderr"] = bad
            self.save()
            with self.assertRaisesRegex(ValueError, "stderr alternative"):
                lessons.load_catalog(["extlibs/xmail"])

    def test_stderr_alternative_matches_the_entire_stream(self):
        with patch.object(lessons.subprocess, "run") as run:
            run.return_value.returncode = 0
            run.return_value.stdout = "ok\n"
            accepted = ("", "known warning\n")
            for value in accepted:
                run.return_value.stderr = value
                self.assertEqual(lessons.run_command(["xl"], self.root, {}, expected_stderr=accepted), "ok\n")
            for value, expected in (("known warning\nextra\n", accepted), ("known warning\n", "")):
                run.return_value.stderr = value
                with self.assertRaisesRegex(ValueError, "expected stderr"):
                    lessons.run_command(["xl"], self.root, {}, expected_stderr=expected)

    def test_reject_duplicate_and_missing_output(self):
        self.rows.append(self.rows[0])
        self.save()
        with self.assertRaisesRegex(ValueError, "duplicate"):
            lessons.load_catalog(["extlibs/xmail"])
        self.rows.pop()
        self.rows[0]["stdout"] = "no newline"
        self.save()
        with self.assertRaisesRegex(ValueError, "Expected output"):
            lessons.load_catalog(["extlibs/xmail"])


if __name__ == "__main__":
    unittest.main()
