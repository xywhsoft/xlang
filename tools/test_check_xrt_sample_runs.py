"""Guard selective sample runs and their per-command timeout."""

import json
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from check_xrt_sample_runs import CASES, digest, main, run_samples
from xrt_example_practice import PRACTICE, exercises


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

    @staticmethod
    def record_build(inputs, image, files):
        image.write_bytes(b"program")
        artifact = dict(path=str(image), sha256=digest(image))
        inputs.write_text(json.dumps(dict(complete=True, files=files, artifact=artifact)), encoding="utf8")

    def test_reviewed_outputs_cover_each_guided_program_and_mqtt_profile(self):
        from xrt_example_outputs import catalog

        basic = catalog(hosted_mqtt=False)
        native = catalog(hosted_mqtt=True)
        self.assertEqual(native.keys(), CASES.keys())
        for name, (stem, text) in CASES.items():
            self.assertEqual(basic[name][stem], text)
            for other, _, output in exercises(name, stem):
                self.assertEqual(basic[name][other], output)
            if name != "xmqtt":
                self.assertEqual(basic[name], native[name])
        self.assertTrue(basic["xmqtt"].items() < native["xmqtt"].items())
        self.assertIn("publish_over_verified_tls", native["xmqtt"])
        self.assertNotIn("publish_over_verified_tls", basic["xmqtt"])
        self.assertIn("interop/ws_write", basic["xtp"])

    def test_reviewed_refuses_unknown_missing_and_unchecked_programs(self):
        self.checks["packages"]["xmqtt"] = {}
        entry = next(iter(self.checks["examples"].values()))
        entry["role"] = "program"
        first = self.lesson.stem
        for outputs in ({}, {first: "ok", "absent": "bad"}):
            with patch("xrt_example_outputs.catalog", return_value={"xwork": outputs}), \
                    patch("check_xrt_sample_runs.subprocess.run") as run:
                self.report.write_text(json.dumps(self.checks))
                with self.assertRaisesRegex(ValueError, "review required"):
                    run_samples(self.stage, self.out, 1, packages=["xwork"], reviewed=True)
                run.assert_not_called()
                self.assertFalse(self.out.exists())
        entry["role"] = "support"
        self.report.write_text(json.dumps(self.checks))
        with patch("xrt_example_outputs.catalog", return_value={"xwork": {first: "ok"}}):
            with self.assertRaisesRegex(ValueError, "review required"):
                run_samples(self.stage, self.out, 1, packages=["xwork"], reviewed=True)
        with self.assertRaises(ValueError):
            run_samples(self.stage, self.out, 1, practice=True, reviewed=True)

    def test_reviewed_programs_keep_fixture_files_out_of_the_run_list(self):
        from xrt_example_outputs import reviewed_programs

        self.checks["packages"]["xmqtt"] = {}
        self.checks["examples"] = {
            "extlibs/xtp/examples/interop/ws_write.xl": {"role": "program"},
            "extlibs/xtp/examples/common.xl": {"role": "support"},
            "extlibs/xwork/examples/unrelated.xl": {"role": "program"},
        }
        with patch("xrt_example_outputs.catalog", return_value={"xtp": {"interop/ws_write": "ok"}}):
            self.assertEqual(reviewed_programs(self.checks, ["xtp"]), [("xtp", "interop/ws_write", "ok")])

    def test_reviewed_disallows_unsafe_paths_and_duplicate_outputs(self):
        from xrt_example_outputs import _outputs

        for key in ("../lesson", "", "a/./b", "a//b", "/tmp/c", "a\\b", "C:/user"):
            with self.assertRaises(ValueError):
                _outputs({key: "ok"})
        with self.assertRaises(ValueError):
            _outputs({"case": "ok"}, {"case.xl": "other"})

    def test_account_input_uses_only_a_temporary_store(self):
        from check_xrt_sample_runs import account_fixture

        original = {"XACME_STORE_ROOT": "user-store", "XACME_DIRECTORY": "user-directory"}
        with patch("check_xrt_sample_runs.subprocess.run") as runner:
            env = account_fixture(self.stage, "xl", runner, original)
        self.assertEqual(original["XACME_STORE_ROOT"], "user-store")
        self.assertEqual(original["XACME_DIRECTORY"], "user-directory")
        self.assertEqual(env["XACME_STORE_ROOT"], str(self.stage / "sample-store"))
        self.assertTrue((self.stage / "sample-store").is_dir())
        self.assertEqual(env["XACME_DIRECTORY"], "https://ca.example.test/directory")
        runner.assert_called_once_with(["xl", "run", self.stage / "prepare.xl"], self.stage, env)

    def test_guided_catalog(self):
        self.assertEqual(PRACTICE.keys(), CASES.keys())
        self.assertEqual(len(CASES), 25)
        for name, (first, _) in CASES.items():
            self.assertEqual(len(exercises(name, first)), 2)

    def test_invalid_practice_stems_and_outputs(self):
        first = CASES["xwork"][0]
        valid = ("extra", "Read", "1")
        for rows in ((), (valid,), (valid, valid), (valid, (first, "Read", "2")),
                     (valid, ("../import", "Read", "2")), (valid, ("test", "", "1")),
                     (valid, ("test", "Read", "1 "))):
            with self.subTest(rows=rows), patch.dict(PRACTICE, xwork=rows):
                with self.assertRaises(ValueError):
                    run_samples(self.stage, self.out, 1, packages=["xwork"], practice=True)
                self.assertFalse(self.out.exists())

    def test_guided_run_uses_each_source_and_its_own_output(self):
        stem, expected = CASES["xwork"]
        outputs = {stem: expected}
        for name, _, text in exercises("xwork", stem):
            path = self.lesson.with_name(name + ".xl")
            outputs[name] = text
            path.write_text(text, encoding="utf8")
            self.checks["examples"][path.relative_to(self.runtime).as_posix()] = dict(
                role="program", sha256=digest(path))
        self.checks.update(passed=3, total=3)
        self.report.write_text(json.dumps(self.checks))

        def command(args, **kwargs):
            case = kwargs["cwd"].name
            if len(args) > 1:
                self.assertEqual(args[2].stem, case)
            if "build" in args:
                inputs = args[args.index("--input-report") + 1]
                files = [{"path": str(p), "sha256": digest(p)} for p in (args[2], self.manifest)]
                self.record_build(inputs, args[-1], files)
            return subprocess.CompletedProcess(args, 0, outputs[case].encode(), b"")

        with patch("check_xrt_sample_runs.subprocess.run", side_effect=command) as proc:
            self.assertTrue(run_samples(self.stage, self.out, 2, packages=["xwork"], practice=True))
        self.assertEqual(proc.call_count, 9)
        result = json.loads((self.out / "report.json").read_bytes())
        self.assertTrue(result["practice"])
        self.assertEqual(result["packageCount"], 1)
        self.assertEqual(result["passed"], 3)
        for key, text in outputs.items():
            row = result["cases"]["xwork/" + key]
            self.assertEqual((row["jit"], row["aot"]), (text, text))

    def test_never_run_support_file_as_program(self):
        self.checks["examples"][self.lesson.relative_to(self.runtime).as_posix()]["role"] = "support"
        self.report.write_text(json.dumps(self.checks))
        with patch("check_xrt_sample_runs.subprocess.run") as proc:
            self.assertFalse(run_samples(self.stage, self.out, 1, packages=["xwork"]))
            proc.assert_not_called()

    def test_selection_and_timeout(self):
        def command(args, **options):
            if "build" in args:
                inputs = args[args.index("--input-report") + 1]
                files = [{"path": str(p), "sha256": digest(p)} for p in (self.lesson, self.manifest)]
                self.record_build(inputs, args[-1], files)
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

    def staged_kit(self):
        from eco_packages import digest as tree_hash

        self.archive = self.work / "test.a"
        self.archive.write_bytes(b"archive")
        self.checks["packages"]["xwork"]["static"] = dict(file=self.archive.name, sha256=digest(self.archive))
        self.checks["extlibsSha256"] = tree_hash(self.runtime / "extlibs")
        self.xl = self.runtime / ("xl.exe" if os.name == "nt" else "xl")
        self.xl.write_bytes(b"compiler")
        self.checks["toolchain"][self.xl.name] = digest(self.xl)
        self.report.write_text(json.dumps(self.checks))

    def sample_command(self, args, **kwargs):
        if "build" in args:
            files = [dict(path=str(p), sha256=digest(p)) for p in (self.lesson, self.manifest, self.archive)]
            self.record_build(args[args.index("--input-report") + 1], args[-1], files)
        return subprocess.CompletedProcess(args, 0, CASES["xwork"][1].encode(), b"")

    def test_build_requires_the_exact_local_import_graph(self):
        from check_xrt_sample_runs import verified_build

        # An entry imports a local helper which in turn needs another package.
        helper = self.lesson.with_name("members.xl")
        peer = self.work.parent / "xws-client/examples/peer.xl"
        peer.parent.mkdir(parents=True)
        peer.write_bytes(b"// shared peer")
        helper.write_bytes(b'from "../../xws-client/examples/peer.xl" import Peer')
        self.lesson.write_bytes(b'import "members.xl" as members')
        spare = helper.with_name("spare.xl")
        spare.write_bytes(b"// spare")
        foreign = self.stage / "peer.xl"
        foreign.write_bytes(peer.read_bytes())
        src = self.work / "src/entry.xl"
        src.parent.mkdir()
        src.write_bytes(b"// package source")
        self.out.mkdir()
        inputs = self.out / "inputs.json"
        image = self.out / ("example.exe" if os.name == "nt" else "example")

        def check(*paths):
            self.record_build(inputs, image, [dict(path=str(p), sha256=digest(p)) for p in paths])
            return verified_build(self.out, self.work, self.lesson, None)

        required = [self.manifest, self.lesson, src, helper]
        self.assertEqual(check(*required, peer)["imageSha256"], digest(image))
        peer.write_bytes(b"// changed")
        with self.assertRaisesRegex(ValueError, "changed after compilation"):
            verified_build(self.out, self.work, self.lesson, None)
        for extra in [[], [foreign], [peer, foreign], [peer, spare], [peer, peer]]:
            with self.subTest(extra=extra), self.assertRaises(ValueError):
                check(*required, *extra)
        peer.unlink()
        with self.assertRaisesRegex(ValueError, "imports missing example source"):
            check(*required)

    def test_resume_rejects_missing_helper_even_if_report_hash_matches(self):
        helper = self.lesson.with_name("helper.xl")
        helper.write_bytes(b"// local source")
        self.lesson.write_bytes(b'import "helper.xl" as helper')
        self.checks["examples"][self.lesson.relative_to(self.runtime).as_posix()]["sha256"] = digest(self.lesson)
        self.staged_kit()

        def build(args, **kwargs):
            result = self.sample_command(args, **kwargs)
            if "build" in args:
                path = args[args.index("--input-report") + 1]
                data = json.loads(path.read_bytes())
                data["files"].append(dict(path=str(helper), sha256=digest(helper)))
                path.write_text(json.dumps(data))
            return result

        with patch("check_xrt_sample_runs.subprocess.run", side_effect=build) as proc:
            self.assertTrue(run_samples(self.stage, self.out, 1, packages=["xwork"], report_only=False))
            inputs = self.out / "xwork/inputs.json"
            saved = self.out / "xwork/passed.json"
            data = json.loads(inputs.read_bytes())
            data["files"].pop()
            inputs.write_text(json.dumps(data))
            state = json.loads(saved.read_bytes())
            state["case"]["inputSha256"] = digest(inputs)
            saved.write_text(json.dumps(state))
            proc.reset_mock()
            fresh = self.stage / "recheck"
            self.assertTrue(run_samples(self.stage, fresh, 1, packages=["xwork"], resume_from=[self.out]))
            self.assertEqual(proc.call_count, 3)
            self.assertEqual(json.loads((fresh / "report.json").read_bytes())["reused"], 0)

    def test_cli_cleans_by_default_even_when_resuming(self):
        args = ["--stage", str(self.stage), "--out", str(self.out), "--resume-from", "prior"]
        with patch("check_xrt_sample_runs.run_samples", return_value=True) as run:
            for flags, expected in (([], True), (["--report-only"], True), (["--keep-checkpoints"], False)):
                with self.subTest(flags=flags):
                    self.assertEqual(main(args + flags), 0)
                    self.assertIs(run.call_args.kwargs["report_only"], expected)
                    self.assertEqual(run.call_args.kwargs["resume_from"], [Path("prior")])

    def test_default_keeps_hashes_and_removes_build(self):
        self.staged_kit()
        with patch("check_xrt_sample_runs.subprocess.run", side_effect=self.sample_command):
            self.assertTrue(run_samples(self.stage, self.out, 1, packages=["xwork"]))
        self.assertEqual(list(self.out.iterdir()), [self.out / "report.json"])
        data = json.loads((self.out / "report.json").read_bytes())
        self.assertTrue(data["reportOnly"])
        row = data["cases"]["xwork"]
        self.assertEqual(row["aot"], row["jit"])
        self.assertEqual(row["archiveSha256"], digest(self.archive))
        for key in ("imageSha256", "inputSha256"):
            self.assertRegex(row[key], r"^[0-9a-f]{64}$")

    def test_command_scratch_is_private_even_for_retained_checkpoints(self):
        self.staged_kit()
        previous = []
        inherited = self.stage / "shared"
        inherited.mkdir()
        marker = inherited / "keep.txt"
        marker.write_bytes(b"keep")

        def run(args, **options):
            local = options["env"]
            scratch = Path(local["TMPDIR"])
            self.assertTrue(scratch.is_absolute())
            self.assertEqual(local["TEMP"], str(scratch))
            self.assertEqual(local["TMP"], str(scratch))
            self.assertEqual(scratch.parent, options["cwd"].resolve())
            self.assertTrue(all(not p.exists() for p in previous))
            self.assertEqual(list(scratch.iterdir()), [])
            previous.append(scratch)
            (scratch / "object.o").write_bytes(b"temporary")
            return self.sample_command(args, **options)

        with patch.dict(os.environ, {k: str(inherited) for k in ("TEMP", "TMP", "TMPDIR")}):
            with patch("check_xrt_sample_runs.subprocess.run", side_effect=run):
                self.assertTrue(run_samples(self.stage, self.out, 1, packages=["xwork"], report_only=False))
            self.assertEqual(os.environ["TEMP"], str(inherited))
        self.assertEqual(len(previous), 3)
        self.assertTrue(all(not p.exists() for p in previous))
        self.assertEqual(marker.read_bytes(), b"keep")
        self.assertTrue((self.out / "xwork/passed.json").is_file())

    def test_command_timeout_removes_scratch_even_with_checkpoints(self):
        def fail(args, **options):
            scratch = Path(options["env"]["TMP"])
            self.assertEqual(scratch.parent, options["cwd"].resolve())
            (scratch / "partial.o").write_bytes(b"incomplete")
            raise subprocess.TimeoutExpired(args, 240)

        with patch("check_xrt_sample_runs.subprocess.run", side_effect=fail):
            self.assertFalse(run_samples(self.stage, self.out, 1, packages=["xwork"], report_only=False))
        self.assertEqual(list((self.out / "xwork").iterdir()), [])
        self.assertTrue(self.lesson.is_file())

    def test_report_only_cleans_timeout_and_preserves_stage(self):
        with patch("check_xrt_sample_runs.subprocess.run", side_effect=subprocess.TimeoutExpired("xl", 240)):
            self.assertFalse(run_samples(self.stage, self.out, 1, packages=["xwork"], report_only=True))
        self.assertEqual(list(self.out.iterdir()), [self.out / "report.json"])
        self.assertIn("240", json.loads((self.out / "report.json").read_bytes())["cases"]["xwork"]["error"])
        self.assertTrue(self.lesson.is_file())

    def test_report_only_cleans_unexpected_interruption(self):
        with patch("check_xrt_sample_runs.subprocess.run", side_effect=KeyboardInterrupt()):
            with self.assertRaises(KeyboardInterrupt):
                run_samples(self.stage, self.out, 1, packages=["xwork"], report_only=True)
        self.assertEqual(list(self.out.iterdir()), [])
        self.assertTrue(self.manifest.is_file())

    def test_report_only_does_not_delete_reused_inputs(self):
        self.staged_kit()
        with patch("check_xrt_sample_runs.subprocess.run", side_effect=self.sample_command):
            self.assertTrue(run_samples(self.stage, self.out, 1, packages=["xwork"], report_only=False))
        files = {p: digest(p) for p in self.out.rglob("*") if p.is_file()}
        fresh = self.stage / "summary"
        with patch("check_xrt_sample_runs.subprocess.run") as proc:
            self.assertTrue(run_samples(self.stage, fresh, 1, packages=["xwork"],
                                        resume_from=[self.out], report_only=True))
            proc.assert_not_called()
        self.assertEqual(list(fresh.iterdir()), [fresh / "report.json"])
        self.assertEqual(json.loads((fresh / "report.json").read_bytes())["reused"], 1)
        self.assertEqual(files, {p: digest(p) for p in self.out.rglob("*") if p.is_file()})

    def test_resume_after_interruption_without_a_final_report(self):
        self.staged_kit()
        with patch("check_xrt_sample_runs.subprocess.run", side_effect=self.sample_command):
            self.assertTrue(run_samples(self.stage, self.out, 1, packages=["xwork"], report_only=False))
        recorded = (self.out / "xwork/passed.json").read_bytes()
        (self.out / "report.json").unlink()
        fresh = self.stage / "next"
        with patch("check_xrt_sample_runs.subprocess.run") as proc:
            self.assertTrue(run_samples(self.stage, fresh, 1, packages=["xwork"], resume_from=[self.out]))
            proc.assert_not_called()
        self.assertEqual(recorded, (self.out / "xwork/passed.json").read_bytes())
        report = json.loads((fresh / "report.json").read_bytes())
        self.assertEqual(report["reused"], 1)
        self.assertEqual(report["cases"]["xwork"]["reusedFrom"], str(self.out / "xwork"))
        self.assertEqual(report["cases"]["xwork"]["archiveSha256"], digest(self.archive))
        self.assertFalse((fresh / "xwork").exists())

    def test_resume_rechecks_checkpoint_image_and_inputs(self):
        self.staged_kit()
        with patch("check_xrt_sample_runs.subprocess.run", side_effect=self.sample_command) as proc:
            self.assertTrue(run_samples(self.stage, self.out, 1, packages=["xwork"], report_only=False))
            first = self.out / "xwork"
            saved = first / "passed.json"
            checkpoint = json.loads(saved.read_bytes())
            image = first / ("example.exe" if os.name == "nt" else "example")
            changes = [(saved, b"{"), (image, b"stale"), (first / "inputs.json", b"{}")]
            for field in ("jit", "aot", "inputSha256", "imageSha256", "archiveSha256"):
                changed = dict(checkpoint, case={**checkpoint["case"], field: "wrong"})
                changes.append((saved, json.dumps(changed).encode()))
            changes.extend([(saved, json.dumps(dict(checkpoint, key="other")).encode()),
                            (saved, json.dumps(dict(checkpoint, identity={})).encode()),
                            (self.report, self.report.read_bytes() + b"\n")])
            for i, (path, invalid) in enumerate(changes):
                with self.subTest(i=i):
                    original = path.read_bytes()
                    path.write_bytes(invalid)
                    proc.reset_mock()
                    fresh = self.stage / f"retry-{i}"
                    self.assertTrue(run_samples(self.stage, fresh, 1, packages=["xwork"], resume_from=[self.out]))
                    self.assertEqual(proc.call_count, 3)
                    self.assertEqual(json.loads((fresh / "report.json").read_bytes())["reused"], 0)
                    self.assertEqual(path.read_bytes(), invalid)
                    path.write_bytes(original)

    def test_resume_guards_staging_and_previous_directory(self):
        with self.assertRaisesRegex(ValueError, "assembled kit"):
            run_samples(self.stage, self.out, 1, resume_from=[self.stage])
        self.staged_kit()
        with self.assertRaisesRegex(ValueError, "outside"):
            run_samples(self.stage, self.out, 1, resume_from=[self.stage])
        first = self.stage / "old"
        first.mkdir()
        self.xl.write_bytes(b"compiler changed")
        with self.assertRaisesRegex(ValueError, "compiler changed"):
            run_samples(self.stage, self.out, 1, resume_from=[first])
        self.assertFalse(self.out.exists())

    def test_failed_or_mismatched_executable_never_gets_a_checkpoint(self):
        self.staged_kit()

        def changed(command, **kwargs):
            result = self.sample_command(command, **kwargs)
            if "build" in command:
                command[-1].write_bytes(b"changed")
            return result

        with patch("check_xrt_sample_runs.subprocess.run", side_effect=changed) as proc:
            self.assertFalse(run_samples(self.stage, self.out, 1, packages=["xwork"], report_only=False))
            self.assertEqual(proc.call_count, 2)
            self.assertFalse((self.out / "xwork/passed.json").exists())
        with patch("check_xrt_sample_runs.subprocess.run", side_effect=self.sample_command) as proc:
            self.assertTrue(run_samples(self.stage, self.stage / "retry", 1, packages=["xwork"],
                                        resume_from=[self.out]))
            self.assertEqual(proc.call_count, 3)

    def test_native_kit_requires_recorded_archive(self):
        archive = self.work / "test.a"
        archive.write_bytes(b"test")
        self.checks["packages"]["xwork"]["static"] = dict(file=archive.name, sha256=digest(archive))
        self.report.write_text(json.dumps(self.checks), encoding="utf8")

        def command(args, **options):
            if "build" in args:
                inputs = args[args.index("--input-report") + 1]
                files = [{"path": str(p), "sha256": digest(p)} for p in (self.lesson, self.manifest)]
                self.record_build(inputs, args[-1], files)
            return subprocess.CompletedProcess(args, 0, CASES["xwork"][1].encode(), b"")

        with patch("check_xrt_sample_runs.subprocess.run", side_effect=command) as proc:
            self.assertFalse(run_samples(self.stage, self.out, 1, packages=["xwork"]))
            self.assertEqual(proc.call_count, 2)
        row = json.loads((self.out / "report.json").read_bytes())["cases"]["xwork"]
        self.assertIn("installed static archive", row["error"])


if __name__ == "__main__":
    unittest.main()
