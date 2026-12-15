"""Reject signature, dependency, conversion and constant drift in the model pair."""

import copy
import re
import unittest

from check_xllm_host import BINDINGS, PRODUCTS, language_mapping
from inventory_xrt_extlibs import inventory


class ModelMappings(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.units = {}
        for name in PRODUCTS:
            root = BINDINGS / name
            key = name.replace("-", "_")
            source = (root / f"src/{key}.xl").read_text(encoding="utf8")
            header = (root / f"vendor/{name}.h").read_text(encoding="utf8")
            data = inventory(header.split(f"#if defined({key.upper()}_IMPLEMENTATION) && !defined(")[0])
            cls.units[name] = source, data

    def test_surfaces(self):
        for name, sizes in zip(PRODUCTS, ((5, 48), (3, 17)), strict=True):
            source, data = self.units[name]
            mapping, constants, _ = language_mapping(name, data, source)
            self.assertEqual((len(mapping), len(constants)), sizes)

    def test_no_extra_or_missing_members(self):
        for name, (source, table) in self.units.items():
            for line in source.splitlines():
                if not line.startswith(("export const", "    static")):
                    continue
                for replacement in ("", line + "\n" + line):
                    with self.subTest(name=name, line=line, duplicate=bool(replacement)), self.assertRaises(ValueError):
                        language_mapping(name, table, source.replace(line, replacement))

    def test_language_types_and_conversions(self):
        for name, (source, data) in self.units.items():
            for old, new in [(' @c_result("cstring")', ' @c_result("take_cstr")'),
                             (" @c_cstr(0)", ""), (" @no_raise", ""), ("uint64", "int64"),
                             ("c_uint", "c_int"), ("import xllm", ""), ("uint64 context", "c_uint context")]:
                for match in re.finditer(re.escape(old), source):
                    with self.subTest(name=name, at=match.start()), self.assertRaises(ValueError):
                        language_mapping(name, data, source[:match.start()] + new + source[match.end():])

    def test_c_types_and_arity(self):
        for name, (source, table) in self.units.items():
            mapping, _, _ = language_mapping(name, table, source)
            for function, item in mapping.items():
                signature = item["c"]
                for bad in (signature.replace("XRT_API ", "XRT_API void* "), signature.replace(");", ", char ch);"),
                            signature.replace("(", "(unsigned long ", 1)):
                    with self.subTest(name=name, c=bad), self.assertRaises(ValueError):
                        changed = copy.deepcopy(table)
                        changed["functions"][function][0]["declaration"] = bad
                        language_mapping(name, changed, source)


if __name__ == "__main__":
    unittest.main()
