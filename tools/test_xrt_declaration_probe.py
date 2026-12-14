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
