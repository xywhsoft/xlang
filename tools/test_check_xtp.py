"""Check codec, reader, session and transport mappings independently of the provider build."""

import re
import unittest

from check_xtp import INLINE, MAPPING, PACKAGE, check_tls_group, language_mapping, probe
from check_xjwt import sha256
from inventory_xrt_extlibs import inventory


class CodecMapping(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = (PACKAGE / "src/codec.xl").read_text(encoding="utf8")
        cls.source += "\n" + (PACKAGE / "src/reader.xl").read_text(encoding="utf8")
        cls.source += "\n" + (PACKAGE / "src/session.xl").read_text(encoding="utf8")
        header = (PACKAGE / "vendor/xtp.h").read_text(encoding="utf8")
        cls.table = inventory(header[header.index("#ifndef XTP_TYPES_H"):
                                     header.index("#ifndef XTP_H\n")])

    def test_baseline(self):
        mapping, constants = language_mapping(self.table, self.source)
        self.assertEqual(mapping.keys(), MAPPING.keys() | INLINE.keys())
        self.assertEqual((len(self.table["functions"]), len(self.table["inline"])), (42, 10))
        self.assertEqual((len(MAPPING), len(INLINE), len(constants)), (42, 6, 72))
        self.assertEqual(constants["XTP_E_LIMIT"], -2)
        self.assertEqual(constants["XTP_WIRE_VERSION"], 3)

    def test_tls_group_is_demand_driven(self):
        adapter = PACKAGE / "native/tls.c"
        item = {"path": str(adapter), "sha256": sha256(adapter)}
        other = {"path": "other/native/tls.c", "sha256": item["sha256"]}
        check_tls_group({"files": [item, other]}, True)
        check_tls_group({"files": [other]}, False)
        for entries, needed in (([other], True), ([item, item], True), ([item], False),
                                ([dict(item, sha256="stale")], True)):
            with self.subTest(entries=entries, needed=needed), self.assertRaises(ValueError):
                check_tls_group({"files": entries}, needed)

    def test_missing_or_duplicate_members(self):
        for row in self.source.splitlines():
            if row.strip().startswith(("export const ", "static extern ", "extern ")):
                for modified in ("", row + "\n" + row):
                    with self.subTest(row=row, duplicate=bool(modified)), self.assertRaises(ValueError):
                        language_mapping(self.table, self.source.replace(row, modified, 1))

    def test_unexpected_types_and_owners(self):
        for original, replacement in [("c_int XTP_OK", "c_uint XTP_OK"),
                                      ("c_uint XTP_REQUEST", "c_int XTP_REQUEST"),
                                      ("export class Delivery", "export class Codec"),
                                      ('extern "xl6XtpDecode"', 'extern "xtpDecode"'),
                                      ('extern "xtpReject"', 'extern "xtpBusy"'),
                                      ("import xws", "import xtp")]:
            with self.subTest(original=original), self.assertRaises(ValueError):
                language_mapping(self.table, self.source.replace(original, replacement))

    def test_visitor_contract(self):
        mapping, _ = language_mapping(self.table, self.source)
        self.assertIn("func next()", mapping["xtpParamNext"]["language"][0])
        self.assertEqual(len(mapping["xtpDecode"]["language"]), 5)
        for old, new in (('@lifetime("callback")', '@lifetime("owned")'),
                         ("@c_sync_callback(2,", "@c_sync_callback(0,"),
                         ("@c_sync_callback(0,", "@c_sync_callback(1,"),
                         ("Buffer input, FrameVisitor", "bytes input, FrameVisitor"),
                         ("xl6XtpViewAt", "xl6XtpViewFind")):
            with self.subTest(change=old), self.assertRaises(ValueError):
                language_mapping(self.table, self.source.replace(old, new))

    def test_reader_ownership_and_progress(self):
        mapping, _ = language_mapping(self.table, self.source)
        self.assertEqual(len(mapping["xtpReaderInput"]["language"]), 4)
        for old, new in (('class ReaderView', 'class ReaderControl'),
                         ('@policy("xl6XtpReaderPolicy")', ""),
                         ('FrameView) as c_uint', 'FrameView) as c_int'),
                         ('@c_owned_callback(2,-1,', '@c_owned_callback(1,-1,'),
                         ('@c_pack_callback_group(1,"Data",2)', ''),
                         ('@factory(3,0,_dropReader)', '@factory(3,1,_dropReader)'),
                         ('"xl6XtpReaderRollback"', '"xtpReaderDestroy"'),
                         ('@c_outputs(-1,7)', '@c_outputs(-1,6)'),
                         ('Buffer input, bool recordEnd', 'bytes input, bool recordEnd'),
                         ('xl6XtpReaderProgress', 'xl6XtpReaderInfo')):
            with self.subTest(change=old), self.assertRaises(ValueError):
                language_mapping(self.table, self.source.replace(old, new))

    def test_session_handlers(self):
        for old, new in (("xtpsession*", "xtpsession**"), ("@factory(3,0,_dropSession)", ""),
                         ("func(SessionView,MessageView) as Decision", "func(SessionView,MessageView) as c_int"),
                         ('@c_pack_field(1,"OnComplete",2,', '@c_pack_field(1,"OnComplete",3,'),
                         ('@c_owned_callback(3,-1,', '@c_owned_callback(2,-1,'),
                         ('@c_sync_callback(1,-1,-4,', '@c_sync_callback(1,-1,0,'),
                         ('@c_null(4,"const xtpwritebudget*")', ''), ('@c_output_view(4,"bytes")', ''),
                         ('@c_array_field(2,"Options",3,', '@c_array_field(2,"Options",0,')):
            with self.subTest(change=old), self.assertRaises(ValueError):
                language_mapping(self.table, self.source.replace(old, new))

    def test_session_parameters(self):
        mapping, _ = language_mapping(self.table, self.source)
        self.assertEqual(len(mapping["xtpSubmit"]["language"]), 6)
        self.assertEqual(len(mapping["xtpReply"]["language"]), 6)
        self.assertEqual(len(mapping["xtpParams"]["language"]), 3)
        for member, old, new in [
            ("SessionSubmitTable", '"Value.Data","Value.Size",1', '"Value.Data","Value.Size",0'),
            ("SessionSubmitArray", "@c_outputs(-1,8)", "@c_outputs(-1,6)"),
            ("SessionViewSubmitTable", "int limit=-1", "int limit=0"),
            ("SessionViewReplyTable", '"Key.Data","Key.Size",0', '"Key.Data","Key.Size",1'),
            ("SessionReplyArray", "@c_array_group(5,4,1", "@c_array_group(5,3,1"),
            ("MessageAt", "@c_outputs(-1,2)", "@c_outputs(-1,1)"),
            ("MessageFind", "@c_bytes_view(0)", ""),
            ("CompletionParams", "@c_sync_callback(0,-1,", "@c_sync_callback(0,1,"),
            ("CompletionSlice", "@c_output(2,1)", "@c_output(2,0)"),
        ]:
            line = next(row for row in self.source.splitlines() if f'"xl6Xtp{member}"' in row)
            self.assertIn(old, line)
            with self.subTest(member=member), self.assertRaises(ValueError):
                language_mapping(self.table, self.source.replace(line, line.replace(old, new)))

    def test_batch_parameter_layout(self):
        mapping, _ = language_mapping(self.table, self.source)
        self.assertEqual(len(mapping["xtpEncodeSize"]["language"]), 5)
        self.assertEqual(len(mapping["xtpEncode"]["language"]), 5)
        self.assertEqual(len(mapping["xtpSubmitBatch"]["language"]), 4)
        for member, old, new in [
            ("ParamRange", "c_size Offset", "c_uint Offset"),
            ("EncodeBatch", '"Header",0', '"Header",1'),
            ("EncodeBatchParams", '"Packet.Name.Data"', '"Packet.Body.Data"'),
            ("EncodeSizeBatchParams", 'int valueCount', 'c_uint valueCount'),
            ("EncodeSizeBatch", '@c_outputs(-1,3)', '@c_outputs(-1,4)'),
            ("SessionBatchParams", '"Item.Options",3', '"Item.Options",4'),
            ("SessionViewBatchParams", '"Params",4', '"Params",3'),
            ("SessionBatchParams", '@c_array_group(6,9,2', '@c_array_group(6,9,1'),
            ("SessionViewBatchParams", '"Value.Data","Value.Size",1', '"Value.Data","Value.Size",0'),
        ]:
            start = self.source.index('"' + ('XL6Xtp' if member == "ParamRange" else "xl6Xtp") + member + '"')
            original = self.source[start:self.source.index("\nend", start)].split("\n    extern ")[0]
            self.assertIn(old, original)
            changed = original.replace(old, new, 1)
            with self.subTest(member=member, old=old), self.assertRaises(ValueError):
                language_mapping(self.table, self.source.replace(original, changed, 1))

    def test_array_layout_and_output_slots(self):
        mapping, _ = language_mapping(self.table, self.source)
        for write in (False, True):
            name = "xtpEncode" if write else "xtpEncodeSize"
            native, logical = (6, 5) if write else (4, 4)
            for count, line in enumerate(mapping[name]["language"][:3]):
                with self.subTest(line=line):
                    self.assertIn(f"@c_outputs(-1,{native + (2 if count else 0)})", line)
                    self.assertEqual(line.count("@c_array_span_field("), count)
                    self.assertEqual(line.count("@c_bytes_view("), 2)
                    if not count:
                        continue
                    self.assertIn(f'@c_array_group({native},{logical},{count},"size_t",{logical + count})', line)
                    self.assertIn("int limit=-1", line)
                    if count == 1:
                        self.assertIn(f'@c_array_record({native},"xbytesview")', line)
                        self.assertIn('"Data","Size",0,"const uint8_t*","size_t"', line)
                    else:
                        self.assertIn(f'@c_array_record({native},"xtpfield")', line)
                        self.assertIn('"Key.Data","Key.Size",0,"const char*","size_t"', line)
                        self.assertIn('"Value.Data","Value.Size",1,"const uint8_t*","size_t"', line)

    def test_record_members(self):
        types = {"size_t": "c_size", "uint64_t": "uint64", "bool": "bool", "int32_t": "c_int", "xtpaction": "c_uint",
                 "xtpresult": "c_int", "uint32_t": "c_uint", "xtpinputmode": "c_uint"}
        for name in ("xtpcodecconfig", "xtpdecision", "xtpdeliveryconfig", "xtpreaderinfo", "xtpreadprogress",
                     "xtplane", "xtpfault", "xtpinfo", "xtpwritebudget", "xtpwriteprogress"):
            members = []
            for field in self.table["records"][name][0]["fieldDeclarations"]:
                kind, names = field.split(maxsplit=1)
                members.extend(types[kind] + " " + key.strip() for key in names.split(","))
            body = re.search(r'export extern "' + name + r'" struct [^\n]+\n(.+?)\nend', self.source, re.S)
            self.assertEqual([line.strip() for line in body[1].splitlines()], members)

    def test_transport_contract(self):
        mapping, _ = language_mapping(self.table, self.source)
        self.assertEqual(len(mapping["xtpWsData"]["language"]), 4)
        self.assertEqual(len(mapping["xtpTcpWrite"]["language"]), 3)
        self.assertEqual(len(mapping["xtpTlsWrite"]["language"]), 3)
        self.assertEqual(len(mapping["xtpXrudpWrite"]["language"]), 3)
        for old, new in (('import "xrudp" as rudp', 'import "xws" as rudp'),
                         ('@c_output(1,1) func tlsPolicyInit', '@c_output(1) func tlsPolicyInit'),
                         ("ws.ConnectionView connection", "ws.Connection connection"),
                         ("OutputInfo info, bytes data", "OutputInfo info, Buffer data"),
                         ("WsInput cursor, c_uchar opcode", "WsInput cursor, c_uint opcode"),
                         ('@c_outputs(-1,7) func wsDataRange', '@c_outputs(-1,6) func wsDataRange'),
                         ('@c_outputs(-1,3,4) func wsEnd', '@c_outputs(-1,4,3) func wsEnd'),
                         ("TcpStream transport", "TlsStream transport"),
                         ("TlsStream transport", "TcpStream transport"),
                         ("xl6XtpWriteTls", "xl6XtpWriteTcp"),
                         ('@c_ref(2) @c_outputs(-1,5) func drainTls', '@c_ref(1) @c_outputs(-1,5) func drainTls'),
                         ('@c_ref(2) @c_outputs(-1,5) func drainTcp', '@c_ref(1) @c_outputs(-1,5) func drainTcp'),
                         ('@c_null(3,"const xtpwritebudget*")', '@c_null(2,"const xtpwritebudget*")'),
                         ("rudp.Session transport", "Session transport"),
                         ("Accepted accepted", "c_size accepted"),
                         ('@c_ref(4) @c_outputs(-1,7)', '@c_ref(3) @c_outputs(-1,7)')):
            self.assertIn(old, self.source)
            with self.subTest(old=old), self.assertRaises(ValueError):
                language_mapping(self.table, self.source.replace(old, new))

    def test_probe(self):
        _, constants = language_mapping(self.table, self.source)
        source = probe(self.table, constants)
        for fn in self.table["functions"].keys() | self.table["inline"].keys():
            self.assertIn(f"TYPE(__typeof__(&{fn}), __typeof__(&expected_{fn}));", source)
        for key, value in constants.items():
            self.assertIn(f"SAME((long long){key}, {value});", source)


if __name__ == "__main__":
    unittest.main()
