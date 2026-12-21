import shutil
import subprocess
import unittest

from inventory_xrt_extlibs import inventory
from xrt_declaration_probe import declaration_probe, field_names


SOURCE = """typedef struct xpart xpart;
typedef bool (*writer)(const void* data, size_t size);
struct xpart {
    xpart* Children;
    size_t Count;
};
XRT_API bool consume(xpart* part, writer emit);
"""


class DeclarationProbeTests(unittest.TestCase):
    def probe(self, declaration):
        actual = "#include <stddef.h>\n#include <stdbool.h>\n#define XRT_API\n" + SOURCE
        return declaration_probe(inventory(declaration), {}, include=actual, api="XRT_API")

    @unittest.skipUnless(shutil.which("gcc"), "requires GCC")
    def test_full_width_integer_constants(self):
        values = {"UNKNOWN": (1 << 64) - 1, "HIGH": 1 << 63, "LOW": -(1 << 63)}
        for actual in ("UINT64_MAX", "(UINT64_MAX - 1)", "(-1)"):
            header = ("#include <stdint.h>\n#define HIGH (UINT64_C(1) << 63)\n"
                      f"#define LOW INT64_MIN\n#define UNKNOWN {actual}\n")
            source = declaration_probe(inventory(header), values, include=header, api="XRT_API")
            proc = subprocess.run(["gcc", "-std=gnu11", "-Werror", "-fsyntax-only", "-x", "c", "-"],
                                  input=source, capture_output=True, text=True)
            self.assertEqual(proc.returncode == 0, actual == "UINT64_MAX", proc.stderr)
        for value in (1 << 64, -(1 << 63) - 1):
            with self.assertRaisesRegex(ValueError, "64-bit range"):
                declaration_probe(inventory(header), {"UNKNOWN": value}, include=header, api="XRT_API")

    def test_api_marker(self):
        with self.assertRaisesRegex(ValueError, "unexpected API marker"):
            self.probe(SOURCE.replace("XRT_API", "OTHER_API"))

    def test_grouped_fields_keep_nested_commas(self):
        fields = ["int *First, Next[BOUND(1, 2)]", "void (*Ready)(int, int), (*Done)(int, int)"]
        self.assertEqual(list(field_names(fields)), ["First", "Next", "Ready", "Done"])

    def test_promoted_members_and_multidimensional_array(self):
        fields = ["union { int A, B; unsigned char Raw[2][4]; }", "union { int X, Y; } As",
                  "unsigned char Data[N] [M][K]"]
        self.assertEqual(list(field_names(fields)), ["A", "B", "Raw", "As", "Data"])

    @unittest.skipUnless(shutil.which("gcc"), "requires GCC")
    def test_named_union_with_nested_struct(self):
        source = """typedef struct event {
            union {
                struct { unsigned start, end; void (*callback)(int, int); } text;
                unsigned char raw[24];
            } payload;
        } event;
        """
        for before, after in (("", ""), ("unsigned start", "int start"), ("start, end", "end, start"),
                              ("int, int", "int, long"), ("raw[24]", "raw[23]")):
            with self.subTest(after=after):
                probe = declaration_probe(inventory(source), {}, include=source.replace(before, after), api="XRT_API")
                self.assertIn("offsetof(event, payload.text.start)", probe)
                self.assertIn("offsetof(event, payload.text.callback)", probe)
                proc = subprocess.run(["gcc", "-std=gnu11", "-Wall", "-Werror", "-fsyntax-only", "-x", "c", "-"],
                                      input=probe, text=True, capture_output=True, timeout=30)
                if after:
                    self.assertNotEqual(proc.returncode, 0)
                    self.assertIn("static assertion failed", proc.stderr)
                else:
                    self.assertEqual(proc.returncode, 0, proc.stderr)

    @unittest.skipUnless(shutil.which("gcc"), "requires GCC")
    def test_swapped_middle_fields_same_size(self):
        source = "typedef struct info { int Total, Idle, Busy, Pending; } info;\n"
        probe = declaration_probe(inventory(source), {}, include=source.replace("Idle, Busy", "Busy, Idle"),
                                  api="XRT_API")
        proc = subprocess.run(["gcc", "-std=gnu11", "-Werror", "-fsyntax-only", "-x", "c", "-"],
                              input=probe, text=True, capture_output=True, timeout=30)
        self.assertNotEqual(proc.returncode, 0)
        self.assertIn("static assertion failed", proc.stderr)
        self.assertIn("offsetof(info, Idle)", proc.stderr)

    @unittest.skipUnless(shutil.which("gcc"), "requires GCC")
    def test_tag_before_later_typedef(self):
        source = "struct result;\ntypedef struct result { int Value; } result;\n"
        table = inventory(source)
        self.assertIn("result", table["aliases"])
        for tag in ("result", "different"):
            with self.subTest(tag=tag):
                actual = source.replace("typedef struct result", "typedef struct " + tag)
                probe = declaration_probe(table, {}, include=actual, api="XRT_API")
                proc = subprocess.run(["gcc", "-std=gnu11", "-Werror", "-fsyntax-only", "-x", "c", "-"],
                                      input=probe, text=True, capture_output=True, timeout=30)
                if tag == "result":
                    self.assertEqual(proc.returncode, 0, proc.stderr)
                else:
                    self.assertNotEqual(proc.returncode, 0)
                    self.assertIn("static assertion failed", proc.stderr)

    @unittest.skipUnless(shutil.which("gcc"), "requires GCC")
    def test_text_macro_compares_bytes_after_nul(self):
        actual = r'#define XWORK_VERSION_TEXT "3.1\000a"'
        for text, valid in ((r'"3.1\000a"', True), (r'"3.1\000b"', False), ('"3.1"', False)):
            with self.subTest(text=text):
                table = inventory("#define XWORK_VERSION_TEXT " + text + "\n")
                self.assertIn("XWORK_VERSION_TEXT", table["macros"])
                probe = declaration_probe(table, {}, include=actual, api="XRT_API")
                proc = subprocess.run(["gcc", "-std=gnu11", "-Wall", "-Werror", "-fsyntax-only", "-x", "c", "-"],
                                      input=probe, text=True, capture_output=True, timeout=30)
                if valid:
                    self.assertEqual(proc.returncode, 0, proc.stderr)
                else:
                    self.assertNotEqual(proc.returncode, 0)
                    self.assertIn("static assertion failed", proc.stderr)

    @unittest.skipUnless(shutil.which("gcc"), "requires GCC")
    def test_recursive_layout_and_signature(self):
        for before, after in (("", ""), ("xpart* Children", "const xpart* Children"),
                              ("size_t Count", "unsigned char Count"), ("bool (*writer)", "void (*writer)"),
                              ("consume(xpart*", "consume(xpart**")):
            with self.subTest(change=after):
                probe = self.probe(SOURCE.replace(before, after))
                proc = subprocess.run(["gcc", "-std=gnu11", "-Werror", "-fsyntax-only", "-x", "c", "-"],
                                      input=probe, text=True, capture_output=True, timeout=30)
                if not after:
                    self.assertEqual(proc.returncode, 0, proc.stderr)
                else:
                    self.assertNotEqual(proc.returncode, 0)
                    self.assertIn("static assertion failed", proc.stderr)

    @unittest.skipUnless(shutil.which("gcc"), "requires GCC")
    def test_anonymous_enums_and_tag_alias(self):
        header = ("struct payload;\ntypedef struct payload payload;\n"
                  "enum { START = 3, NEXT, LAST = NEXT + 1 };\n"
                  "enum { OTHER = -1, EMPTY };\n")
        table = inventory(header)
        self.assertEqual(len(table["records"]), 2)
        self.assertEqual(len(table["aliases"]["payload"]), 2)
        for before, after in (("", ""), ("3", "4"), ("-1", "-2"),
                              ("typedef struct payload", "typedef struct other")):
            with self.subTest(change=after):
                text = header.replace(before, after)
                probe = declaration_probe(table, {}, include=text, api="XRT_API")
                proc = subprocess.run(["gcc", "-std=gnu11", "-Werror", "-fsyntax-only", "-x", "c", "-"],
                                      input=probe, text=True, capture_output=True, timeout=30)
                if after:
                    self.assertNotEqual(proc.returncode, 0)
                    self.assertIn("static assertion failed", proc.stderr)
                else:
                    self.assertEqual(proc.returncode, 0, proc.stderr)

    @unittest.skipUnless(shutil.which("gcc"), "requires GCC")
    def test_recursive_typedef_keeps_the_original_pointer_targets(self):
        expected = "typedef struct node { struct node *prev, *next; } node;\n"
        for other in ("node", "different"):
            header = expected.replace("struct node *prev", f"struct {other} *prev")
            probe = declaration_probe(inventory(expected), {}, include=header, api="XRT_API")
            result = subprocess.run(["gcc", "-std=gnu11", "-Werror", "-fsyntax-only", "-x", "c", "-"],
                                    input=probe, text=True, capture_output=True, timeout=30)
            if other == "node":
                self.assertEqual(result.returncode, 0, result.stderr)
            else:
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("static assertion failed", result.stderr)

    def test_unrelated_duplicate_aliases_are_not_combined(self):
        for alias in ("typedef union payload payload;", "typedef struct other payload;",
                      "#if defined(MODE)\ntypedef struct payload payload;\n#endif"):
            with self.subTest(alias=alias):
                table = inventory("struct payload;\n" + alias + "\n")
                with self.assertRaisesRegex(ValueError, "ambiguous"):
                    declaration_probe(table, {}, include="", api="XRT_API")


if __name__ == "__main__":
    unittest.main()
