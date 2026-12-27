import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xrt_workloads as workloads
from check_xrt_calls import summarize
from check_xrt_package_inputs import digest


class WorkloadTests(unittest.TestCase):
    def setUp(self):
        self.rows = {
            "example": self.row(examples={"other": 1}),
            "contract": self.row(),
            "specialist": self.row(),
            "fallback": self.row(kind="equivalent"),
            "absent": self.row(kind="resident", missing=True),
            "unknown": self.row(),
        }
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

    def test_equivalent_entry_with_a_real_hit_keeps_its_origin(self):
        self.extra = self.group("mqtt", {"fallback": 1})
        result = self.report()
        self.assertEqual(result["packages"]["p"]["functions"]["fallback"]["state"], "additionalSuites")
        self.assertNotIn("equivalentZero", result["summary"])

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
