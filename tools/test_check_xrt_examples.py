"""Check the SDK inputs required by the isolated XRT example runner."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from check_xrt_examples import digest, stage_toolchain


class ToolchainStagingTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.xl = root / "sdk/xl"
        self.runtime = root / "test"
        self.include = self.xl.parent / "include"
        self.include.mkdir(parents=True)
        self.runtime.mkdir()
        self.xl.write_bytes(b"compiler")
        self.headers = ("xrt.h", "xl_foreign_net.h", "xl_foreign_error.h")
        for name in self.headers:
            (self.include / name).write_bytes(name.encode("ascii"))

    def test_compiler_headers_in_input_report(self):
        (self.include / "unrelated.h").write_bytes(b"other")
        tools = stage_toolchain(self.xl, self.runtime)
        self.assertEqual(set(tools), {"xl", *("include/" + n for n in self.headers)})
        for key, value in tools.items():
            self.assertEqual(value, digest(self.xl.parent / key))
            self.assertEqual(value, digest(self.runtime / key))
        self.assertFalse((self.runtime / "include/unrelated.h").exists())

    def test_incomplete_sdk_fails_before_staging(self):
        (self.include / "xl_foreign_error.h").unlink()
        with self.assertRaisesRegex(ValueError, r"xl_foreign_error\.h"):
            stage_toolchain(self.xl, self.runtime)
        self.assertEqual(list(self.runtime.iterdir()), [])


if __name__ == "__main__":
    unittest.main()
