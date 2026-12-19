"""Guard SMTP and XMail declarations, ownership and the inline dependency."""

import copy
import json
import shutil
import tempfile
import unittest
from pathlib import Path

from check_xmail_products import mail_peers
from check_xsmtp import PACKAGE, language_mapping, session, wire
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


class SessionMapping(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mail = PACKAGE.parent / "xmail"
        cls.locked = (cls.mail / "vendor/xmail.h").read_bytes()
        cls.tables = {"xmail": inventory(cls.locked.decode().split(
            "#if defined(XMAIL_IMPLEMENTATION) && !defined(XMAIL_IMPLEMENTATION_ONCE)")[0])}

    def test_complete_session(self):
        mapping, constants = session.language_mapping(PACKAGE, self.tables)
        body = (PACKAGE / "vendor/xsmtp.h").read_text(encoding="utf8")
        table = inventory(body.split("#if defined(XSMTP_IMPLEMENTATION) && !defined(XSMTP_IMPLEMENTATION_ONCE)")[0])
        self.assertEqual(set(mapping), set(table["functions"]) - set(wire(table["functions"])))
        self.assertEqual(len(constants), 12)
        self.assertEqual(mapping["xrtSmtpClientOpen"]["overloads"], 4)
        self.assertEqual(mapping["xrtSmtpSubmitEnvelope"]["member"], "Submit.envelope")
        manifest = json.loads((PACKAGE / "xlang.package.json").read_bytes())
        self.assertEqual(manifest["artifact"], session.artifact(PACKAGE))

    def test_reject_ownership_cancellation_and_packing_drift(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for name in session.FILES:
                (root / name).parent.mkdir(exist_ok=True)
                shutil.copyfile(PACKAGE / name, root / name)
            for name, old, new in (
                    ("native/session.c", ".TraceRaw = traceClient", ".TraceRaw = NULL"),
                    ("native/session.c", "attempt.Cancel = access.raw", "attempt.Cancel = NULL"),
                    ("native/session.c", "memcpy(copy->Text", "memcpy(reply->Text.Data"),
                    ("native/session.c", "cfg->Net.TlsTimeout =", "cfg->Net.WriteChunk ="),
                    ("src/session.xl", "@factory(8,0,_destroy)", "@factory(8,0,_dropReply)"),
                    ("src/session.xl", "CancellationToken cancel", "string cancel"),
                    ("src/submit.xl", "RecipientCount", "Recipients"),
                    ("include/xlang_xsmtp_session.h", "xl6SmtpOpenTls xl6SmtpOpen", "xl6SmtpOpenTls xl6SmtpSend"),
                    ("include/xlang_xsmtp_session.h", "xrtSmtpClientNoop(", "xrtSmtpClientReset("),
                    ("include/xlang_xsmtp_session.h", 'XRT_STR_LITERAL("")', 'XRT_STR_LITERAL("x")')):
                with self.subTest(old=old):
                    text = (PACKAGE / name).read_text(encoding="utf8")
                    self.assertIn(old, text)
                    (root / name).write_text(text.replace(old, new, 1), encoding="utf8")
                    with self.assertRaises(ValueError):
                        session.language_mapping(root, self.tables)
                    shutil.copyfile(PACKAGE / name, root / name)

    def test_reject_extra_and_unversioned_dependencies(self):
        peers = set(mail_peers(self.locked, "xsmtp").values()) | session.MAIL_FUNCTIONS
        functions = ["xrtSmtp" + row[0] for row in session.methods()]
        exports = functions + ["__xrtSmtp" + str(i) for i in range(24)]

        def provider(symbols, imports, names):
            return session.provider(self.mail, self.locked, symbols, imports, names, functions)

        _, dependencies, info = provider(peers, session.RESIDENT, exports)
        self.assertEqual(dependencies["linkDependencies"]["xmail"], sorted(peers))
        self.assertEqual(len(info["internal"]), 24)
        for altered in (peers | {"__xrtMailTransportOpen"}, peers - {"xrtMailComposeWrite"},
                        peers | {mail_peers(self.locked)["__xrtMailTransportRead"]},
                        peers | {"xl6MailPeer_stale_TransportSend"}):
            with self.assertRaises(ValueError):
                provider(altered, session.RESIDENT, exports)
        with self.assertRaises(ValueError):
            provider(peers, session.RESIDENT + ["xrtUnexpected"], exports)
        with self.assertRaises(ValueError):
            provider(peers, session.RESIDENT, exports[:-1] + ["xrtUnexpected"])

    def test_verify_actual_adapter_selection(self):
        adapter = PACKAGE / "native/session.c"
        proof = {"complete": True, "files": [{"path": str(adapter), "sha256": session.sha256(adapter)}]}
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for case in ("wire_write", "session_config"):
                record = root / case / "source/inputs.json"
                record.parent.mkdir(parents=True)
                record.write_text(json.dumps(proof))
                if case == "session_config":
                    session.check_selection(root, case, True)
                    record.write_text(json.dumps({"complete": True, "files": [{"path": str(adapter), "sha256": ""}]}))
                with self.assertRaises(ValueError):
                    session.check_selection(root, case, True)


if __name__ == "__main__":
    unittest.main()
