import hashlib
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from inventory_xrt_extlibs import collect, inventory


class DeclarationInventoryTests(unittest.TestCase):
    def test_conditional_signatures_and_duplicates(self):
        text = """/* XRT_API void ignored(void); */
#if defined(ONE)
XRT_API bool open(const c* arg);
#else
XRT_API bool open(c* arg);
#endif
XRT_API bool open(c* arg);
static inline void helper(void) { struct thing value = {0}; }
"""
        result = inventory(text)
        self.assertEqual(list(result["functions"]), ["open"])
        variants = result["functions"]["open"]
        self.assertEqual([v["line"] for v in variants], [3, 5, 7])
        self.assertEqual([v["guards"] for v in variants],
                         [("if defined(ONE)",), ("if defined(ONE) / else",), ()])
        self.assertIn("const c*", variants[0]["declaration"])
        self.assertNotIn("const", variants[1]["declaration"])
        self.assertEqual(list(result["inline"]), ["helper"])
        self.assertFalse(result["aliases"])

    def test_nested_record_enumerator_and_callback(self):
        text = """typedef struct opaque opaque;
typedef bool (*permit)(const opaque*, size_t);
typedef struct events {
    union { int code; opaque* object; } value;
    void (*done)(const opaque*, int);
    permit check;
} events;
enum { A = FLAGS(1, 2), B, C = ',', };
#define LABEL "https://example.test/;"
#define LIMIT \\
    (1u << 2)
"""
        result = inventory(text)
        self.assertEqual(list(result["aliases"]), ["opaque"])
        self.assertEqual(list(result["callbacks"]), ["permit"])
        self.assertEqual(result["callbackFields"]["events.done"][0]["line"], 5)
        self.assertEqual(len(result["records"]["events"][0]["fieldDeclarations"]), 3)
        self.assertEqual(list(result["enumerators"]), ["A", "B", "C"])
        self.assertIn("https://example.test/;", result["macros"]["LABEL"][0]["declaration"])
        self.assertIn("1u << 2", result["macros"]["LIMIT"][0]["declaration"])

    def test_invalid_input(self):
        for source in ["#endif", "#if 1\n", "XRT_API void f(void)", "XRT_API void f(;",
                       "XRT_API void f(void)\nXRT_API void g(void);"]:
            with self.subTest(source=source), self.assertRaises(ValueError):
                inventory(source)

    def test_digest_and_header_pin(self):
        data = b"XRT_API void ping(void);\n"
        header = {"path": "ping.h", "sha256": hashlib.sha256(data).hexdigest()}
        baseline = {"revision": "abc", "products": {"ping": {"declarationHeader": header}}}
        with tempfile.TemporaryDirectory() as directory, patch("inventory_xrt_extlibs.read_blobs") as read:
            path = Path(directory)
            read.return_value = {"ping.h": data}
            summary = collect(path, baseline, path)
            saved = (path / "ping.json").read_bytes()
            self.assertEqual(summary["products"]["ping"]["inventorySha256"], hashlib.sha256(saved).hexdigest())
            self.assertIn("ping", json.loads(saved)["functions"])
            read.return_value = {"ping.h": b"XRT_API void ping(int);\n"}
            with self.assertRaisesRegex(ValueError, "differs from baseline"):
                collect(path, baseline)


if __name__ == "__main__":
    unittest.main()
