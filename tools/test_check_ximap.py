"""Guard IMAP and XMail declarations, ownership and the inline dependency."""

import copy
import json
import shutil
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory

from check_ximap import PACKAGE, language_mapping, session, wire
from check_xmail_products import mail_peers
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


class SessionMapping(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mail = PACKAGE.parent / "xmail"
        cls.locked = (cls.mail / "vendor/xmail.h").read_bytes()
        cls.tables = {"xmail": inventory(cls.locked.decode().split(
            "#if defined(XMAIL_IMPLEMENTATION) && !defined(XMAIL_IMPLEMENTATION_ONCE)")[0])}

    def test_complete_session(self):
        mapping, constants = session.language_mapping(PACKAGE, self.tables)
        body = (PACKAGE / "vendor/ximap.h").read_text(encoding="utf8")
        table = inventory(body.split("#if defined(XIMAP_IMPLEMENTATION) && !defined(XIMAP_IMPLEMENTATION_ONCE)")[0])
        self.assertEqual(set(mapping), set(table["functions"]) - set(wire(table["functions"])))
        self.assertEqual(len(mapping), 65)
        self.assertEqual(mapping["xrtImapClientReceive"]["summary"]["overloads"], 2)
        self.assertEqual(mapping["xrtImapClientNext"]["summary"]["member"], "Client.nextSummary")
        self.assertEqual(mapping["xrtImapClientLastResponse"]["summary"]["member"], "Client.lastSummary")
        self.assertEqual(len(constants), 30)
        self.assertEqual(constants["XIMAP_APPEND_LIMIT_UNKNOWN"], (1 << 64) - 1)
        self.assertEqual(mapping["xrtImapClientContinue"]["member"], "Client.continueCommand")
        self.assertEqual(mapping["xrtImapClientOpen"]["overloads"], 4)
        self.assertEqual(mapping["xrtImapClientMessageTree"]["member"], "Client.messageTree")
        manifest = json.loads((PACKAGE / "xlang.package.json").read_bytes())
        self.assertEqual(manifest["artifact"], session.artifact(PACKAGE))

    def test_reject_ownership_cancellation_and_callback_drift(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            for name in session.FILES:
                (root / name).parent.mkdir(exist_ok=True)
                shutil.copyfile(PACKAGE / name, root / name)
            for name, old, new in (
                    ("native/session.c", ".TraceRaw = traceClient", ".TraceRaw = NULL"),
                    ("native/session.c", "attempt.Cancel = access.raw", "attempt.Cancel = NULL"),
                    ("include/xlang_ximap_session.h", "size != options->Size", "false"),
                    ("include/xlang_ximap_session.h", "xl6ImapRange(event->Source.Data", "xl6ImapRange(NULL"),
                    ("include/xlang_ximap_session.h", "output->LiteralSize = event->Literal.Size;",
                     "output->LiteralSize = event->Source.Size;"),
                    ("include/xlang_ximap_session.h", "xl6ImapSummarize(&event, status, output);",
                     "xl6ImapSummarize(&event, XMAIL_NEXT_ITEM, output);"),
                    ("src/session.xl", "func receiveSummary(int64 timeout, CancellationToken cancel)",
                     "func receiveSummary(int64 timeout)"),
                    ("src/session.xl", '@c_output_view(4,"bytes")', '@c_output_view(4,"string")'),
                    ("src/session.xl", "@c_array_span_field(", "@c_array_field("),
                    ("native/session.c", "cfg->Net.TlsTimeout =", "cfg->Net.WriteChunk ="),
                    ("src/session.xl", "@factory(7,0,_destroy)", "@factory(7,0,_dropTree)"),
                    ("src/session.xl", "CancellationToken cancel", "string cancel"),
                    ("src/session.xl", "@factory(7,0,_dropTree)", "@factory(7,0,_destroy)"),
                    ("src/session.xl", "@c_sync_callback(", "@c_owned_callback("),
                    ("include/xlang_ximap_session.h", "if (ok) xl6MailTreeFree(tree);", "xrtFree(tree);"),
                    ("include/xlang_ximap_session.h", "xl6ImapOpenTls xl6ImapOpen", "xl6ImapOpenTls xl6ImapSend"),
                    ("include/xlang_ximap_session.h", "xrtImapClientNoop(", "xrtImapClientLogout("),
                    ("include/xlang_ximap_session.h", 'XRT_STR_LITERAL("")', 'XRT_STR_LITERAL("x")')):
                with self.subTest(old=old):
                    text = (PACKAGE / name).read_text(encoding="utf8")
                    self.assertIn(old, text)
                    (root / name).write_text(text.replace(old, new, 1), encoding="utf8")
                    with self.assertRaises(ValueError):
                        session.language_mapping(root, self.tables)
                    shutil.copyfile(PACKAGE / name, root / name)

    def test_reject_extra_and_unversioned_dependencies(self):
        peers = set(mail_peers(self.locked, "ximap").values()) | session.MAIL_FUNCTIONS
        functions = ["xrtImap" + row[0] for row in session.methods()]
        exports = functions + ["__xrtImap" + str(i) for i in range(53)]

        def provider(symbols, imports, names):
            return session.provider(self.mail, self.locked, symbols, imports, names, functions)

        _, dependencies, info = provider(peers, session.RESIDENT, exports)
        self.assertEqual(dependencies["linkDependencies"]["xmail"], sorted(peers))
        self.assertEqual(len(info["internal"]), 53)
        for altered in (peers | {"__xrtMailTransportOpen"}, peers - {"xrtMailTreeParse"},
                        peers | {mail_peers(self.locked)["__xrtMailAuthEncode"]},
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
        with TemporaryDirectory() as directory:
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
