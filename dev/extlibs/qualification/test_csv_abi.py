"""Regression tests for extraction of CSV's generated native C signatures."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
from check_extlib_csv_abi import collect


BINDING = """
extern "xcsv_reader_handle*" class NativeReader
    extern "xcsv_reader_next" func nextNative() as bool
"""
ASSERTION = (
    "XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_FUNCTION(&xcsv_reader_next, "
    'bool (*)(xcsv_reader_handle*)), "declared C function ABI");'
)


class CsvAbiTest(unittest.TestCase):
    def test_native_signatures_are_checked_once_across_modules(self):
        statements = collect(BINDING, [ASSERTION, ASSERTION])
        self.assertEqual(len(statements), 1)
        self.assertIn("_Generic(&xcsv_reader_next, bool (*)(xcsv_reader_handle*): 1", statements[0])

    def test_plain_external_declaration(self):
        text = "extern bool xcsv_reader_next(xcsv_reader_handle* reader);"
        self.assertEqual(collect(BINDING, [text]), [text])

    def test_call_does_not_prove_a_signature(self):
        with self.assertRaisesRegex(ValueError, "missing.*xcsv_reader_next"):
            collect(BINDING, ["ok = xcsv_reader_next(reader);"])

    def test_conflicting_modules(self):
        with self.assertRaisesRegex(ValueError, "conflicting"):
            collect(BINDING, [ASSERTION, ASSERTION.replace("bool", "int")])

    def test_unexpected_function(self):
        with self.assertRaisesRegex(ValueError, "extra.*xcsv_reader_new"):
            collect(BINDING, [ASSERTION, ASSERTION.replace("reader_next", "reader_new")])

    def test_empty_binding(self):
        with self.assertRaisesRegex(ValueError, "no CSV bindings"):
            collect("", [])


if __name__ == "__main__":
    unittest.main()
