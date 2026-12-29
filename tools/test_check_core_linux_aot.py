"""Check the offline Linux guest's statistics result transfer and numerical oracle."""
import json
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch
import tempfile
import unittest

from check_core_linux_aot import math_reference, verify_in_temp
from check_pkg_math_extlib import expected, prepare_inputs, samples


class CleanupTests(unittest.TestCase):
    def test_preserve_receipt_only_after_success(self):
        def run(args, work):
            (work / "cache").mkdir()
            (work / "serial.log").write_bytes(b"results")
            return {"tests": [{"case": "example"}]}

        with tempfile.TemporaryDirectory() as folder, patch("check_core_linux_aot.verify_linux", side_effect=run):
            root = Path(folder).resolve()
            receipt = verify_in_temp(SimpleNamespace(name="vectordb"), root)
            self.assertEqual([receipt], list(root.iterdir()))
            self.assertTrue(json.loads(receipt.read_text(encoding="utf-8"))["scratchRemoved"])

    def test_failed_or_interrupted_run_preserves_existing_directories(self):
        def fail(args, work):
            (work / "guest.img").write_bytes(b"partial")
            raise error

        with tempfile.TemporaryDirectory() as folder, patch("check_core_linux_aot.verify_linux", side_effect=fail):
            root = Path(folder).resolve()
            sibling = root / "downloads"
            sibling.mkdir()
            for error in (RuntimeError, KeyboardInterrupt):
                with self.assertRaises(error):
                    verify_in_temp(SimpleNamespace(name="pcap"), root)
                self.assertEqual([sibling], list(root.iterdir()))


class MathReferenceTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.work = Path(tmp.name)
        self.log = self.work / "serial.log"
        inputs = samples()
        prepare_inputs(self.work, inputs)
        self.rows = [",".join(map(str, expected(x, y))).encode() for x, y in inputs]
        self.start = b"BEGIN-MATH-CSV"
        self.end = b"END-MATH-CSV"

    def test_line_endings(self):
        for newline in (b"\n", b"\r\n"):
            self.log.write_bytes(newline.join([b"boot", self.start, *self.rows, self.end, b"PASSED-2"]))
            result = math_reference(self.work)
            self.assertEqual(result["results"]["comparisons"], 840)
            self.assertEqual((self.work / "linux.csv").read_bytes(), b"\n".join(self.rows))

    def test_missing_duplicate_and_reversed_markers(self):
        for lines in ([self.start, *self.rows], [self.start, self.start, *self.rows, self.end],
                      [self.end, *self.rows, self.start]):
            self.log.write_bytes(b"\n".join(lines))
            with self.assertRaises(RuntimeError):
                math_reference(self.work)

    def test_wrong_row_count_missing_column_or_nonfinite_result(self):
        for rows in (self.rows[1:], self.rows + [b""], [b"1"] + self.rows[1:],
                     [b"nan," + self.rows[0].split(b",", 1)[1]] + self.rows[1:]):
            self.log.write_bytes(b"\n".join([self.start, *rows, self.end]))
            with self.assertRaises(ValueError):
                math_reference(self.work)


if __name__ == "__main__":
    unittest.main()
