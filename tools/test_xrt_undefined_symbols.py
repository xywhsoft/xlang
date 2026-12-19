"""Regression tests for native provider dependency discovery."""

import unittest

from stage_xjwt_dynamic import undefined_symbols


class UndefinedSymbolsTests(unittest.TestCase):
    def test_first_reference_survives_subprocess_trimming(self):
        output = "                 U __xrtMailAuthEncode\r\n                 U xrtTimer\r\n"
        expected = {"__xrtMailAuthEncode", "xrtTimer"}
        self.assertEqual(undefined_symbols(output.strip()), expected)
        self.assertEqual(undefined_symbols(output), expected)

    def test_single_peer_and_duplicate_import(self):
        self.assertEqual(undefined_symbols("U xllmModelInit"), {"xllmModelInit"})
        self.assertEqual(undefined_symbols("U __mingw_snprintf\n\tU __mingw_snprintf"), {"__mingw_snprintf"})

    def test_only_complete_strong_undefined_rows(self):
        self.assertEqual(undefined_symbols(""), set())
        output = "U\nname\n w weak\n0001 T defined\n U one extra\n\tU __imp_xrtTimer\n"
        self.assertEqual(undefined_symbols(output), {"__imp_xrtTimer"})


if __name__ == "__main__":
    unittest.main()
