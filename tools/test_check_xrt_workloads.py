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
