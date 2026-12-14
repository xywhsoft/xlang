import unittest

from check_xhttp_server_surface import (
    ADAPTERS, BINDINGS, INTERNAL, LIMITED, MAPPED, PRODUCT, field_name, language_functions, probe,
)
from inventory_xrt_extlibs import inventory


class ServiceSurfaceTests(unittest.TestCase):
    def setUp(self):
        self.sources = {name: (BINDINGS / PRODUCT / name).read_text(encoding="utf-8") for name in ADAPTERS}
        self.names = dict.fromkeys("xrtHttp" + key for key in [*MAPPED, *LIMITED, *INTERNAL, "ConnInform"])

    def test_internal_and_partial(self):
        self.sources["native/server.c"] += '\n// xrtHttpConnInform()\n/* xrtHttpConnInform */\n"xrtHttpConnInform"'
        rows = language_functions(self.names, self.sources)
        self.assertEqual(rows["xrtHttpConnInform"]["status"], "unmapped")
        self.assertEqual(rows["xrtHttpConnRespond"]["status"], "internal")
        self.assertEqual(rows["xrtHttpServerRouterStartTls"]["status"], "limited")
        self.assertEqual(rows["xrtHttpServerRef"]["members"], ["HttpServer.retain"])

    def test_unreviewed_reference(self):
        self.sources["native/server.c"] += "\nxrtHttpConnInform(connection, reply);"
        with self.assertRaisesRegex(ValueError, "xrtHttpConnInform"):
            language_functions(self.names, self.sources)

    def test_missing_method(self):
        self.sources["src/server.xl"] = self.sources["src/server.xl"].replace("func localPort(", "func other(")
        with self.assertRaisesRegex(ValueError, "HttpServer.localPort"):
            language_functions(self.names, self.sources)

    def test_probe_keeps_pointer_depth_and_offsets(self):
        data = inventory("""typedef struct item item;
typedef int (*receive)(const item**, int);
typedef struct record {
    void (*Done)(const item*);
    int Keys[3];
} record;
typedef enum state { BEFORE = -1, AFTER } state;
XHTTP_SERVER_API int request (const item** value);
""")
        source = probe(data, {"BEFORE": -1})
        self.assertIn("extern int expected_request (const item** value);", source)
        self.assertIn("(*expected_receive)(const item**, int)", source)
        self.assertIn("offsetof(expected_record, Done)", source)
        self.assertIn("__typeof__(((expected_record*)0)->Keys)", source)
        self.assertIn("SAME((long long)BEFORE, -1)", source)
        self.assertIn("expected_AFTER", source)
        self.assertEqual(field_name("const int* Numbers[LEN]"), "Numbers")

    def test_ambiguous_declaration(self):
        data = inventory("XHTTP_SERVER_API int duplicate(void);\nXHTTP_SERVER_API void duplicate(int);")
        with self.assertRaises(ValueError):
            probe(data, {})


if __name__ == "__main__":
    unittest.main()
