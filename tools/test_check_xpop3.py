"""Guard POP3 and XMail declarations, ownership and the inline dependency."""

import copy
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from check_xmail_wire import MAIL, dependency_headers
from check_xpop3 import PACKAGE, language_mapping
from inventory_xrt_extlibs import inventory
from stage_xrt_native import header_contract_sha256


class Pop3Mapping(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = (PACKAGE / "src/wire.xl").read_text(encoding="utf8")
        cls.header = (PACKAGE / "include/xlang_xpop3.h").read_text(encoding="utf8")
        body = (PACKAGE / "vendor/xpop3.h").read_text(encoding="utf8")
        cls.table = inventory(body.split("#if defined(XPOP3_IMPLEMENTATION) && !defined(XPOP3_IMPLEMENTATION_ONCE)")[0])
        cls.mail = (MAIL / "vendor/xmail.h").read_bytes()

    def test_wire_scope(self):
        mapping, constants = language_mapping(self.source, self.header, self.table)
        self.assertEqual(len(mapping), 9)
        self.assertEqual(sum(len(item["overloads"]) for item in mapping.values()), 21)
        self.assertEqual(sum(item["direct"] for item in mapping.values()), 2)
        self.assertIn("xrtPop3CommandWrite", mapping)
        self.assertEqual(len(constants), 16)

    def test_reject_source_drift(self):
        for old, new in (("import xmail", ""), ("as Stat", "as ListView"), ("Buffer line", "string line"),
                         ("@c_output(2,1)", "@c_output(2,0)"), ("@c_span(0,", "@c_span(1,"),
                         ('"xrt",0,utf8', '"free",0,utf8'), ("@c_output_bytes", "@c_output_text"),
                         ("xrtPop3Capability", "xrtPop3SaslMechanism"), ("XPOP3_CAP_UIDL", "XPOP3_CAP_TOP")):
            with self.subTest(old=old):
                self.assertIn(old, self.source)
                with self.assertRaises(ValueError):
                    language_mapping(self.source.replace(old, new, 1), self.header, self.table)

    def test_reject_lost_write_size(self):
        broken = self.header.replace("xl6MailRecordWrite(report, ok, *length)", "ok", 1)
        with self.assertRaisesRegex(ValueError, "write report"):
            language_mapping(self.source, broken, self.table)

    def test_reject_wrong_function(self):
        for suffix in ("ReplyParse", "StatParse", "ListParse", "UidlParse", "CapabilityParse", "Command"):
            with self.subTest(suffix=suffix), self.assertRaises(ValueError):
                language_mapping(self.source, self.header.replace("xrtPop3" + suffix, "xrtOther"), self.table)

    def test_reject_missing_declaration(self):
        table = copy.deepcopy(self.table)
        del table["functions"]["xrtPop3StatParse"]
        with self.assertRaises(ValueError):
            language_mapping(self.source, self.header, table)

    def test_dependency_bytes_and_identity(self):
        mail = dependency_headers(MAIL, self.mail)
        original = header_contract_sha256("producer", {"xmail": mail})
        for key in mail["files"]:
            changed = copy.deepcopy(mail)
            changed["files"][key] = "stale"
            self.assertNotEqual(original, header_contract_sha256("producer", {"xmail": changed}))
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name in [*mail["files"], "xlang.package.json"]:
                (root / name).parent.mkdir(parents=True, exist_ok=True)
                (root / name).write_bytes((MAIL / name).read_bytes())
            self.assertEqual(mail, dependency_headers(root, self.mail))
            for name in ("include/xlang_xmail_detail.h", "vendor/xmail.h"):
                path = root / name
                path.write_bytes(path.read_bytes() + b"\n")
                with self.assertRaises(ValueError):
                    dependency_headers(root, self.mail)
                path.write_bytes((MAIL / name).read_bytes())


if __name__ == "__main__":
    unittest.main()
