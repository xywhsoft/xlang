import shutil
import subprocess
import unittest

from inventory_xrt_extlibs import inventory
from xrt_declaration_probe import declaration_probe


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

    def test_api_marker(self):
        with self.assertRaisesRegex(ValueError, "unexpected API marker"):
            self.probe(SOURCE.replace("XRT_API", "OTHER_API"))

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


if __name__ == "__main__":
    unittest.main()
