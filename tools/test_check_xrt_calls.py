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

    def test_no_data_is_not_success(self):
        with self.assertRaisesRegex(ValueError, "no dynamic profile"):
            calls.run_group("xl", "missing", [], self.root, self.root, {}, 1)

    def test_runner_checks_dynamic_linkage_and_output(self):
        lesson = self.root / "run.xl"
        lesson.write_text("println(1)", encoding="utf-8")
        with patch.object(calls.subprocess, "run") as run:
            run.return_value = calls.subprocess.CompletedProcess([], 0, b"2", b"")
            with self.assertRaisesRegex(ValueError, "a/run failed"):
                calls.run_group("xl", "a", [(lesson, "1")], self.root, self.root, {}, 1)
            command = run.call_args.args[0]
            options = run.call_args.kwargs
            self.assertEqual(command[-2:], ["--native-linkage", "dynamic"])
            self.assertNotIn("XLANG_PACKAGE_PATH", options["env"])
            self.assertEqual(Path(options["env"]["GCOV_PREFIX"]), self.root / "a/counters")
            self.assertEqual((self.root / "a/run/stdout").read_bytes(), b"2")
            run.return_value = calls.subprocess.CompletedProcess([], 0, b"1", b"libgcov profiling error")
            with self.assertRaisesRegex(ValueError, "b/run failed"):
                calls.run_group("xl", "b", [(lesson, "1")], self.root, self.root, {}, 1)


if __name__ == "__main__":
    unittest.main()
