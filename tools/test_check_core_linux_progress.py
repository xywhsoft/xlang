"""Regression tests for matching Linux execution records to current sources and fixtures."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from check_core_linux_progress import audit, digest, inputs, linux_evidence, matches, sdk_snapshots


class LinuxEvidenceTests(unittest.TestCase):
    def setUp(self):
        self.sdk = {"wrapper": {"data": "4" * 64}}
        compact = {"wrapper": digest(json.dumps(self.sdk["wrapper"], sort_keys=True).encode())}
        self.current = ({"file": "1" * 64}, {"dep": {"other": "2" * 64}}, compact,
                        {"extlibs/demo/test/base.xl": ("3" * 64, "5" * 64)})
        self.report = {
            "sources": self.current[0], "dependencies": self.current[1], "runtimeDependencies": self.sdk,
            "installed": False, "serialSha256": "6" * 64,
            "checks": ["check", "AOT", "Linux ELF x86-64", "guest exit status and byte-exact output"],
            "tests": [{"source": "extlibs/demo/test/base.xl", "elfSha256": "7" * 64,
                       "sha256": "3" * 64, "stdoutSha256": "5" * 64}],
        }

    def test_match_old_and_compact_sdk_receipts(self):
        self.assertTrue(matches(self.report, self.current))
        self.report["runtimeDependencySha256"] = self.current[2]
        self.assertFalse(matches(self.report, self.current))
        del self.report["runtimeDependencies"]
        self.assertTrue(matches(self.report, self.current))

    def test_reject_stale_inputs_and_partial_execution(self):
        for key, value in [("sources", {}), ("dependencies", {}), ("runtimeDependencies", {}),
                           ("checks", ["check", "AOT"]), ("serialSha256", ""), ("installed", True), ("tests", []),
                           ("tests", self.report["tests"] * 2)]:
            with self.subTest(field=key):
                self.assertFalse(matches({**self.report, key: value}, self.current))
        for key in ("source", "sha256", "stdoutSha256", "elfSha256"):
            item = {**self.report["tests"][0], key: "stale"}
            with self.subTest(field=key):
                self.assertFalse(matches({**self.report, "tests": [item]}, self.current))

    def test_gpio_requires_corresponding_linux_guest(self):
        guest = {**self.report, "name": "gpio", "platform": "linux_x64", "host": "win_x64"}
        reference = {"serialSha256": guest["serialSha256"], "chip": "gpio-sim",
                     "lines": 64, "observed": ["GPIO-GROUPS-OK"]}
        host = {"name": "gpio", "platform": "win_x64", "sources": guest["sources"], "reference": reference}
        # Earlier host reports carry device markers but no exact stdout/ELF records.
        self.assertIsNone(linux_evidence(host))
        self.assertTrue(matches(linux_evidence({**host, "linuxGuest": guest}), self.current))
        for key, value in [("name", "other"), ("platform", "win_x64"), ("host", "other"),
                           ("sources", {}), ("serialSha256", "0" * 64)]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                linux_evidence({**host, "linuxGuest": {**guest, key: value}})
        for key, value in [("chip", "other"), ("lines", 16), ("observed", [])]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                linux_evidence({**host, "linuxGuest": guest, "reference": {**reference, key: value}})

    def test_gpio_inventory_includes_both_device_tests(self):
        with tempfile.TemporaryDirectory() as tmp:
            _, deps, sdk, tests = inputs("gpio", Path(tmp).resolve())
            self.assertEqual((deps, sdk), ({}, {}))
            self.assertIn("extlibs/gpio/test/group_errors.xl", tests)
            self.assertIn("extlibs/gpio/integration/linux.xl", tests)
            self.assertEqual(tests["extlibs/gpio/integration/groups.xl"][1], digest(b"GPIO-GROUPS-OK\n"))

    def test_count_current_test_inputs_once_and_report_outdated_packages(self):
        with tempfile.TemporaryDirectory() as tmp, patch("check_core_linux_progress.ROOT", Path(tmp)), \
                patch("check_core_linux_progress.inventory", return_value=(["demo", "old", "pending"], None)), \
                patch("check_core_linux_progress.inputs", return_value=self.current):
            root = Path(tmp)
            receipts = root / "dev/release-materials/provenance"
            receipts.mkdir(parents=True)
            (root / "docs").mkdir()
            links = []
            for filename, name in [("a", "demo"), ("b", "demo"), ("c", "old")]:
                data = {**self.report, "name": name, "platform": "linux_x64"}
                if name == "old":
                    data["sources"] = {}
                (receipts / f"{filename}.json").write_text(json.dumps(data), encoding="utf-8")
                links.append(f"[](../dev/release-materials/provenance/{filename}.json)")
            (root / "docs/extlib-core-progress.md").write_text("\n".join(links), encoding="utf-8")
            result = audit()
            self.assertEqual(result["entries"], 1)
            self.assertEqual(result["matched"]["demo"]["reports"], ["a.json", "b.json"])
            self.assertEqual(result["stale"], ["old"])
            self.assertEqual(result["unreported"], ["pending"])

    def test_follow_transitive_sdk_sources_without_counting_local_packages(self):
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp).resolve()
            packages, sdk = work / "extlibs", work / "sdk"
            for folder, deps in [(packages / "demo", ["peer", "wrapper"]), (packages / "peer", []),
                                 (sdk / "wrapper", ["core"]), (sdk / "core", [])]:
                folder.mkdir(parents=True)
                spec = {"dependencies": [{"name": d} for d in deps]}
                (folder / "xlang.package.json").write_text(json.dumps(spec), encoding="utf-8")
            before = sdk_snapshots(packages, sdk)
            self.assertEqual(set(before), {"wrapper", "core"})
            (sdk / "core/data").write_bytes(b"updated")
            self.assertNotEqual(before, sdk_snapshots(packages, sdk))


if __name__ == "__main__":
    unittest.main()
