"""Guard SMTP and XMail declarations, ownership and the inline dependency."""

import copy
import unittest

from check_xsmtp import PACKAGE, language_mapping
from inventory_xrt_extlibs import inventory


class SmtpMapping(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = (PACKAGE / "src/wire.xl").read_text(encoding="utf8")
        cls.header = (PACKAGE / "include/xlang_xsmtp.h").read_text(encoding="utf8")
        body = (PACKAGE / "vendor/xsmtp.h").read_text(encoding="utf8")
        cls.table = inventory(body.split("#if defined(XSMTP_IMPLEMENTATION) && !defined(XSMTP_IMPLEMENTATION_ONCE)")[0])

    def test_wire_scope(self):
        mapping, constants = language_mapping(self.source, self.header, self.table)
        self.assertEqual(len(mapping), 9)
        self.assertEqual(sum(len(item["overloads"]) for item in mapping.values()), 20)
        self.assertEqual(sum(sig["direct"] for item in mapping.values() for sig in item["overloads"]), 2)
        self.assertIn("xrtSmtpCommandWrite", mapping)
        self.assertEqual(len(constants), 16)

    def test_reject_source_drift(self):
        for old, new in (("import xmail", ""), ("as ReplyLine", "as ReplyParser"), ("Buffer line", "string line"),
                         ("@c_output(2,1)", "@c_output(2,0)"), ("@c_span(0,", "@c_span(1,"),
                         ('"xrt",0,utf8', '"free",0,utf8'), ("@c_output_bytes", "@c_output_text"),
                         ("xrtSmtpCapability", "xrtSmtpPathValid"), ("XSMTP_CAP_SIZE", "XSMTP_CAP_DSN"),
                         ("@c_ref(0)", "@c_ref(1)"), ("uint64 XSMTP_CAP_DSN", "c_uint XSMTP_CAP_DSN")):
            with self.subTest(old=old):
                self.assertIn(old, self.source)
                with self.assertRaises(ValueError):
                    language_mapping(self.source.replace(old, new, 1), self.header, self.table)

    def test_reject_lost_write_size(self):
        broken = self.header.replace("xl6MailRecordWrite(report, ok, *length)", "ok", 1)
        with self.assertRaisesRegex(ValueError, "write report"):
            language_mapping(self.source, broken, self.table)

    def test_reject_wrong_function(self):
        for suffix in ("PathValid", "ReplyLineParse", "ReplyParserInit", "ReplyRead",
                       "CapabilityParse", "CapabilityAdd", "Command"):
            with self.subTest(suffix=suffix), self.assertRaises(ValueError):
                language_mapping(self.source, self.header.replace("xrtSmtp" + suffix, "xrtOther"), self.table)

    def test_reject_missing_declaration(self):
        table = copy.deepcopy(self.table)
        del table["functions"]["xrtSmtpReplyRead"]
        with self.assertRaises(ValueError):
            language_mapping(self.source, self.header, table)


if __name__ == "__main__":
    unittest.main()
