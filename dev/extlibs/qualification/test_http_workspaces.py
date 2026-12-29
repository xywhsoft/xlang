"""Protect per-case ownership, exit handling and temporary file cleanup."""

from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import tempfile
from threading import Barrier
import unittest
from unittest.mock import patch

if __package__:
    from . import check_http_compat as suite
else:
    import check_http_compat as suite


class CaseWorkspace(unittest.TestCase):
    def setUp(self):
        area = tempfile.TemporaryDirectory()
        self.addCleanup(area.cleanup)
        self.root = Path(area.name).resolve()
        self.source = self.root / "owners.xl"
        self.source.write_bytes(b"input")
        self.old = self.root / "owners" / "owners" / "keep"
        self.old.parent.mkdir(parents=True)
        self.old.write_bytes(b"keep")
        self.seen = set()

    def step(self, command, *, cwd, env, **kwargs):
        parent = cwd.parent
        self.assertEqual(parent.parent, self.root)
        self.assertEqual(Path(env["XLANG_PACKAGE_PATH"]), self.root)
        for key in ["TEMP", "TMP", "TMPDIR"]:
            self.assertEqual(Path(env[key]), parent)
        self.seen.add(parent)
        (cwd / "fixture").touch()
        (parent / "native.o").touch()
        if cwd.name == "run-build":
            self.assertEqual(command[-1].parent, parent)
            command[-1].touch()
        if cwd.name == "run-exe":
            self.assertTrue(command[0].is_file())
            self.assertTrue((parent / "run-jit/fixture").is_file())
        text = "done\n" if cwd.name in {"run-jit", "run-exe"} else ""
        return subprocess.CompletedProcess(command, 0, stdout=text, stderr="")

    def check(self):
        return suite.run_case(("owners", self.source, "done"), self.root / "xl", self.root, self.root)

    def assert_clean(self):
        self.assertTrue(self.seen)
        self.assertTrue(all(not temp.exists() for temp in self.seen))
        self.assertEqual(self.old.read_bytes(), b"keep")
        self.assertEqual(self.source.read_bytes(), b"input")

    def test_repeat_and_parallel_runs(self):
        barrier = Barrier(2)

        def run(command, **kwargs):
            if kwargs["cwd"].name == "run-check":
                barrier.wait(timeout=15)
            return self.step(command, **kwargs)

        with patch.object(subprocess, "run", run), ThreadPoolExecutor(2) as pool:
            results = list(pool.map(lambda _: self.check(), range(2)))
        self.assertTrue(all(r["passed"] for r in results))
        self.assertEqual(len(self.seen), 2)
        self.assert_clean()

    def test_jit_timeout_keeps_standalone_check(self):
        def run(command, **kwargs):
            result = self.step(command, **kwargs)
            if kwargs["cwd"].name == "run-jit":
                raise subprocess.TimeoutExpired(command, 240)
            return result

        with patch.object(subprocess, "run", run):
            result = self.check()
        self.assertFalse(result["passed"])
        self.assertIsNone(result["steps"]["jit"]["exit"])
        self.assertEqual(result["steps"]["exe"]["stdout"], "done\n")
        self.assert_clean()

    def test_build_returns_early(self):
        def run(command, **kwargs):
            result = self.step(command, **kwargs)
            if kwargs["cwd"].name == "run-build":
                result.returncode = 3
            return result

        with patch.object(subprocess, "run", run):
            result = self.check()
        self.assertFalse(result["passed"])
        self.assertNotIn("exe", result["steps"])
        self.assert_clean()

    def test_interrupted_execution(self):
        def run(command, **kwargs):
            self.step(command, **kwargs)
            raise KeyboardInterrupt

        with patch.object(subprocess, "run", run), self.assertRaises(KeyboardInterrupt):
            self.check()
        self.assert_clean()

    def test_default_host_tools(self):
        self.assertEqual(suite.CLI.parent, suite.RUNTIME)
        self.assertEqual(suite.CLI.name, "xl.exe" if os.name == "nt" else "xl")
        self.assertEqual(suite.LIBRARIES, ("xl.dll", "xlc.dll") if os.name == "nt"
                         else ("libxl.so", "libxlc.so"))


if __name__ == "__main__":
    unittest.main()
