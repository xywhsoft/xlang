"""Ensure new or missing preview programs cannot disappear from the full check."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from check import verify_inventory


class Inventory(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.src = Path(folder.name) / "source"
        self.installed = Path(folder.name) / "runtime"
        for path in (self.src / "test", self.src / "examples", self.installed / "examples"):
            path.mkdir(parents=True)
        for name in ("call.xl", "control.xl", "peer.c", "native_binding_contract.xl"):
            (self.src / "test" / name).touch()
        (self.src / "examples/a.xl").write_bytes(b"one\ntwo\n")
        (self.installed / "examples/a.xl").write_bytes(b"one\r\ntwo\r\n")

    def verify(self, test="call"):
        verify_inventory(self.src, {test: "ok"}, {"control": ("peer.c", "0")},
                         {"a": "ok"}, self.installed)

    def test_matching(self):
        self.verify()

    def test_unknown_test_and_lesson(self):
        for folder in ("test", "examples"):
            extra = self.src / folder / "new.xl"
            extra.touch()
            with self.assertRaisesRegex(ValueError, "unregistered.*new"):
                self.verify()
            extra.unlink()

    def test_missing(self):
        for name in ("call.xl", "control.xl", "peer.c", "native_binding_contract.xl"):
            path = self.src / "test" / name
            path.unlink()
            with self.assertRaisesRegex(ValueError, "missing"):
                self.verify()
            path.touch()

    def test_collisions(self):
        for name in ("a", "control", "native_binding_contract"):
            with self.assertRaisesRegex(ValueError, "duplicate"):
                self.verify(name)

    def test_stale_or_absent_installed_lesson(self):
        path = self.installed / "examples/a.xl"
        path.write_bytes(b"old")
        with self.assertRaisesRegex(ValueError, "installed lesson"):
            self.verify()
        path.unlink()
        with self.assertRaisesRegex(ValueError, "installed lesson"):
            self.verify()


if __name__ == "__main__":
    unittest.main()
