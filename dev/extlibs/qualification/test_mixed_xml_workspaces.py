"""Keep array and XML compiler fixtures private and remove them on every exit path."""

import os
from pathlib import Path
import subprocess
import tempfile
from threading import Barrier
import unittest
from unittest.mock import patch

if __package__:
    from . import check_mixed_arrays as arrays, check_xml_exports as xml
else:
    import check_mixed_arrays as arrays
    import check_xml_exports as xml


class CompilerWorkspaces(unittest.TestCase):
    def setUp(self):
        area = tempfile.TemporaryDirectory()
        self.addCleanup(area.cleanup)
        self.root = Path(area.name).resolve()
        self.keep = self.root / "0" / "keep.txt"
        self.keep.parent.mkdir()
        self.keep.write_bytes(b"untouched")
        self.cli = self.root / "xl"
        self.source = self.root / "input.xl"
        self.source.write_bytes(b"source")
        self.calls = {}
        self.failure = None
        self.barrier = None

    def run_step(self, command, *, cwd, env, **kwargs):
        self.assertEqual(cwd.parent, self.root)
        for key in ("TMP", "TEMP", "TMPDIR"):
            self.assertEqual(Path(env[key]), cwd)
        stage = command[1] if command[0] == self.cli else "exe"
        self.calls.setdefault(cwd, []).append(stage)
        (cwd / "object.o").touch()
        if stage == "check" and self.barrier:
            self.barrier.wait(timeout=20)
        if stage == "build":
            self.assertEqual(command[-1].parent, cwd)
            self.assertEqual(command[-1].suffix, ".exe" if os.name == "nt" else "")
            command[-1].touch()
        if stage == "exe":
            self.assertTrue(command[0].is_file())
        if self.failure == "interrupt":
            raise KeyboardInterrupt
        if self.failure == "timeout" and stage == "run":
            raise subprocess.TimeoutExpired(command, 1)
        return subprocess.CompletedProcess(command, int(stage == self.failure), b"same\n", b"")

    def assert_clean(self, count):
        self.assertEqual(len(self.calls), count)
        self.assertTrue(all(not p.exists() for p in self.calls))
        self.assertEqual(self.source.read_bytes(), b"source")
        self.assertEqual(self.keep.read_bytes(), b"untouched")

    def arrays(self, jobs=1):
        with patch.object(arrays, "INPUTS", ((self.source,),) * jobs), \
                patch.object(subprocess, "run", self.run_step):
            arrays.verify(self.cli, self.root, self.root, jobs)

    def xml(self, check):
        with patch.object(xml, "prepare", return_value=self.root / "extlibs"), \
                patch.object(xml, "deny_unsafe_construction", side_effect=check), \
                patch.object(xml, "positives", return_value=[self.source]), \
                patch.object(subprocess, "run", self.run_step):
            xml.verify(self.cli, self.root, self.root, 1)

    def test_same_array_name_in_parallel(self):
        self.barrier = Barrier(2)
        self.arrays(2)
        self.assert_clean(2)

    def test_jit_timeout_preserves_standalone_result(self):
        self.failure = "timeout"
        with self.assertRaisesRegex(RuntimeError, "jit"):
            self.arrays()
        self.assertEqual(list(self.calls.values()), [["check", "run", "build", "exe"]])
        self.assert_clean(1)

    def test_failed_build_never_executes_leftover_binary(self):
        self.failure = "build"
        with self.assertRaisesRegex(RuntimeError, "2 of 2"):
            self.arrays(2)
        self.assertTrue(all("exe" not in steps for steps in self.calls.values()))
        self.assert_clean(2)

    def test_xml_access_failure_stops_before_positives(self):
        with self.assertRaises(SystemExit):
            self.xml(SystemExit("unsafe constructor accepted"))
        self.assert_clean(0)

    def test_xml_success_releases_program(self):
        self.xml(None)
        self.assert_clean(1)

    def test_xml_interruption_releases_artifacts(self):
        self.failure = "interrupt"
        with self.assertRaises(KeyboardInterrupt):
            self.xml(None)
        self.assert_clean(1)


if __name__ == "__main__":
    unittest.main()
