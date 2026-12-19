"""Guard IMAP and XMail declarations, ownership and the inline dependency."""

import copy
import unittest

from check_ximap import PACKAGE, language_mapping
from inventory_xrt_extlibs import inventory


class ImapMapping(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = (PACKAGE / "src/wire.xl").read_text(encoding="utf8")
        cls.header = (PACKAGE / "include/xlang_ximap.h").read_text(encoding="utf8")
        body = (PACKAGE / "vendor/ximap.h").read_text(encoding="utf8")
        cls.table = inventory(body.split("#if defined(XIMAP_IMPLEMENTATION) && !defined(XIMAP_IMPLEMENTATION_ONCE)")[0])

    def test_wire_scope(self):
        mapping, constants = language_mapping(self.source, self.header, self.table)
        self.assertEqual(len(mapping), 36)
        self.assertEqual(sum(len(item["overloads"]) for item in mapping.values()), 101)
        self.assertEqual(sum(sig["direct"] for item in mapping.values() for sig in item["overloads"]), 3)
        self.assertIn("xrtImapStringWrite", mapping)
        self.assertIn("xrtImapQuoteWrite", mapping)
        self.assertIn("xrtImapCommandWrite", mapping)
        self.assertEqual(len(constants), 54)

    def test_reject_source_drift(self):
        for old, new in (("import xmail", ""), ("BodyCursor state", "DataCursor state"),
                         ("DataView state", "ListView state"), ("FetchItem)", "DataView)"),
                         ("c_int XIMAP_DATA_ATOM", "c_uint XIMAP_DATA_ATOM"),
                         ("as ResponseView", "as LiteralView"), ("Buffer text", "string text"),
                         ("@c_output(2,1)", "@c_output(2,0)"), ("@c_span(0,", "@c_span(1,"),
                         ('"xrt",0,utf8', '"free",0,utf8'), ("@c_output_bytes", "@c_output_text"),
                         ("xrtImapCapability", "xrtImapAtomValid"), ("XIMAP_CAP_IDLE", "XIMAP_CAP_MOVE"),
                         ("@c_ref(0)", "@c_ref(1)"), ("uint64 XIMAP_CAP_MOVE", "c_uint XIMAP_CAP_MOVE")):
            with self.subTest(old=old):
                self.assertIn(old, self.source)
                with self.assertRaises(ValueError):
                    language_mapping(self.source.replace(old, new, 1), self.header, self.table)

    def test_reject_lost_write_size(self):
        broken = self.header.replace("xl6MailRecordWrite(report, ok, *length)", "ok", 1)
        with self.assertRaisesRegex(ValueError, "write report"):
            language_mapping(self.source, broken, self.table)

    def test_reject_wrong_function(self):
        mapping, _ = language_mapping(self.source, self.header, self.table)
        for name in mapping:
            suffix = name.removeprefix("xrtImap")
            with self.subTest(suffix=suffix), self.assertRaises(ValueError):
                language_mapping(self.source, self.header.replace("xrtImap" + suffix, "xrtOther"), self.table)

    def test_reject_missing_declaration(self):
        table = copy.deepcopy(self.table)
        del table["functions"]["xrtImapAtomNext"]
        with self.assertRaises(ValueError):
            language_mapping(self.source, self.header, table)


if __name__ == "__main__":
    unittest.main()
