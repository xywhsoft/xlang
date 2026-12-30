import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xrt_workloads as workloads
from check_xrt_calls import summarize
from check_xrt_package_inputs import digest


class ResidentTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        package = self.root / "runtime/extlibs/xacme"
        package.mkdir(parents=True)
        (package / "api-map.json").write_bytes(b"api")
        self.provider = self.root / "providers.json"
        self.provider.write_text(json.dumps({"toolchain": {"xl": "compiler"}}), encoding="utf8")
        self.inputs = dict(toolchain={"xl": "compiler"}, headers={"xrt.h": "sdk"},
                           package={"api-map.json": digest(package / "api-map.json")})
        self.evidence = dict(inputsSha256={"providers": digest(self.provider)}, platform="linux_x64",
                             sdkSha256="sdk", revision="revision",
                             packages={"xacme": {"functions": {"called": {}, "unused": {}}}})
        self.summary = dict(declared=2, observed=1, hits={"called": {"lesson": 2}}, zero=["unused"])

    @patch("check_xacme_calls.check")
    @patch("check_xrt_examples.stage_toolchain")
    def test_compact_replay_uses_kit_and_drops_the_staged_copy(self, stage, check):
        runtimes = []

        def review(xl, *args, **kwargs):
            runtimes.append(xl.parent)
            self.assertEqual((xl.parent / "extlibs/xacme/api-map.json").read_bytes(), b"api")
            self.assertEqual(xl.name, "xl")
            self.assertTrue(kwargs["verify_only"])
            return self.summary

        check.side_effect = review
        self.assertEqual(self.replay(compact=True)["summary"], self.summary)
        stage.assert_called_once_with(self.root / "linux_x64/xl", runtimes[0])
        self.assertFalse(runtimes[0].exists())

    def replay(self, revision="revision", *, compact=False):
        path = self.root / "inputs.json"
        path.write_text(json.dumps(self.inputs), encoding="utf8")
        result = dict(revision=revision, cases={"lesson": {}}, scope="resident",
                      inputsSha256=digest(path), summary=self.summary)
        if compact:
            result["recordsSha256"] = "record digest"
        (self.root / "report.json").write_text(json.dumps(result), encoding="utf8")
        return workloads.resident_evidence(self.evidence, self.root, self.root, self.root,
                                           self.root / "sdk", None, 30)

    @patch("check_xacme_calls.check")
    def test_separate_coverage_and_verified_raw_profiles(self, check):
        check.return_value = self.summary
        row = self.replay()
        self.assertEqual(row["summary"], self.summary)
        self.assertEqual(row["programs"], 1)
        self.assertEqual(row["reportSha256"], digest(self.root / "report.json"))
        check.assert_called_once_with(self.root / "runtime/xl", self.root / "sdk", self.root, 30,
                                      verify_only=True, server=None)
        check.side_effect = ValueError("changed counters")
        with self.assertRaisesRegex(ValueError, "changed counters"):
            self.replay()

    @patch("check_xacme_calls.check")
    def test_reject_inputs_from_another_kit(self, check):
        for bucket, key, error in (("toolchain", "xl", "compiler"), ("headers", "xrt.h", "SDK"),
                                   ("package", "api-map.json", "package")):
            with self.subTest(field=bucket), patch.dict(self.inputs[bucket], {key: "other"}):
                with self.assertRaisesRegex(ValueError, error):
                    self.replay()
        self.provider.write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "providers"):
            self.replay()
        check.assert_not_called()

    @patch("check_xacme_calls.check")
    def test_require_same_declaration_names_and_revision(self, check):
        check.return_value = self.summary
        with self.assertRaisesRegex(ValueError, "revision"):
            self.replay("old")
        self.summary["zero"] = ["other"]
        with self.assertRaisesRegex(ValueError, "declarations"):
            self.replay()


class WorkloadTests(unittest.TestCase):
    def test_each_specialist_discards_builds_and_preserves_replay_inputs(self):
        for name, (package, _, filename, _) in workloads.SUITES.items():
            with self.subTest(name=name), TemporaryDirectory() as temp:
                root = Path(temp).resolve()
                xl = root / "xl"
                xl.write_bytes(b"compiler")
                work = root / "results"
                seen = []

                def execute(command, *, cwd, env, **kwargs):
                    seen.append(cwd)
                    self.assertEqual(cwd.parent, work)
                    self.assertEqual({Path(env[k]) for k in ("TMP", "TEMP", "TMPDIR")}, {cwd})
                    self.assertEqual(Path(env["GCOV_PREFIX"]), work / "counters")
                    target = command[command.index("--out") + 1]
                    self.assertEqual(target, cwd / "run")
                    target.mkdir()
                    (target / "test.exe").touch()
                    (cwd / "scratch.o").touch()
                    (work / "counters/test.gcda").touch()
                    inputs = {xl.name: digest(xl)}
                    data = dict(cases=["test"], compiler=digest(xl), host=inputs,
                                compilerSha256=digest(xl), toolchainSha256=inputs)
                    (target / filename).write_text(json.dumps(data), encoding="utf8")

                with patch.object(workloads, "suite_inputs", return_value={}), \
                        patch.object(workloads.subprocess, "run", side_effect=execute), \
                        patch.object(workloads, "collect_hits", return_value={package: {}}):
                    workloads.run_suite(name, work, root, {"notes": {}}, xl, 60)
                self.assertEqual(len(seen), 1)
                self.assertFalse(seen[0].exists())
                self.assertEqual([p.name for p in (work / "run").iterdir()], [filename])
                self.assertTrue((work / "counters/test.gcda").exists())
                self.assertEqual(json.loads((work / "counts.json").read_bytes())["reportSha256"],
                                 workloads.suite_report(name, work, xl))

    def test_specialist_cleanup_on_interrupted_or_invalid_run(self):
        for error in (KeyboardInterrupt, ValueError):
            with self.subTest(error=error), TemporaryDirectory() as temp:
                root = Path(temp).resolve()
                work = root / "evidence"

                def execute(command, *, cwd, **kwargs):
                    (cwd / "run").mkdir()
                    (cwd / "run/build.o").touch()
                    if error is KeyboardInterrupt:
                        raise KeyboardInterrupt
                    kwargs["stdout"].write(b"libgcov error")

                with patch.object(workloads, "suite_inputs", return_value={}), \
                        patch.object(workloads.subprocess, "run", side_effect=execute), self.assertRaises(error):
                    workloads.run_suite("jwt", work, root, {"notes": {}}, root / "xl", 60)
                self.assertEqual({p.name for p in work.iterdir()}, {"runner.log", "counters"})

    def setUp(self):
        self.rows = {
            "example": self.row(examples={"other": 1}),
            "contract": self.row(),
            "specialist": self.row(),
            "fallback": self.row(kind="equivalent"),
            "absent": self.row(kind="resident", missing=True),
            "unknown": self.row(),
        }
        self.rows["fallback"]["language"].update(package="p", path=["Entry.other", "bridge", "contract"])
        self.rows["contract"]["language"].update(package="p", path=["Entry.direct", "contract"])
        self.evidence = {"packages": {"p": {"functions": self.rows}}}
        self.tests = self.group("contract", {"example": 4, "contract": 5})
        self.extra = self.group("mqtt", {"contract": 1, "specialist": 1, "unknown": 0})
        self.manifest = {"packages": summarize({"p": self.rows}, self.tests)}

    @staticmethod
    def group(name, table):
        return {name: {"providers": {"p": {"calls": table}}}}

    @staticmethod
    def row(kind="paths", examples=None, missing=False):
        return dict(language=dict(kind=kind), provider="p", callsByExamplePackage=examples or {},
                    observation="noCounter" if missing else "otherExamplesOnly" if examples else "zero")

    def report(self):
        return workloads.observations(self.evidence, self.tests, self.extra, self.manifest)

    def test_union_preserves_origins_but_counts_a_declaration_once(self):
        result = self.report()
        self.assertEqual(result["summary"], dict(declared=6, observed=3, examples=1, additionalContracts=1,
                                                 additionalSuites=1, noCounter=1, equivalentZero=1, unobserved=1))
        functions = result["packages"]["p"]["functions"]
        self.assertEqual(functions["example"]["examples"], ["other"])
        self.assertEqual(functions["contract"]["contracts"], ["contract"])
        self.assertEqual(functions["contract"]["suites"], ["mqtt"])
        self.assertEqual(functions["unknown"]["suites"], [])

    def test_equivalent_target_counts_are_context_only(self):
        self.rows["contract"]["callsByExamplePackage"] = {"another": 9}
        result = self.report()
        self.assertEqual(result["summary"]["observed"], 3)
        row = result["packages"]["p"]["functions"]["fallback"]
        self.assertEqual(row["state"], "equivalentZero")
        self.assertEqual((row["examples"], row["contracts"], row["suites"]), ([], [], []))
        self.assertEqual(row["equivalentTarget"], {
            "symbol": "contract", "path": ["Entry.other", "bridge", "contract"],
            "hits": {"examples": {"another": 9}, "contracts": {"contract": 5}, "suites": {"mqtt": 1}}})

    def test_equivalent_target_may_be_unobserved(self):
        self.tests = self.group("contract", {"example": 4, "contract": 0})
        self.extra = {}
        self.manifest["packages"] = summarize({"p": self.rows}, self.tests)
        row = self.report()["packages"]["p"]["functions"]["fallback"]
        self.assertEqual(row["equivalentTarget"]["hits"], {})
        self.assertEqual(row["state"], "equivalentZero")

    def test_reject_wrong_equivalent_owner_route_and_counter(self):
        source = self.rows["fallback"]["language"]
        target = self.rows["contract"]
        for record, change in ((source, {"package": "other"}), (source, {"path": ["fallback"]}),
                               (source, {"path": ["missing"]}), (source, {"path": []}),
                               (target, {"provider": "other"}), (target["language"], {"path": []}),
                               (target["language"], {"kind": "equivalent"}),
                               (target["language"], {"path": ["mismatch"]}),
                               (target, {"callsByExamplePackage": {"p": True}})):
            with self.subTest(change=change), patch.dict(record, change):
                with self.assertRaisesRegex(ValueError, "equivalent target"):
                    self.report()

    def test_equivalent_entry_with_a_real_hit_keeps_its_origin(self):
        self.extra = self.group("mqtt", {"fallback": 1})
        result = self.report()
        self.assertEqual(result["packages"]["p"]["functions"]["fallback"]["state"], "additionalSuites")
        self.assertNotIn("equivalentZero", result["summary"])
        self.assertNotIn("equivalentTarget", result["packages"]["p"]["functions"]["fallback"])

    def shared_rows(self):
        owner = self.rows["example"]
        owner["language"].update(package="p", path=["Entry.method", "example"])
        owner["declarations"] = [dict(declaration="void example(void);", line=1)]
        shared = self.row(kind="shared", missing=True)
        shared["language"].update(package="p", path=["Entry.method", "example"])
        shared["declarations"] = [dict(declaration="void example(void);", line=9)]
        self.evidence["packages"]["other"] = {"functions": {"example": shared}}
        self.tests.update(self.group("other", {"example": 8, "contract": 0}))
        self.manifest["packages"] = summarize({"p": self.rows, "other": {"example": shared}}, self.tests)
        return shared

    def test_consumer_calls_at_provider_do_not_inflate_total(self):
        self.shared_rows()
        result = self.report()
        shared = result["packages"]["other"]["functions"]["example"]
        self.assertEqual(shared["state"], "noCounter")
        self.assertEqual(shared["sharedProviderHits"], {"examples": 1, "contracts": 8})
        self.assertEqual(result["summary"]["observed"], 3)
        self.assertEqual(result["summary"]["declared"], 7)
        self.assertNotIn("sharedProviderHits", result["packages"]["p"]["functions"]["example"])

    def test_unrelated_callers_cannot_supply_shared_evidence(self):
        self.shared_rows()
        self.rows["example"]["callsByExamplePackage"] = {"p": 44}
        self.tests["other"]["providers"]["p"]["calls"]["example"] = 0
        del self.manifest["packages"]["p"]["hits"]["example"]["other"]
        row = self.report()["packages"]["other"]["functions"]["example"]
        self.assertNotIn("sharedProviderHits", row)

    def test_shared_evidence_requires_matching_provider_path_and_signature(self):
        shared = self.shared_rows()
        for record, field, value in ((shared, "provider", "unknown"), (shared["language"], "path", ["wrong"]),
                                     (shared["declarations"][0], "declaration", "int example(void);"),
                                     (self.rows["example"]["callsByExamplePackage"], "other", -1)):
            with self.subTest(field=field), patch.dict(record, {field: value}):
                with self.assertRaisesRegex(ValueError, "shared"):
                    self.report()

    def test_mixed_contract_summary_is_rejected(self):
        self.manifest["packages"]["p"]["hits"]["contract"]["contract"] = 0
        with self.assertRaisesRegex(ValueError, "contract summary"):
            self.report()

    def test_replayed_profile_preserves_expected_package(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "contracts.json").write_text(json.dumps(dict(
                groupSha256={"p": "changed"}, providersSha256="sha", inventorySha256="sha",
                revision="rev", platform="win_x64")), "utf8")
            (root / "suites.json").write_text("{}", "utf8")
            stage = (dict(notes={}, platform="win_x64", revision="rev"), None, None, lambda: None)
            with patch.object(workloads, "checked_stage", return_value=stage), \
                    patch.object(workloads, "contract_groups", return_value={"p": []}), \
                    patch.object(workloads, "digest", return_value="sha"):
                with self.assertRaisesRegex(ValueError, "incomplete"):
                    workloads.checked_profiles(root, root, root, 10)
                with patch.object(workloads, "SUITES", {}):
                    with self.assertRaisesRegex(ValueError, "changed profile"):
                        workloads.checked_profiles(root, root, root, 10)

    def test_replay_requires_original_contract_helpers(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "p").mkdir()
            (root / "p/counts.json").write_text(json.dumps(dict(
                cases={"test": {}}, sourcesSha256={"peer.xl": "old"}, providers={"p": {}})), "utf8")
            (root / "contracts.json").write_text(json.dumps(dict(
                groupSha256={"p": "sha"}, providersSha256="sha", inventorySha256="sha",
                revision="rev", platform="win_x64")), "utf8")
            (root / "suites.json").write_text("{}", "utf8")
            stage = (dict(notes={}, platform="win_x64", revision="rev"), None, None, lambda: None)
            with (patch.object(workloads, "checked_stage", return_value=stage),
                  patch.object(workloads, "SUITES", {}),
                  patch.object(workloads, "contract_groups", return_value={"p": [(root / "test.xl", "ok")]}),
                  patch.object(workloads, "collect_hits", return_value={"p": {}}),
                  patch.object(workloads, "contract_sources", return_value={"peer.xl": "new"}),
                  patch.object(workloads, "digest", return_value="sha")):
                with self.assertRaisesRegex(ValueError, "changed contract inputs"):
                    workloads.checked_profiles(root, root, root, 10)

    def test_compiler_and_suite_cannot_be_substituted(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "run").mkdir()
            cli = root / "xl"
            cli.write_bytes(b"example")
            data = dict(host={"xl": digest(cli)}, cases={"store": {}})
            path = root / "run/checks.json"
            path.write_text(json.dumps(data), "utf8")
            self.assertEqual(workloads.suite_report("mqtt", root, cli), digest(path))
            cli.write_bytes(b"different")
            with self.assertRaisesRegex(ValueError, "compiler"):
                workloads.suite_report("mqtt", root, cli)
            path.write_text(json.dumps(dict(host={"xl": digest(cli)}, cases={})), "utf8")
            with self.assertRaisesRegex(ValueError, "empty report"):
                workloads.suite_report("mqtt", root, cli)


if __name__ == "__main__":
    unittest.main()
