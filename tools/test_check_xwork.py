"""Mutate each xwork declaration without invoking a tool, agent or model."""

import copy
import unittest

from check_xwork import PACKAGE, language_mapping
from inventory_xrt_extlibs import inventory


class WorkMapping(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = (PACKAGE / "src/xwork.xl").read_text(encoding="utf8")
        header = (PACKAGE / "vendor/xwork.h").read_text(encoding="utf8")
        cls.data = inventory(header.split("#if defined(XWORK_IMPLEMENTATION) && !defined(")[0])

    def test_baseline(self):
        mapping, constants, fields = language_mapping(self.data, self.source)
        self.assertEqual(set(mapping), {"xworkErrorCodeName", "xworkRuntimeConfigInit"})
        self.assertEqual((len(constants), len(fields)), (21, 10))

    def test_missing_or_duplicated_declaration(self):
        for line in self.source.splitlines():
            if not line:
                continue
            for new in ("", line + "\n" + line):
                with self.subTest(line=line, duplicate=bool(new)), self.assertRaises(ValueError):
                    language_mapping(self.data, self.source.replace(line, new, 1))

    def test_wrong_conversion_or_type(self):
        for old, new in [(' @c_result("cstring")', ' @c_result("take_cstr")'),
                         ("@c_output(0)", "@c_output(1)"), ("c_uint code", "c_int code"),
                         ("c_size iMaxEventTextBytes", "c_uint iMaxEventTextBytes"),
                         ("c_uint uAbiVersion", "c_size uAbiVersion")]:
            with self.subTest(old=old):
                self.assertIn(old, self.source)
                with self.assertRaises(ValueError):
                    language_mapping(self.data, self.source.replace(old, new))

    def test_wrong_native_signature(self):
        for symbol in ("xworkErrorCodeName", "xworkRuntimeConfigInit"):
            data = copy.deepcopy(self.data)
            entry, = data["functions"][symbol]
            entry["declaration"] = entry["declaration"].replace("(", "(unsigned flag, ")
            with self.assertRaises(ValueError):
                language_mapping(data, self.source)

    def test_wrong_layout(self):
        original = self.data["records"]["xwork_runtime_config"][0]["fieldDeclarations"]
        for idx in range(len(original)):
            with self.subTest(idx=idx):
                data = copy.deepcopy(self.data)
                fields = data["records"]["xwork_runtime_config"][0]["fieldDeclarations"]
                kind, key = fields[idx].split()
                fields[idx] = ("size_t" if kind == "uint32_t" else "uint32_t") + " " + key
                with self.assertRaises(ValueError):
                    language_mapping(data, self.source)


if __name__ == "__main__":
    unittest.main()
