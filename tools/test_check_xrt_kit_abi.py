import shutil
import subprocess
import unittest

from check_xrt_kit_abi import (
    archive_symbols, consolidate_alias, identities, match_providers, probe_source, select_mqtt,
)
from inventory_xrt_extlibs import inventory


PUBLIC = """typedef struct item item;
struct item;
typedef int (*callback)(item*, int);
struct item {
    unsigned id;
    unsigned flags;
    int (*consume)(const item*, int);
};
enum { READY = 2, DONE };
#define LABEL "ok"
XRT_API int run(item* job, callback done);
XRT_API int run(item* job, callback done);
static inline int running(int code) { return code == READY; }
"""


class InstalledHeaders(unittest.TestCase):
    def test_per_product_names(self):
        result = identities(inventory(PUBLIC))
        self.assertEqual(result["functions"], ["run"])
        self.assertEqual(result["inline"], ["running"])
        self.assertEqual(result["fields"], ["item.consume", "item.flags", "item.id"])
        self.assertEqual(result["callbacks"], ["callback"])
        self.assertEqual(len(result["callbackFields"]), 1)

    @unittest.skipUnless(shutil.which("gcc"), "requires GCC")
    def test_header_drifts_are_rejected(self):
        original = inventory(PUBLIC)
        for before, after in [("", ""), ("int run(", "long run("), ("running(int", "running(long"),
                              ("int (*callback)", "void (*callback)"),
                              ("(*consume)(const", "(*consume)("),
                              ("unsigned id;\n    unsigned flags;", "unsigned flags;\n    unsigned id;"),
                              ("READY = 2", "READY = 4"), ('"ok"', '"on"')]:
            with self.subTest(change=after):
                header = "#define XRT_API\n" + PUBLIC.replace(before, after)
                source = probe_source(original, header)
                proc = subprocess.run(["gcc", "-std=gnu11", "-fsyntax-only", "-Werror", "-x", "c", "-"],
                                      input=source, text=True, capture_output=True, timeout=30)
                if after:
                    self.assertNotEqual(proc.returncode, 0)
                    self.assertIn("static assertion failed", proc.stderr)
                else:
                    self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(original, inventory(PUBLIC))

    def test_conflicting_duplicates(self):
        for suffix in ("XRT_API long run(item* job, callback done);\n", '#define LABEL "off"\n'):
            with self.assertRaisesRegex(ValueError, "conflicting"):
                probe_source(inventory(PUBLIC + suffix), "")

    def test_tag_forwarded_by_another_header(self):
        forward = {"declaration": "struct node;"}
        alias = {"declaration": "typedef struct node node;"}
        self.assertEqual(consolidate_alias("node", [alias, forward]), [alias])
        self.assertEqual(consolidate_alias("node", [forward] * 7), [alias])
        with self.assertRaisesRegex(ValueError, "ambiguous"):
            consolidate_alias("node", [forward, {"declaration": "typedef struct other node;"}])

    def test_source_selection_is_explicit(self):
        key = "XMQTT_FEATURE_XMQTT_CLIENT"
        table = inventory(f"#if defined({key})\n{PUBLIC}#endif\n")
        self.assertEqual(select_mqtt(table, {key}), table)
        self.assertFalse(any(select_mqtt(table, set()).values()))
        unknown = inventory("#if CLIENT\n" + PUBLIC + "#endif\n")
        with self.assertRaisesRegex(ValueError, "unrecognized"):
            select_mqtt(unknown, {key})

    def test_only_external_text_in_archives(self):
        table = "example.a[unit.o]:\nrun T 0 1\nlocal t 0 2\nstate D 0 4\nref U\n"
        self.assertEqual(archive_symbols(table), {"run"})

    def test_symbols_belong_to_a_declared_dependency_in_both_images(self):
        keys = {"base": {"estimate"}, "session": {"estimate", "run"}}
        deps = {"base": [], "session": ["base"]}
        symbols = {"base": {"shared": {"estimate"}, "static": {"estimate"}},
                   "session": {"shared": {"run"}, "static": {"run"}}}
        matches = match_providers(keys, deps, symbols)
        self.assertEqual(matches["session"], {"local": 1, "dependencies": {"estimate": "base"}})
        with self.assertRaisesRegex(ValueError, "session.estimate"):
            match_providers(keys, dict(deps, session=[]), symbols)
        symbols["session"]["static"].add("estimate")
        with self.assertRaisesRegex(ValueError, "session.estimate"):
            match_providers(keys, deps, symbols)
        symbols["session"]["static"].clear()
        with self.assertRaisesRegex(ValueError, "session.run"):
            match_providers(keys, deps, symbols)

    def test_new_callable_macros_need_a_specific_probe(self):
        with self.assertRaisesRegex(ValueError, "unclassified"):
            probe_source(inventory(PUBLIC + "#define SIZEOF(T) sizeof(T)\n"), "")


if __name__ == "__main__":
    unittest.main()
