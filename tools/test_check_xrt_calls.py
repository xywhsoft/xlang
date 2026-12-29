"""Regression checks for the example call counter. No compiler required."""

import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xrt_calls as calls


class CounterTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()

    @staticmethod
    def document(count=2, name="poll", version="1"):
        return dict(format_version=version, files=[
            dict(functions=[dict(name=name, execution_count=count)], lines=[dict(count=56)]),
            dict(functions=[dict(name="wake", execution_count=0)])])

    def test_contract_inputs_use_only_known_source_tests(self):
        groups = calls.workloads(None, None, None, True)
        # XACME is resident. JWT and OAuth use their own peer runners.
        self.assertEqual(set(groups), set(calls.XRT_BINDINGS) - {"xacme", "xjwt", "xoauth2"})
        for name, programs in groups.items():
            self.assertTrue(programs)
            self.assertEqual(len(programs), len({src.stem for src, _ in programs}))
            for src, expected in programs:
                self.assertEqual(src.parent, calls.BINDINGS / name / "test")
                self.assertTrue(src.is_file())
                self.assertTrue(isinstance(expected, str) and expected.strip())
        policy = {src.stem for src, _ in groups["xhttp-policy"]}
        self.assertIn("public_suffix_contract", policy)
        self.assertNotIn("cookie_psl_contract", policy)
        self.assertNotIn("custom_cache", policy)
        self.assertIn("compress_contract", {src.stem for src, _ in groups["xws"]})
        self.assertEqual(calls.workloads(None, None, ["xws"], True), {"xws": groups["xws"]})

    def test_examples_and_contracts_have_separate_selections(self):
        with patch.object(calls, "example_groups", return_value={"xws": []}) as examples:
            self.assertEqual(calls.workloads(self.root, {}, ["xws"], False), {"xws": []})
            examples.assert_called_once_with(self.root, {}, ["xws"])
            with patch.object(calls, "contract_groups", return_value={"xws": []}) as contracts:
                calls.workloads(None, None, ["xws"], True)
                contracts.assert_called_once_with(["xws"])
            self.assertEqual(examples.call_count, 1)

    def test_mqtt_suites_cannot_overwrite_a_test(self):
        import check_xmqtt_wire as mqtt
        with patch.object(mqtt, "JOURNAL_CASES", mqtt.CASES):
            with self.assertRaisesRegex(ValueError, "duplicate MQTT"):
                calls.contract_suites()

    def test_specialized_groups_share_the_original_assertions(self):
        import check_xllm
        import check_xtp
        import check_xwork
        import check_xws_group as ws
        cases = calls.contract_suites()
        for name, expected in check_xllm.CONTRACTS.items():
            self.assertEqual(cases[name], expected)
            self.assertTrue(cases[name].keys().isdisjoint(check_xllm.CONTROLS[name]))
        self.assertEqual(cases["xwork"], check_xwork.CONTRACTS)
        self.assertTrue(cases["xwork"].keys().isdisjoint(check_xwork.CONTROLS))
        self.assertEqual(cases["xtp"], check_xtp.CONTRACTS | check_xtp.WS_CONTRACTS)
        self.assertEqual(cases["xws-group"], ws.GROUP_CONTRACTS | ws.BROADCAST_CONTRACTS)
        with patch.object(check_xtp, "WS_CONTRACTS", check_xtp.CONTRACTS):
            with self.assertRaisesRegex(ValueError, "duplicate XTP"):
                calls.contract_suites()
        with patch.object(ws, "GROUP_CONTRACTS", ws.BROADCAST_CONTRACTS):
            with self.assertRaisesRegex(ValueError, "duplicate XWS-Group"):
                calls.contract_suites()

    def test_invalid_workloads_are_rejected_before_execution(self):
        for contracts, names in [(True, ["xjwt"]), (True, ["xhttp", "xhttp"]),
                                 (False, ["xacme"]), (False, ["xws", "xws"])]:
            with self.subTest(contracts=contracts, names=names), self.assertRaises(ValueError):
                calls.workloads(None, None, names, contracts)
        with patch.object(calls, "BINDINGS", self.root):
            with self.assertRaises((ValueError, OSError)):
                calls.contract_groups(["xws"])

    def test_only_entries_count(self):
        for version in (1, "2"):
            self.assertEqual(calls.gcov_functions(self.document(version=version)), {"poll": 2, "wake": 0})

    def test_ambiguous_or_non_integral_json(self):
        for row in [self.document(name="wake"), self.document(version=3), self.document(name=""),
                    self.document(name=3), *(self.document(n) for n in (True, -1, "1", 1.5))]:
            with self.subTest(row=row), self.assertRaises(ValueError):
                calls.gcov_functions(row)

    def test_shared_names_indirect_hits_and_unknowns(self):
        groups = {"a": dict(providers={"a": dict(calls={"probe": 0, "new": 0, "internal": 10})}),
                  "b": dict(providers={"a": dict(calls={"probe": 4, "new": 0}),
                                       "b": dict(calls={"probe": 8})})}
        rows = calls.summarize({"a": ["probe", "new", "absent"], "b": ["probe"], "resident": ["probe"]},
                               groups)
        self.assertEqual(rows["a"], dict(declared=3, observed=1, hits={"probe": {"b": 4}},
                                         zero=["new"], noCounter=["absent"]))
        self.assertEqual(rows["b"]["hits"], {"probe": {"b": 8}})
        self.assertEqual(rows["resident"]["noCounter"], ["probe"])
        del groups["a"]["providers"]["a"]["calls"]["probe"]
        with self.assertRaisesRegex(ValueError, "inconsistent"):
            calls.summarize({"a": ["probe"]}, groups)

    def test_gcov_uses_only_fresh_counters_and_pinned_notes(self):
        raw = self.root / "group"
        raw.mkdir()
        note = self.root / "host.gcno"
        note.write_bytes(b"notes")
        (self.root / "host.gcda").write_bytes(b"old data")
        data = raw / "host.gcda"
        data.write_bytes(b"fresh data")
        notes = {"host": dict(package="a", file=note.name, sha256=calls.digest(note))}

        def read_group(command, cwd, **kwargs):
            self.assertEqual(command[-1], note.name)
            self.assertEqual((cwd / note.name).read_bytes(), b"notes")
            self.assertEqual((cwd / data.name).read_bytes(), b"fresh data")
            return calls.subprocess.CompletedProcess(command, 0, json.dumps(self.document()).encode(), b"")

        with patch.object(calls.subprocess, "run", side_effect=read_group):
            self.assertEqual(calls.collect_hits(notes, self.root, raw, 1)["a"]["calls"]["poll"], 2)
        with patch.object(calls.subprocess, "run") as gcov:
            gcov.return_value = calls.subprocess.CompletedProcess([], 0, b"{}", b"mismatched stamp")
            with self.assertRaisesRegex(ValueError, "gcov failed"):
                calls.collect_hits(notes, self.root, raw, 1)
            note.write_bytes(b"another build")
            with self.assertRaisesRegex(ValueError, "changed"):
                calls.collect_hits(notes, self.root, raw, 1)
            with self.assertRaisesRegex(ValueError, "unexpected"):
                calls.collect_hits({}, self.root, raw, 1)
            gcov.assert_called_once()

    def test_contract_sources_follow_shared_imports_and_reject_missing_or_external_files(self):
        package = self.root / "package"
        package.mkdir()
        lesson = package / "case.xl"
        peer = self.root / "peer.xl"
        helper = self.root / "helper.xl"
        lesson.write_text('from "../peer.xl" import connect', encoding="utf8")
        peer.write_text('import "helper.xl"', encoding="utf-8-sig")
        cases = [(lesson, "1")]
        with patch.object(calls, "ROOT", self.root):
            with self.assertRaises(FileNotFoundError):
                calls.contract_sources(cases)
            helper.write_text('import "peer.xl"', encoding="utf8")
            sources = calls.contract_sources(cases)
            self.assertEqual(set(sources), {"package/case.xl", "peer.xl", "helper.xl"})
            helper.write_text("changed", encoding="utf8")
            self.assertNotEqual(sources, calls.contract_sources(cases))
            with patch.object(calls, "ROOT", package), self.assertRaises(ValueError):
                calls.contract_sources(cases)

    def test_runner_rejects_changed_contract_helper(self):
        lesson = self.root / "case.xl"
        peer = self.root / "peer.xl"
        lesson.write_text('import "peer.xl"', encoding="utf8")
        peer.write_bytes(b"first")

        def run(*args, **kwargs):
            peer.write_bytes(b"second")
            return calls.subprocess.CompletedProcess([], 0, b"ok", b"")

        with (patch.object(calls, "ROOT", self.root), patch.object(calls.subprocess, "run", run),
              patch.object(calls, "collect_hits", return_value={"pkg": {}})):
            with self.assertRaisesRegex(ValueError, "inputs changed"):
                calls.run_group("xl", "pkg", [(lesson, "ok")], self.root, self.root, {}, 1, contracts=True)
        self.assertFalse((self.root / "pkg/counts.json").exists())

    def test_distinct_nested_examples_can_share_a_filename(self):
        first = self.root / "extlibs/pkg/examples/main.xl"
        second = first.parent / "interop/main.xl"
        second.parent.mkdir(parents=True)
        first.write_bytes(b"one")
        second.write_bytes(b"two")
        with (patch.object(calls.subprocess, "run") as run,
              patch.object(calls, "collect_hits", return_value={"pkg": {}})):
            run.side_effect = [calls.subprocess.CompletedProcess([], 0, value, b"") for value in (b"a", b"b")]
            _, result = calls.run_group(self.root / "xl", "pkg", [(first, "a"), (second, "b")],
                                        self.root, self.root, {}, 1)
        self.assertEqual(set(result["cases"]), {"main", "interop/main"})
        self.assertEqual((self.root / "pkg/main/stdout").read_bytes(), b"a")
        self.assertEqual((self.root / "pkg/interop/main/stdout").read_bytes(), b"b")
        self.assertEqual(result["cases"]["interop/main"]["sourceSha256"], calls.digest(second))

    def test_no_data_is_not_success(self):
        with self.assertRaisesRegex(ValueError, "no dynamic profile"):
            calls.run_group("xl", "missing", [], self.root, self.root, {}, 1)

    def test_scratch_is_removed_per_lesson_even_on_interrupt(self):
        for outcome in ("ok", "bad", "timeout", "cancel"):
            with self.subTest(outcome=outcome):
                root = self.root / outcome
                source = root / "extlibs/pkg/examples"
                source.mkdir(parents=True)
                lessons = [(source / f"{n}.xl", "ok") for n in range(2)]
                for path, _ in lessons:
                    path.touch()
                seen = []

                def execute(args, *, cwd, env, timeout, **kwargs):
                    self.assertFalse(any(path.exists() for path in seen))
                    self.assertEqual(cwd.parent, root / "pkg" / str(len(seen)))
                    self.assertEqual({Path(env[k]) for k in ("TMPDIR", "TMP", "TEMP")}, {cwd})
                    seen.append(cwd)
                    (cwd / "out").mkdir()
                    (cwd / "out/temp.o").touch()
                    (Path(env["GCOV_PREFIX"]) / "sample.gcda").touch()
                    if len(seen) == 2:
                        if outcome == "cancel":
                            raise KeyboardInterrupt
                        if outcome == "timeout":
                            raise calls.subprocess.TimeoutExpired(args, timeout)
                    return calls.subprocess.CompletedProcess(args, int(len(seen) == 2 and outcome == "bad"),
                                                             b"ok", b"")

                with patch.object(calls.subprocess, "run", side_effect=execute), \
                        patch.object(calls, "collect_hits", return_value={"pkg": {}}):
                    args = (root / "xl", "pkg", lessons, self.root, root, {}, 30)
                    if outcome == "ok":
                        calls.run_group(*args)
                    else:
                        error = {"bad": ValueError, "timeout": calls.subprocess.TimeoutExpired,
                                 "cancel": KeyboardInterrupt}[outcome]
                        with self.assertRaises(error):
                            calls.run_group(*args)
                self.assertEqual(len(seen), 2)
                self.assertFalse(any(path.exists() for path in seen))
                self.assertEqual((root / "pkg/0/stdout").read_bytes(), b"ok")
                self.assertTrue((root / "pkg/counters/sample.gcda").is_file())

    def test_runner_checks_dynamic_linkage_and_output(self):
        lesson = self.root / "extlibs/a/examples/run.xl"
        lesson.parent.mkdir(parents=True)
        lesson.write_text("println(1)", encoding="utf-8")
        with patch.object(calls.subprocess, "run") as run:
            run.return_value = calls.subprocess.CompletedProcess([], 0, b"2", b"")
            with self.assertRaisesRegex(ValueError, "a/run failed"):
                calls.run_group(self.root / "xl", "a", [(lesson, "1")], self.root, self.root, {}, 1)
            command = run.call_args.args[0]
            options = run.call_args.kwargs
            self.assertEqual(command[-2:], ["--native-linkage", "dynamic"])
            self.assertNotIn("XLANG_PACKAGE_PATH", options["env"])
            self.assertEqual(Path(options["env"]["GCOV_PREFIX"]), self.root / "a/counters")
            self.assertEqual((self.root / "a/run/stdout").read_bytes(), b"2")
            run.return_value = calls.subprocess.CompletedProcess([], 0, b"1", b"libgcov profiling error")
            with self.assertRaisesRegex(ValueError, "b/run failed"):
                other = self.root / "extlibs/b/examples/run.xl"
                other.parent.mkdir(parents=True)
                other.write_bytes(lesson.read_bytes())
                calls.run_group(self.root / "xl", "b", [(other, "1")], self.root, self.root, {}, 1)


if __name__ == "__main__":
    unittest.main()
