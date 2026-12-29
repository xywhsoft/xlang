"""Verify immediate release of public-driver build outputs on all execution paths."""

import hashlib
from pathlib import Path
import tempfile
import unittest
from unittest import mock

if __package__:
    from . import check_static_leaf as guard
else:
    import check_static_leaf as guard


class CaseCleanup(unittest.TestCase):
    def setUp(self):
        area = tempfile.TemporaryDirectory()
        self.addCleanup(area.cleanup)
        self.root = Path(area.name)
        self.fixture = self.root / "input.xl"
        self.fixture.write_bytes(b"fixture")
        self.previous = self.root / "positive"
        self.previous.mkdir()
        (self.previous / "keep").touch()
        self.seen = []

    def invoke(self, driver, source, packages, out, mode, *args):
        self.assertTrue((self.previous / "keep").is_file())
        self.assertNotEqual(out, self.previous)
        if mode == "run":
            self.assertTrue(all(not p.exists() for p in self.seen))
            self.seen.append(out)
            return guard.TRACE
        self.assertEqual(self.seen[-1], out)
        if mode == "exe":
            (out / "exe.exe").touch()
            (out / "exe.temps").mkdir()
            module = "" if self.refused else (
                guard.REGISTER + "\nxl6NativeHandleTraceLeaf\n"
                "static const XL6_OwnershipDomainV1 xlir_entry_leaf_domain")
            (out / "exe.temps/module.c").write_text(module, encoding="utf-8")
            return ""
        self.assertEqual(mode, "standalone")
        self.assertTrue((out / "exe.exe").is_file())
        if self.refused:
            self.assertEqual(args, (1, guard.STATE_ERROR))
            return "create\nbody\n"
        return guard.TRACE

    def exercise(self, invoke, refused=False):
        self.refused = refused
        with mock.patch.object(guard, "invoke", side_effect=invoke):
            return guard.compare("driver", self.fixture, self.root, self.previous,
                                 int(not refused), guard.TRACE, refused=refused)

    def assert_clean(self):
        self.assertTrue(self.seen)
        self.assertTrue(all(not p.exists() for p in self.seen))
        self.assertTrue((self.previous / "keep").is_file())

    def test_checked_outputs_and_expected_refusal(self):
        for refused in [False, True]:
            report = self.exercise(self.invoke, refused)
            text = "create\nbody\n" if refused else guard.TRACE
            self.assertEqual(report["stdoutSha256"], hashlib.sha256(text.encode()).hexdigest())
            self.assert_clean()

    def test_mismatch_still_fails(self):
        def mismatch(*args):
            text = self.invoke(*args)
            return "different" if args[4] == "standalone" else text

        with self.assertRaisesRegex(RuntimeError, "differs from EXE"):
            self.exercise(mismatch)
        self.assert_clean()

    def test_interrupted_compile(self):
        def interrupt(*args):
            text = self.invoke(*args)
            if args[4] == "exe":
                raise KeyboardInterrupt
            return text

        with self.assertRaises(KeyboardInterrupt):
            self.exercise(interrupt)
        self.assert_clean()


if __name__ == "__main__":
    unittest.main()
