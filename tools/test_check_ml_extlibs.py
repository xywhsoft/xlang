"""Test package content, reproducibility and isolation without a native toolchain."""
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
import zipfile

from check_core_extlibs import require_typed_catches
from check_ml_extlibs import archive_package, sha, verify


class TypedCatchTest(unittest.TestCase):
    def test_rejects_misleading_catch_before_compilation(self):
        for section in ("src", "test", "examples", "integration"):
            with self.subTest(section=section), TemporaryDirectory() as tmp:
                package = Path(tmp) / "extlibs/fixture"
                script = package / section / "bad.xl"
                script.parent.mkdir(parents=True)
                script.write_text("try\n    assert false\ncatch IOError // too broad\nend\n", encoding="utf-8")
                with self.assertRaisesRegex(ValueError, r"bad\.xl:3: bind a variable"):
                    verify(package, None, Path(tmp))

    def test_accepts_typed_and_deliberate_catch_all(self):
        with TemporaryDirectory() as tmp:
            script = Path(tmp) / "typed.xl"
            script.write_text("catch TimeoutError caught\ncatch error\n", encoding="utf-8")
            require_typed_catches(script)


class PackageArchiveTest(unittest.TestCase):
    def archive(self, work, timestamp, contents):
        package = work / "extlibs" / "fixture"
        files = {"src/fixture.xl": contents, "native/mock.bin": b"\0\xff", "LICENSE": b"sample"}
        for relative, data in files.items():
            path = package / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
            os.utime(path, (timestamp, timestamp))
        (work / "outside").write_text("excluded", encoding="utf-8")
        archive, restored = archive_package(package, work)
        with zipfile.ZipFile(archive) as reader:
            self.assertEqual(reader.namelist(), sorted("extlibs/fixture/" + name for name in files))
        self.assertEqual((restored / "native/mock.bin").read_bytes(), b"\0\xff")
        return sha(archive)

    def test_root_and_mtime_do_not_change_bytes(self):
        with TemporaryDirectory() as tmp:
            a = self.archive(Path(tmp) / "first", 1600000000, b"same")
            b = self.archive(Path(tmp) / "second", 1700000000, b"same")
            self.assertEqual(a, b)

    def test_changed_content_changes_archive(self):
        with TemporaryDirectory() as tmp:
            a = self.archive(Path(tmp) / "first", 1600000000, b"before")
            b = self.archive(Path(tmp) / "second", 1600000000, b"after")
            self.assertNotEqual(a, b)


if __name__ == "__main__":
    unittest.main()
