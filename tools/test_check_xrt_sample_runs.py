"""Guard selective sample runs and their per-command timeout."""

import json
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from check_xrt_sample_runs import CASES, digest, run_samples


class SampleRunTests(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.stage = Path(temporary.name).resolve()
        self.out = self.stage / "samples"
        self.runtime = self.stage / ("win_x64" if os.name == "nt" else "linux_x64")
        self.work = self.runtime / "extlibs/xwork"
        self.lesson = self.work / "examples" / (CASES["xwork"][0] + ".xl")
        self.lesson.parent.mkdir(parents=True)
        self.lesson.write_bytes(b"example")
        self.manifest = self.work / "xlang.package.json"
        self.manifest.write_bytes(b"{}")
        entries = {self.lesson.relative_to(self.runtime).as_posix(): {"sha256": digest(self.lesson)}}
        packages = dict.fromkeys(CASES)
        packages["xwork"] = {"manifestSha256": digest(self.manifest)}
        self.checks = dict(passed=1, total=1, toolchain={}, revision="test", packages=packages, examples=entries)
        self.report = self.stage / "report.json"
        self.report.write_text(json.dumps(self.checks), encoding="utf8")

    def test_selection_and_timeout(self):
        def command(args, **options):
            if "build" in args:
                inputs = args[args.index("--input-report") + 1]
                files = [{"path": str(p), "sha256": digest(p)} for p in (self.lesson, self.manifest)]
                inputs.write_text(json.dumps(dict(complete=True, files=files)), encoding="utf8")
                args[-1].write_bytes(b"program")
            return subprocess.CompletedProcess(args, 0, CASES["xwork"][1].encode(), b"")

        with patch("check_xrt_sample_runs.subprocess.run", side_effect=command) as proc:
            self.assertTrue(run_samples(self.stage, self.out, 1, timeout=1200, packages=["xwork"]))
        self.assertEqual([c.kwargs["timeout"] for c in proc.call_args_list], [1200, 1200, 1200])
        data = json.loads((self.out / "report.json").read_bytes())
        self.assertEqual(set(data["cases"]), {"xwork"})
        self.assertEqual(data["total"], 1)
        self.assertFalse(data["allPackages"])
        self.assertEqual(data["timeoutSeconds"], 1200)

    def test_timeout_is_a_recorded_failure(self):
        with patch("check_xrt_sample_runs.subprocess.run", side_effect=subprocess.TimeoutExpired("xl", 240)):
            self.assertFalse(run_samples(self.stage, self.out, 1, packages=["xwork"]))
        data = json.loads((self.out / "report.json").read_bytes())
        self.assertEqual(data["passed"], 0)
        self.assertIn("240", data["cases"]["xwork"]["error"])

    def test_invalid_selection_leaves_no_output(self):
        for packages in ([], ["one"], ["xwork", "xwork"]):
            with self.subTest(packages=packages), self.assertRaises(ValueError):
                run_samples(self.stage, self.out, 1, packages=packages)
        for jobs, timeout in ((0, 1), (1, 0)):
            with self.assertRaises(ValueError):
                run_samples(self.stage, self.out, jobs, timeout=timeout)
        self.assertFalse(self.out.exists())

    def test_partial_stage_rejected_even_for_one_package(self):
        self.checks["packages"].pop("xmqtt")
        self.report.write_text(json.dumps(self.checks), encoding="utf8")
        with self.assertRaisesRegex(ValueError, "stage all"):
            run_samples(self.stage, self.out, 1, packages=["xwork"])
        self.assertFalse(self.out.exists())

    def test_stale_lesson_rejected_before_running(self):
        self.lesson.write_bytes(b"modified")
        with patch("check_xrt_sample_runs.subprocess.run") as proc:
            self.assertFalse(run_samples(self.stage, self.out, 1, packages=["xwork"]))
        proc.assert_not_called()

    def test_kit_drift_is_rejected_before_jit(self):
        self.checks["extlibsSha256"] = "0" * 64
        self.report.write_text(json.dumps(self.checks), encoding="utf8")
        with patch("check_xrt_sample_runs.subprocess.run") as proc, \
             self.assertRaisesRegex(ValueError, "changed after xl check"):
            run_samples(self.stage, self.out, 1, packages=["xwork"])
        proc.assert_not_called()

    def test_native_kit_requires_recorded_archive(self):
        archive = self.work / "test.a"
        archive.write_bytes(b"test")
        self.checks["packages"]["xwork"]["static"] = dict(file=archive.name, sha256=digest(archive))
        self.report.write_text(json.dumps(self.checks), encoding="utf8")

        def command(args, **options):
            if "build" in args:
                inputs = args[args.index("--input-report") + 1]
                files = [{"path": str(p), "sha256": digest(p)} for p in (self.lesson, self.manifest)]
                inputs.write_text(json.dumps(dict(complete=True, files=files)), encoding="utf8")
                args[-1].write_bytes(b"program")
            return subprocess.CompletedProcess(args, 0, CASES["xwork"][1].encode(), b"")

        with patch("check_xrt_sample_runs.subprocess.run", side_effect=command) as proc:
            self.assertFalse(run_samples(self.stage, self.out, 1, packages=["xwork"]))
            self.assertEqual(proc.call_count, 2)
        row = json.loads((self.out / "report.json").read_bytes())["cases"]["xwork"]
        self.assertIn("installed static archive", row["error"])


if __name__ == "__main__":
    unittest.main()
