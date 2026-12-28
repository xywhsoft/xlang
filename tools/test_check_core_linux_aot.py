"""Check the offline Linux guest's statistics result transfer and numerical oracle."""
from pathlib import Path
import tempfile
import unittest

from check_core_linux_aot import math_reference
from check_pkg_math_extlib import expected, prepare_inputs, samples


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
