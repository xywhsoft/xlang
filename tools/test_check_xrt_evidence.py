"""The evidence report must keep observations separate from ABI and path claims."""

import copy
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xrt_evidence as evidence
from inventory_xrt_extlibs import SECTIONS


class EvidenceTest(unittest.TestCase):
    def setUp(self):
        self.table = {name: {} for name in SECTIONS}
        self.table.update(header={"path": "toy.h"}, functions={k: [{"line": 1}] for k in "abcd"},
                          enumerators={"MODE": []}, callbackFields={"events.Read": []})
        self.abi = dict(packageSha256="p", checked=evidence.identities(self.table), excluded={},
                        providers=dict(dependencies={}, local=4, sharedSha256="s", staticSha256="t"),
                        languageConstants=dict(missing=[], matched={"MODE": {"Mode": {}}}, functionMacros=[]),
                        constantRuns=dict(assertions=1, jit="toy 1", standalone="toy 1"))
        self.paths = dict(declared=4, paths={"a": ["send", "a"], "b": ["receive", "b"]},
                          equivalent={"c": ["owned", "a"]},
                          shared={"d": {"package": "peer", "path": ["open", "d"]}}, untraced=[])
        self.calls = dict(noCounter=["d"], zero=["c"], hits={"a": {"toy": 3, "peer": 1}, "b": {"peer": 2}})
        self.packages = {"toy": {"native": {"shared": {"sha256": "s"}, "static": {"sha256": "t"}}}, "peer": {}}

    def rows(self):
        return evidence.product_rows("toy", self.table, self.abi, self.paths, self.calls, self.packages)

    def test_distinguish_origin_and_counter_availability(self):
        data = self.rows()
        self.assertEqual(data["observations"], dict(ownExamples=1, otherExamplesOnly=1, zero=1, noCounter=1))
        self.assertEqual(data["functions"]["a"]["callsByExamplePackage"], {"toy": 3, "peer": 1})
        self.assertEqual(data["functions"]["c"]["language"]["kind"], "equivalent")
        self.assertEqual(data["functions"]["d"]["language"]["package"], "peer")
        self.assertEqual(data["functions"]["d"]["provider"], "toy")

    def test_dependency_provider(self):
        self.abi["providers"].update(dependencies={"b": "peer"}, local=3)
        self.assertEqual(self.rows()["functions"]["b"]["provider"], "peer")

    def test_excluded_or_removed_fields(self):
        self.abi["excluded"]["macros"] = ["MODE"]
        with self.assertRaisesRegex(ValueError, "ABI"):
            self.rows()
        self.abi["excluded"].clear()
        self.abi["checked"]["callbackFields"] = []
        with self.assertRaisesRegex(ValueError, "ABI"):
            self.rows()

    def test_wrong_target_or_overlap(self):
        for update in ({"a": ["send", "b"]}, {"d": ["another", "d"]}, {"a": []}):
            with self.subTest(update=update), self.assertRaises(ValueError):
                paths = copy.deepcopy(self.paths)
                paths["paths"].update(update)
                evidence.routes("toy", self.table["functions"], paths, self.packages)

    def test_no_circular_provider_identity(self):
        self.abi["providers"].update(dependencies={"a": "toy"}, local=3)
        with self.assertRaisesRegex(ValueError, "provider count"):
            self.rows()

    def test_no_same_package_shortcuts(self):
        self.paths["shared"]["d"]["package"] = "toy"
        with self.assertRaisesRegex(ValueError, "language package"):
            self.rows()
        self.paths["shared"]["d"]["package"] = "peer"
        self.paths["equivalent"]["c"] = ["owned", "c"]
        with self.assertRaisesRegex(ValueError, "native target"):
            self.rows()

    def test_missing_route(self):
        del self.paths["equivalent"]["c"]
        with self.assertRaisesRegex(ValueError, "incomplete"):
            self.rows()

    def test_missing_constants(self):
        self.abi["languageConstants"]["matched"].clear()
        with self.assertRaisesRegex(ValueError, "constants"):
            self.rows()

    def test_mismatched_run(self):
        self.abi["constantRuns"]["standalone"] = "toy 0"
        with self.assertRaisesRegex(ValueError, "constant run"):
            self.rows()

    def test_different_native_binary(self):
        for kind in ("shared", "static"):
            with self.subTest(kind=kind), self.assertRaisesRegex(ValueError, "provider mismatch"):
                self.packages["toy"]["native"][kind]["sha256"] = "wrong"
                self.rows()
            self.packages["toy"]["native"][kind]["sha256"] = self.abi["providers"][kind + "Sha256"]

    def test_resident_mapping(self):
        result = evidence.routes("xacme", {"f": []}, dict(declared=1, resident={"f": "Config()"}, untraced=[]),
                                 {"xacme"})
        self.assertEqual(result["f"]["kind"], "resident")

    def test_package_equivalence(self):
        def make(root, binary, payload):
            native = {}
            for kind, filename, config in (("shared", "a.dll", "xlang.package.json"),
                                           ("static", "a.lib", "native/static/xlang.package.json")):
                manifest = root / config
                manifest.parent.mkdir(parents=True, exist_ok=True)
                (root / filename).write_bytes(binary)
                sha = evidence.digest(root / filename)
                manifest.write_text(json.dumps({"native": {"sha256": sha, "linkage": kind}}), "utf8")
                native[kind] = dict(file=filename, sha256=sha, manifestSha256=evidence.digest(manifest))
            (root / "lesson.xl").write_bytes(payload)
            return dict(sha256=evidence.tree_hash(root), native=native)

        with TemporaryDirectory() as temp:
            a, b = Path(temp) / "kit", Path(temp) / "instrumented"
            left = evidence.package_inputs(a, make(a, b"normal", b"lesson"))
            right = evidence.package_inputs(b, make(b, b"instrumented", b"lesson"))
            self.assertEqual(left, right)
            product = make(b, b"instrumented", b"modified lesson")
            self.assertNotEqual(left, evidence.package_inputs(b, product))
            (b / "a.dll").write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "package changed"):
                evidence.package_inputs(b, product)

    def test_preflight_compares_actual_bytes_and_lists_missing_or_different_files(self):
        with TemporaryDirectory() as folder, patch.object(evidence, "XRT_BINDINGS", {"toy"}):
            kit, stage = Path(folder) / "kit", Path(folder) / "coverage"
            left, right = kit / "runtime/extlibs/toy", stage / "win_x64/extlibs/toy"
            for package in (left, right):
                package.mkdir(parents=True)
                (package / "sample.xl").write_bytes(b"foo\n")
            (left / "README.md").write_bytes(b"install guide")
            release = dict(revision="v", packages={"toy": dict(sha256=evidence.tree_hash(left))},
                           runtimeSha256=evidence.tree_hash(kit / "runtime"))
            (kit / "report.json").write_text(json.dumps(release), "utf8")

            def check():
                providers = dict(platform="win_x64", revision="v", notes={"counter": {}},
                                 extlibsSha256=evidence.tree_hash(right.parent),
                                 packages={"toy": dict(sha256=evidence.tree_hash(right))})
                (stage / "providers.json").write_text(json.dumps(providers), "utf8")
                with patch("check_xrt_calls.checked_stage", return_value=(providers, None, None, lambda: None)):
                    return evidence.preflight(kit, stage)

            result = check()
            self.assertEqual(result["summary"], {"matchingPackages": 1, "coverageProviders": 1})
            self.assertEqual(result["inputsSha256"]["kit"], evidence.digest(kit / "report.json"))
            self.assertNotIn("packages", result)
            (right / "sample.xl").write_bytes(b"foo\r\n")
            (right / "extra.h").write_bytes(b"header")
            with self.assertRaisesRegex(ValueError, r"toy: .*extra\.h, sample\.xl"):
                check()
            (left / "sample.xl").write_bytes(b"edited")
            with self.assertRaisesRegex(ValueError, "package tree changed"):
                check()

    def test_preflight_rejects_mixed_revisions_and_missing_products(self):
        with patch.object(evidence, "XRT_BINDINGS", {"toy"}):
            release = dict(revision="v1", packages={"toy": {}})
            for provider in (dict(revision="v2", packages=release["packages"]), dict(revision="v1", packages={})):
                with self.assertRaisesRegex(ValueError, "incompatible package"):
                    evidence.check_kit_inputs(None, release, None, provider)

    def test_replay_requires_original_counter_values(self):
        with TemporaryDirectory() as temp:
            root = Path(temp)
            group = root / "toy"
            (group / "counters").mkdir(parents=True)
            out = group / "demo" / "stdout"
            out.parent.mkdir()
            out.write_bytes(b"done\r\n")
            example = root / "win_x64/extlibs/toy/examples/interop/demo.xl"
            example.parent.mkdir(parents=True)
            example.write_bytes(b"code")
            data = dict(cases={"demo": dict(sourceSha256=evidence.digest(example), outputSha256=evidence.digest(out))},
                        providers={"toy": {"calls": {"a": 1}}})
            (group / "counts.json").write_text(json.dumps(data), "utf8")
            spec = dict(platform="win_x64", packages={}, notes={"test": {"package": "toy"}})
            with patch.object(evidence, "XRT_BINDINGS", {"toy"}), \
                 patch.object(evidence, "example_groups", return_value={"toy": [(example, "done")]}), \
                 patch.object(evidence, "collect_hits", return_value=data["providers"]) as replay:
                self.assertEqual(evidence.checked_groups(root, spec, root, 60)["toy"], data)
                # An old basename-only record must not satisfy two different entry paths.
                sibling = example.parents[1] / "demo.xl"
                sibling.write_bytes(b"code")
                with patch.object(evidence, "example_groups",
                                  return_value={"toy": [(example, "done"), (sibling, "done")]}), \
                     self.assertRaisesRegex(ValueError, "ambiguous"):
                    evidence.checked_groups(root, spec, root, 60)
                data["cases"]["interop/demo"] = data["cases"].pop("demo")
                nested = group / "interop/demo/stdout"
                nested.parent.mkdir(parents=True)
                nested.write_bytes(out.read_bytes())
                (group / "counts.json").write_text(json.dumps(data), "utf8")
                self.assertEqual(evidence.checked_groups(root, spec, root, 60)["toy"], data)
                replay.return_value = {"toy": {"calls": {"a": 2}}}
                with self.assertRaisesRegex(ValueError, "counters differ"):
                    evidence.checked_groups(root, spec, root, 60)
                example.write_bytes(b"different")
                with self.assertRaisesRegex(ValueError, "example changed"):
                    evidence.checked_groups(root, spec, root, 60)


if __name__ == "__main__":
    unittest.main()
