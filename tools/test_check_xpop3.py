"""Guard POP3 and XMail declarations, ownership and the inline dependency."""

import copy
import json
import shutil
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from check_xmail_products import mail_peers
from check_xmail_wire import MAIL, dependency_headers
from check_xpop3 import PACKAGE, language_mapping, session, wire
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


class SessionMapping(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mail = PACKAGE.parent / "xmail"
        cls.locked = (cls.mail / "vendor/xmail.h").read_bytes()
        cls.tables = {"xmail": inventory(cls.locked.decode().split(
            "#if defined(XMAIL_IMPLEMENTATION) && !defined(XMAIL_IMPLEMENTATION_ONCE)")[0])}

    def test_complete_session(self):
        mapping, constants = session.language_mapping(PACKAGE, self.tables)
        body = (PACKAGE / "vendor/xpop3.h").read_text(encoding="utf8")
        table = inventory(body.split("#if defined(XPOP3_IMPLEMENTATION) && !defined(XPOP3_IMPLEMENTATION_ONCE)")[0])
        self.assertEqual(set(mapping), set(table["functions"]) - set(wire(table["functions"])))
        self.assertEqual(len(constants), 11)
        self.assertEqual(mapping["xrtPop3ClientOpen"]["overloads"], 4)
        self.assertEqual(mapping["xrtPop3ClientRetrTree"]["member"], "Client.retrTree")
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
                    ("native/session.c", "memcpy(copy->Source", "memcpy(reply->Source.Data"),
                    ("native/session.c", "cfg->Net.TlsTimeout =", "cfg->Net.WriteChunk ="),
                    ("src/session.xl", "@factory(7,0,_destroy)", "@factory(7,0,_dropReply)"),
                    ("src/session.xl", "CancellationToken cancel", "string cancel"),
                    ("src/session.xl", "@factory(5,0,_dropTree)", "@factory(5,0,_destroy)"),
                    ("src/session.xl", "@c_sync_callback(", "@c_owned_callback("),
                    ("include/xlang_xpop3_session.h", "if (ok) xl6MailTreeFree(tree);", "xrtFree(tree);"),
                    ("include/xlang_xpop3_session.h", "xl6Pop3OpenTls xl6Pop3Open", "xl6Pop3OpenTls xl6Pop3Send"),
                    ("include/xlang_xpop3_session.h", "xrtPop3ClientNoop(", "xrtPop3ClientReset("),
                    ("include/xlang_xpop3_session.h", 'XRT_STR_LITERAL("")', 'XRT_STR_LITERAL("x")')):
                with self.subTest(old=old):
                    text = (PACKAGE / name).read_text(encoding="utf8")
                    self.assertIn(old, text)
                    (root / name).write_text(text.replace(old, new, 1), encoding="utf8")
                    with self.assertRaises(ValueError):
                        session.language_mapping(root, self.tables)
                    shutil.copyfile(PACKAGE / name, root / name)

    def test_reject_extra_and_unversioned_dependencies(self):
        peers = set(mail_peers(self.locked, "xpop3").values()) | session.MAIL_FUNCTIONS
        functions = ["xrtPop3" + row[0] for row in session.methods()]
        exports = functions + ["__xrtPop3" + str(i) for i in range(30)]

        def provider(symbols, imports, names):
            return session.provider(self.mail, self.locked, symbols, imports, names, functions)

        _, dependencies, info = provider(peers, session.RESIDENT, exports)
        self.assertEqual(dependencies["linkDependencies"]["xmail"], sorted(peers))
        self.assertEqual(len(info["internal"]), 30)
        for altered in (peers | {"__xrtMailTransportOpen"}, peers - {"xrtMailTreeParse"},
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
