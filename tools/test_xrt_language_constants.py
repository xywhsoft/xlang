import shutil
import subprocess
import unittest

from inventory_xrt_extlibs import inventory
from xrt_constant_runs import program
from xrt_language_constants import compare, literals


class PublicConstants(unittest.TestCase):
    def test_escaped_json_prefix(self):
        source = r'export const string PREFIX = "{\"kind\":\""'
        native = r'#define PREFIX "{\"kind\":\""'
        checks, code = compare("xllm", inventory(native + "\n"), {"message.xl": source})
        self.assertEqual(checks["matched"]["PREFIX"]["PREFIX"]["value"], '{"kind":"')
        self.assertIn(r'sizeof("{\"kind\":\"")', code)
        for raw in (r'"a\\b"', r'"a\nb"', r'"a\0b"', '"a" + "b"', r'"a\"'):
            with self.subTest(raw=raw), self.assertRaises(ValueError):
                literals({"message.xl": "export const string BAD = " + raw})

    def test_manifest_literals(self):
        records = literals({"messages.xl": """// export const c_int STATUS = 2
export const c_int STATUS = -1
export const c_size BOUND = c_size(70)
export const c_uint FLAGS = 0x584d4401
export const string URL = "https://localhost/example"
const c_int PRIVATE = 0
"""})
        self.assertEqual(list(records), ["STATUS", "BOUND", "FLAGS", "URL"])
        self.assertEqual(records["FLAGS"]["value"], 0x584d4401)
        self.assertEqual(records["BOUND"], dict(value=70, type="c_size", path="messages.xl", line=3))
        self.assertEqual(records["URL"]["value"], "https://localhost/example")

    def test_size_sentinel(self):
        value = literals({"a.xl": "export const c_size NONE = ~c_size(0)"})
        self.assertEqual(value["NONE"]["value"], (1 << 64) - 1)
        with self.assertRaises(ValueError):
            literals({"a.xl": "export const c_int NONE = ~c_size(0)"})

    def test_review_unknown_forms(self):
        for value in ("c_uint A = -1", "c_int A = 2147483648", "c_uchar A = 256",
                      "c_size A = 18446744073709551616", "float A = 0", "int A = 1+1",
                      "c_int A = 01", 'string A = "a\\nb"', "c_size A = int(2)"):
            with self.subTest(value=value), self.assertRaises(ValueError):
                literals({"a.xl": "export const " + value})
        with self.assertRaisesRegex(ValueError, "duplicate"):
            literals({"a.xl": "export const int A = 1", "b.xl": "export const c_uint A = 1"})
        with self.assertRaisesRegex(ValueError, "conditional"):
            literals({"a.xl": "#if POSIX\nexport const int A = 1\n#end"})

    def test_program_checks_all_exports_in_small_groups(self):
        values = {f"KEY_{i}": {f"KEY_{i}": dict(type="c_int", value=i)} for i in range(97)}
        values["LIMIT"] = {"LIMIT": dict(type="c_size", value=(1 << 64) - 1)}
        values["LABEL"] = {"LABEL": dict(type="string", value="v1")}
        source, marker = program("xws-client", values)
        self.assertIn('import "xws-client" as api', source)
        self.assertEqual(source.count("    assert api."), 99)
        self.assertEqual(source.count("func part"), 3)
        self.assertIn("api.LIMIT == c_size(uint64(18446744073709551615))", source)
        self.assertIn('api.LABEL == "v1"', source)
        self.assertEqual(marker, "xws-client 99")
        with self.assertRaisesRegex(ValueError, "no constants"):
            program("xws", {})

    def test_match_only_known_aliases(self):
        table = inventory("#define XURL_HAS_PORT 16u\n#define XURL_NEW 1\n#define LENGTH(T) sizeof(T)\n")
        sources = {"url.xl": "export const int URL_HAS_PORT = 16\nexport const int URL_NEW = 1"}
        report, code = compare("xhttp", table, sources)
        self.assertEqual(report["missing"], ["XURL_NEW"])
        self.assertEqual(report["otherExports"], ["URL_NEW"])
        self.assertEqual(report["functionMacros"], ["LENGTH"])
        self.assertEqual(report["matched"]["XURL_HAS_PORT"]["URL_HAS_PORT"]["value"], 16)
        self.assertEqual(code.count("_Static_assert"), 1)
        other, _ = compare("xhttp-client", table, sources)
        self.assertEqual(other["missing"], ["XURL_HAS_PORT", "XURL_NEW"])

    @unittest.skipUnless(shutil.which("gcc"), "requires GCC")
    def test_compile_sign_width_enum_strings_and_aliases(self):
        header = """#include <stdint.h>
enum { STATUS = -1, READY };
#define NO_LIMIT UINT64_MAX
#define XURL_HAS_PORT 16u
#define LABEL "v1"
"""
        exports = """export const c_int STATUS = -1
export const c_uint READY = 0
export const uint64 NO_LIMIT = 18446744073709551615
export const c_uint XURL_HAS_PORT = 16
export const int URL_HAS_PORT = 16
export const string LABEL = "v1"
"""
        for before, after in [("", ""), ("= -1", "= -2"), ("= -1", "= 18446744073709551615ULL"),
                              ("UINT64_MAX", "(-1)"), ("= -1, READY", "= -1, READY = 1"),
                              ('"v1"', '"v2"'), ('"v1"', '"v1\\0"'), ("16u", "32u")]:
            with self.subTest(before=before, after=after):
                result, code = compare("xhttp", inventory(header), {"test.xl": exports})
                self.assertFalse(result["missing"])
                self.assertEqual(len(result["matched"]), 5)
                self.assertEqual(code.count("_Static_assert"), 6)
                compiled = subprocess.run(["gcc", "-std=gnu11", "-x", "c", "-fsyntax-only", "-"],
                                          input=header.replace(before, after) + code, text=True,
                                          capture_output=True, timeout=30)
                self.assertEqual(compiled.returncode == 0, not before, compiled.stderr)
                if before:
                    self.assertIn("xlang ", compiled.stderr)


if __name__ == "__main__":
    unittest.main()
