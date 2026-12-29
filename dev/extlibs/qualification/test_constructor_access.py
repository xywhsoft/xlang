"""Keep constructor checks compile-only and retire each typed IR file promptly."""

from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

if __package__:
    from . import check_constructor_access as guard
else:
    import check_constructor_access as guard


class ConstructorWorkspaces(unittest.TestCase):
    def setUp(self):
        area = tempfile.TemporaryDirectory()
        self.addCleanup(area.cleanup)
        self.root = Path(area.name).resolve()
        self.seen = []
        self.previous = self.root / "build/test/keep.txt"
        self.previous.parent.mkdir(parents=True)
        self.previous.write_text("keep", encoding="utf-8")

    def compile_only(self, args, *, env, **kwargs):
        folder = Path(env["TEMP"])
        self.assertEqual(str(folder), env["TMP"])
        self.assertEqual(str(folder), env["TMPDIR"])
        self.assertTrue(folder.is_dir())
        if args[1] == "check":
            self.assertTrue(all(not item.exists() for item in self.seen))
            self.seen.append(folder)
            (folder / "intermediate.o").touch()
            source = args[2]
        else:
            self.assertEqual(args[2], "ir-typed")
            self.assertEqual(folder, self.seen[-1])
            self.assertEqual(args[-1].parent, folder)
            args[-1].write_bytes(b"{}")
            source = args[1]
        private = source.stem not in {"factory_and_public_overload", "public_base"}
        error = b"[sem] private class member is not accessible" if private else b""
        return subprocess.CompletedProcess(args, int(private), stdout=b"", stderr=error)

    def exercise(self, run):
        argv = ["test", "--source-driver", str(self.root / "driver")]
        with mock.patch.object(sys, "argv", argv), mock.patch.object(guard, "ROOT", self.root), \
             mock.patch.object(guard, "NEGATIVES", {}), mock.patch.object(subprocess, "run", side_effect=run):
            guard.main()

    def assert_clean(self):
        self.assertTrue(self.seen)
        self.assertTrue(all(not item.parent.exists() for item in self.seen))
        self.assertEqual(self.previous.read_text(encoding="utf-8"), "keep")

    def test_one_directory_per_case(self):
        self.exercise(self.compile_only)
        self.assertEqual(len(set(self.seen)), 7)
        self.assert_clean()

    def test_missing_access_diagnostics_fail(self):
        def accept(args, **kwargs):
            self.compile_only(args, **kwargs)
            return subprocess.CompletedProcess(args, 0, stdout=b"", stderr=b"")

        with self.assertRaisesRegex(SystemExit, "expected 1 access errors"):
            self.exercise(accept)
        self.assert_clean()

    def test_interrupted_ir_generation(self):
        def interrupt(args, **kwargs):
            result = self.compile_only(args, **kwargs)
            if args[2] == "ir-typed":
                raise KeyboardInterrupt
            return result

        with self.assertRaises(KeyboardInterrupt):
            self.exercise(interrupt)
        self.assert_clean()


if __name__ == "__main__":
    unittest.main()
