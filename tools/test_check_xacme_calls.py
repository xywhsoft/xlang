"""Unit tests for isolated XACME host profiles. No compiler or network required."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xacme_calls as calls


class AcmeProfiles(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()

    def test_keep_distinct_registry_programs(self):
        paths = {calls.case_folder(self.root, k) for k in calls.PROGRAMS}
        self.assertEqual(len(paths), len(calls.PROGRAMS))
        self.assertIn(self.root / "cases/examples/registry", paths)
        self.assertIn(self.root / "cases/test/registry", paths)

    def test_runtime_object_names_are_unique(self):
        selected = calls.sources()
        self.assertEqual(selected.count(calls.RESIDENT), 1)
        self.assertEqual(len({Path(k).stem for k in selected}), len(selected))
        for path in selected:
            self.assertTrue((calls.ROOT / path).is_file(), path)

    def test_kept_module_must_belong_to_this_compiler(self):
        path = self.root / "tmp" / "with space"
        path.mkdir(parents=True)
        (path / "module.c").write_bytes(b"entry")
        log = "temporary files kept: " + str(path)
        self.assertEqual(calls.generated_source(self.root, "", log), path / "module.c")
        with self.assertRaisesRegex(ValueError, "outside"):
            calls.generated_source(self.root / "different", log, "")
        with self.assertRaisesRegex(ValueError, "expected one"):
            calls.generated_source(self.root, log, log)

    def test_empty_missing_and_unknown_counters(self):
        (self.root / "raw").mkdir()
        args = ({}, self.root, self.root, {"xrtAcmeOne"}, 5)
        with self.assertRaisesRegex(ValueError, "unexpected profile"):
            calls.counters(*args)
        (self.root / "raw/xl6_xacme.gcda").touch()
        with patch.object(calls, "collect_hits", return_value={"xacme": {"calls": {"other": 1}}}):
            with self.assertRaisesRegex(ValueError, "API map"):
                calls.counters(*args)
        with patch.object(calls, "collect_hits", return_value={"xacme": {"calls": {"other": 1, "xrtAcmeOne": 0}}}):
            self.assertEqual(calls.counters(*args), {"xrtAcmeOne": 0})
        (self.root / "raw/foreign.gcda").touch()
        with self.assertRaisesRegex(ValueError, "unexpected profile"):
            calls.counters(*args)

    def test_distinguish_no_hits_from_incomplete_data(self):
        result = calls.summarize({"first": {"a": 2, "b": 0}, "second": {"a": 1, "b": 0}}, {"a", "b"})
        self.assertEqual(result["declared"], 2)
        self.assertEqual(result["observed"], 1)
        self.assertEqual(result["hits"], {"a": {"first": 2, "second": 1}})
        self.assertEqual(result["zero"], ["b"])
        for row in ({"a": 1}, {"a": 1, "b": -1}, {"a": True, "b": 0}):
            with self.subTest(row=row), self.assertRaises(ValueError):
                calls.summarize({"first": row}, {"a", "b"})

    def test_reject_diagnostics_and_unexpected_output(self):
        (self.root / "normal.out").write_bytes(b"ok\r\n")
        (self.root / "normal.err").write_bytes(b"")
        self.assertEqual(calls.output(self.root / "normal", "ok"), "ok")
        with self.assertRaises(ValueError):
            calls.output(self.root / "normal", "wrong")
        (self.root / "normal.err").write_bytes(b"warning")
        with self.assertRaises(ValueError):
            calls.output(self.root / "normal", "ok")

    def test_profile_has_no_external_store_or_package_overrides(self):
        with patch.dict(calls.os.environ, {"XACME_STORE_ROOT": "test", "GCOV_PREFIX": "old",
                                          "XLANG_PACKAGE_PATH": "elsewhere", "PATH": "toolchain"}, clear=True):
            self.assertEqual(calls.environment(), {"PATH": "toolchain"})


if __name__ == "__main__":
    unittest.main()
