"""Mail declaration and staged-package checks without a compiler or upstream checkout."""

import shutil
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xmail_products as mail
from check_xmail_content import check_installed
from inventory_xrt_extlibs import inventory


class MailSurfaceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        raw = (mail.PACKAGE / "vendor/xmail.h").read_text(encoding="utf8")
        # The implementation header also sets platform feature macros and
        # XMAIL_SINGLE_HEADER before its declarations.
        declarations = raw[raw.index("#ifndef XMAIL_SINGLE_HEADER_H"):]
        declarations = declarations.replace("#define XMAIL_SINGLE_HEADER 1", "", 1)
        cls.table = inventory(declarations.split("#if defined(XMAIL_IMPLEMENTATION) && !defined(XMAIL_IMPLEMENTATION_ONCE)")[0])

    def setUp(self):
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.package = Path(temporary.name) / "xmail"
        shutil.copytree(mail.PACKAGE, self.package)

    def mutate(self, file, before, after):
        path = self.package / file
        source = path.read_text(encoding="utf8")
        self.assertIn(before, source)
        path.write_text(source.replace(before, after, 1), encoding="utf8")

    def test_peer_symbols_bind_private_calls_to_vendor_bytes(self):
        source = (self.package / "vendor/xmail.h").read_bytes()
        aliases = mail.mail_peers(source)
        self.assertEqual(len(aliases), 21)
        groups = {}
        for name, count in (("xsmtp", 17), ("xpop3", 16), ("ximap", 20)):
            scoped = mail.mail_peers(source, name)
            self.assertEqual(len(scoped), count)
            self.assertEqual(mail.check_mail_peers(self.package, source, scoped, name), scoped)
            with self.assertRaises(ValueError):
                mail.check_mail_peers(self.package, source, aliases, name)
            groups.update(scoped)
        self.assertEqual(groups, aliases)
        self.assertFalse(set(aliases.values()) & set(mail.mail_peers(source + b" ").values()))
        imports = set(aliases) | {"xrtMailNetConfigValid"}
        self.assertEqual(mail.check_mail_peers(self.package, source, imports), aliases)
        with self.assertRaisesRegex(ValueError, "private XMail dependencies"):
            mail.check_mail_peers(self.package, source, imports - {"__xrtMailTransportOpen"})
        with self.assertRaisesRegex(ValueError, "private XMail dependencies"):
            mail.check_mail_peers(self.package, source, imports | {"__xrtMailOther"})
        with self.assertRaisesRegex(ValueError, "private mail symbol version"):
            mail.check_mail_peers(self.package, source + b" ", imports)

    def test_coverage_counts_upstream_names_once(self):
        mapping, constants, fields, callbacks, inputs = mail.language_mapping(self.table)
        self.assertEqual((len(self.table["functions"]), len(mapping), len(constants)), (89, 89, 74))
        self.assertEqual(constants["XMAIL_PARAM_SECTION_NONE"], (1 << 64) - 1)
        self.assertEqual(len(inputs), 34)
        self.assertEqual(inputs["Attachments[].Data"], "attachmentData")
        self.assertEqual(inputs["To[].Address"], "toAddresses")
        self.assertEqual(inputs["BccCount"], "bccCount")
        self.assertEqual(set(mapping["xrtMailMessageInit"]["members"]), {"Message.create"})
        self.assertEqual((len(fields), sum(map(len, fields.values()))), (12, 89))
        self.assertEqual(set(mapping["xrtMailParamFind"]["members"]), {"Param.find"})
        self.assertEqual(fields["Param"]["charset"], "Charset")
        self.assertEqual(fields["Param"]["language"], "Language")
        self.assertEqual(fields["WriteChunk"]["copy"], "Data,Size")
        self.assertEqual(fields["Builder"]["tail"], "Tail,TailSize")
        self.assertEqual(callbacks["xmailwriteproc"]["retained"], ["Builder.init"])
        self.assertEqual(callbacks["xmailwriteproc"]["synchronous"],
                         ["DotWriter.write", "DotWriter.finish", "Message.composeWrite"])
        self.assertEqual(mapping["xrtMailBuilderBody"]["members"]["Builder.body"], "direct")
        self.assertEqual(fields["Part"]["child"], "Children")
        self.assertEqual(fields["Part"]["mediaParameters"], "ContentType.Parameters")
        self.assertEqual(fields["Tree"]["root"], "Root")
        self.assertEqual(set(mapping["xrtMailTreeFree"]["members"]), {"Tree.close"})
        self.assertEqual(fields["MessageView"]["headerCount"], "HeaderCount")
        self.assertEqual(set(mapping["xrtMailAddressValid"]["members"]), {"addressValid", "addressParts"})
        for kind in ("Header", "Multipart"):
            actual = set(mapping["xrtMail" + kind + "CursorInit"]["members"])
            expected = {kind + "Cursor.open", "MessageView." + kind.lower() + "Cursor"}
            if kind == "Multipart":
                expected.update({"messageMultipartInfo", "MessageView.multipartInfo", "messagePartInfo", "MessageView.partInfo"})
                expected.update({"messagePartBodyInto", "MessageView.partBodyInto"})
            self.assertEqual(actual, expected)
        self.assertEqual(self.table["functions"].keys(), mapping.keys())
        self.assertEqual(set(mapping["xrtMailNetConfigInit"]["members"]), {"netConfigInit"})
        self.assertEqual(set(mapping["xrtMailNetConfigValid"]["members"]), {"netConfigValid"})
        for entry, method in (("MessageBody", "MessageView.bodyWrite"), ("ParamDecode", "ParamCursor.decodeWrite"),
                              ("ParamFind", "Param.findWrite"), ("MultipartMark", "multipartMarkWrite")):
            self.assertIn(method, mapping["xrtMail" + entry + "Write"]["members"])

    def test_header_copy_requires_checked_destination_and_native_size(self):
        mapping, *_ = mail.language_mapping(self.table)
        self.assertIn("messageHeaderValueInto", mapping["xrtMailMessageParse"]["members"])
        self.assertIn("MessageView.headerValueInto", mapping["xrtMailMessageHeader"]["members"])
        self.mutate("include/xlang_xmail_message.h", "field.ValueBytes > capacity", "false")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "offset adapter"):
            mail.language_mapping(self.table)

    def test_part_offsets_are_relative_to_the_whole_message(self):
        self.mutate("include/xlang_xmail_message.h", "xl6MailDescribePart(message->Source, &part)",
                    "xl6MailDescribePart(message->Body, &part)")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "offset adapter"):
            mail.language_mapping(self.table)

    def test_cursor_offsets_follow_the_retained_input(self):
        mapping, *_ = mail.language_mapping(self.table)
        self.assertIn("MultipartCursor.nextInfo", mapping["xrtMailMultipartNext"]["members"])
        self.assertNotIn("MultipartCursor.nextInfo", mapping["xrtMailMultipartCursorInit"]["members"])
        self.mutate("include/xlang_xmail_message.h", "xrtValueGetBytes(owner->Input, &source)",
                    "xrtValueGetBytes(owner->Boundary, &source)")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "offset adapter"):
            mail.language_mapping(self.table)

    def test_cursor_rejects_the_wrong_output_convention(self):
        self.mutate("src/message.xl", "@c_output(1,0) func nextInfo()", "@c_output(1,1) func nextInfo()")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "offset entry"):
            mail.language_mapping(self.table)

    def test_part_body_offset_uses_the_body_not_the_part_header(self):
        self.mutate("include/xlang_xmail_message.h", "part->Body.Data - source.Data", "part->Source.Data - source.Data")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "offset adapter"):
            mail.language_mapping(self.table)

    def test_part_index_is_distinct_from_the_part_limit(self):
        self.mutate("include/xlang_xmail_message.h", "maxParts, NULL, index, output",
                    "index, NULL, maxParts, output")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "offset adapter"):
            mail.language_mapping(self.table)

    def test_part_body_copy_requires_the_checked_body_range(self):
        mapping, *_ = mail.language_mapping(self.table)
        for name in ("xrtMailMultipartCursorInit", "xrtMailMultipartNext"):
            self.assertTrue({"messagePartBodyInto", "MessageView.partBodyInto"} <= mapping[name]["members"].keys())
        self.mutate("include/xlang_xmail_message.h", "part.BodyOffset, part.BodyBytes",
                    "part.SourceOffset, part.BodyBytes")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "offset adapter"):
            mail.language_mapping(self.table)

    def test_part_body_copy_requires_the_output_capacity(self):
        self.mutate("include/xlang_xmail_message.h", "part.BodyBytes > capacity", "false")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "offset adapter"):
            mail.language_mapping(self.table)

    def test_multipart_summary_requires_complete_traversal(self):
        mapping, *_ = mail.language_mapping(self.table)
        for name in ("xrtMailMultipartCursorInit", "xrtMailMultipartNext"):
            self.assertTrue({"messageMultipartInfo", "MessageView.multipartInfo", "messagePartInfo", "MessageView.partInfo"}
                            <= mapping[name]["members"].keys())
        with patch.object(mail, "PACKAGE", self.package):
            self.mutate("include/xlang_xmail_message.h", "bytesInParts += part.Body.Size",
                        "bytesInParts += part.Source.Size")
            with self.assertRaisesRegex(ValueError, "offset adapter"):
                mail.language_mapping(self.table)

    def test_message_positions_share_upstream_operations_and_preserve_input_offsets(self):
        mapping, *_ = mail.language_mapping(self.table)
        self.assertEqual(set(mapping["xrtMailMessageParse"]["members"]),
                         {"MessageView.parse", "messageInfo", "messageHeaderInfo", "messageHeaderValueInto",
                          "messageMultipartInfo", "messagePartInfo", "messagePartBodyInto"})
        self.assertEqual(set(mapping["xrtMailMessageHeader"]["members"]),
                         {"MessageView.header", "messageHeaderInfo", "MessageView.headerInfo",
                          "messageHeaderValueInto", "MessageView.headerValueInto"})
        with patch.object(mail, "PACKAGE", self.package):
            self.mutate("src/message.xl", "c_size ValueOffset", "c_int ValueOffset")
            with self.assertRaisesRegex(ValueError, "offset record"):
                mail.language_mapping(self.table)
            self.mutate("src/message.xl", "c_int ValueOffset", "c_size ValueOffset")
            self.mutate("include/xlang_xmail_message.h", "header.Value.Data - message->Source.Data",
                        "header.Value.Data - message->Body.Data")
            with self.assertRaisesRegex(ValueError, "offset adapter"):
                mail.language_mapping(self.table)

    def test_name_matches_use_counted_text_and_the_base_field(self):
        _, _, fields, _, _ = mail.language_mapping(self.table)
        for owner in ("HeaderCursor", "ParamCursor"):
            self.assertEqual(fields[owner]["nameIs"], "Current.Name")
        self.mutate("include/xlang_xmail_message.h", "owner->Current.Name, expected", "owner->Current.Value, expected")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "HeaderCursor.nameIs"):
            mail.language_mapping(self.table)
        self.mutate("include/xlang_xmail_message.h", "owner->Current.Value, expected", "owner->Current.Name, expected")
        self.mutate("src/message.xl", '"xl6MailParamNameIs" @no_raise @c_const(0) @c_text_view(0)',
                    '"xl6MailParamNameIs" @no_raise @c_const(0)')
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "ParamCursor.nameIs"):
            mail.language_mapping(self.table)

    def test_network_alias_preserves_dial_type(self):
        self.mutate("include/xlang_xmail_net.h", "typedef xnetdialconfig", "typedef int")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "network alias"):
            mail.language_mapping(self.table)

    def test_network_projection_preserves_dial_and_tls_limits(self):
        self.mutate("native/network.c", "cfg.TlsStream = options->TlsStream;", "")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "field projection"):
            mail.language_mapping(self.table)

    def test_network_rejects_lost_context(self):
        self.mutate("native/network.c", "context ? xrtValueObjectGet(context, key) : NULL", "NULL")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "network adapter"):
            mail.language_mapping(self.table)

    def test_network_rejects_missing_lifetime_guard(self):
        self.mutate("native/network.c", "xl6NativeHandleAccessEndV1(&access)", "true")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "borrowing"):
            mail.language_mapping(self.table)

    def test_network_is_not_an_unconditional_dependency(self):
        self.mutate("xlang.package.json", '"native/message.c"', '"native/network.c", "native/message.c"')
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "selected only"):
            mail.language_mapping(self.table)

    def test_network_must_register_runtime_symbols(self):
        self.mutate("xlang.package.json", '"xl6ErrorScopeBegin", ', "")
        with self.assertRaisesRegex(ValueError, "runtime symbols"):
            check_installed(self.package)

    def test_network_config_keeps_both_overloads(self):
        self.mutate("src/network.xl", "TlsClientContext context", "string context")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "network entry"):
            mail.language_mapping(self.table)

    def test_write_needs_mutable_output_span(self):
        self.mutate("src/mail.xl", 'span(1,"void*"', 'span(1,"const void*"')
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "invalid caller buffer"):
            mail.language_mapping(self.table)

    def test_write_retains_failure_length(self):
        self.mutate("include/xlang_xmail.h", "xl6MailRecordWrite(report, ok, *length)", "ok")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "invalid caller buffer"):
            mail.language_mapping(self.table)

    def test_write_does_not_discard_diagnostic(self):
        self.mutate("include/xlang_xmail_message.h", "xl6MailRecordWrite(report, *status", "xrtClearError(); xl6MailRecordWrite(report, *status")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "invalid caller buffer"):
            mail.language_mapping(self.table)

    def test_wrong_call_in_shared_initializer(self):
        self.mutate("native/message.c", "xrtMailHeaderCursorInit(", "xrtMailParamCursorInit(")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "wrong native function"):
            mail.language_mapping(self.table)

    def test_duplicate_getter(self):
        self.mutate("src/message.xl", "func headers()", "func source()")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "duplicate getter"):
            mail.language_mapping(self.table)

    def test_unsigned_section_sentinel(self):
        self.mutate("src/mail.xl", "~c_size(0)", "-1")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "mail constant"):
            mail.language_mapping(self.table)

    def test_unknown_constant(self):
        self.mutate("src/fields.xl", "XMAIL_NEXT_ERROR", "XMAIL_NEXT_BAD")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "mail constant"):
            mail.language_mapping(self.table)

    def test_stale_view_code_rejected(self):
        check_installed(self.package)
        self.mutate("native/message.c", "xrtValueRetain(source)", "source")
        with self.assertRaisesRegex(ValueError, "native/message.c"):
            check_installed(self.package)

    def test_stale_module_dependencies_rejected(self):
        self.mutate("xlang.package.json", '"XRT_MODULE_VALUE",', "")
        with self.assertRaisesRegex(ValueError, "current XRT modules"):
            check_installed(self.package)

    def test_tree_cleanup_needed_beyond_parse_rollback(self):
        self.mutate("native/tree.c", "xrtMailTreeFree(tree);", "")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "missing tree destructor"):
            mail.language_mapping(self.table)

    def test_missing_native_source_rejected(self):
        self.mutate("xlang.package.json", ', "native/tree.c"', "")
        with self.assertRaisesRegex(ValueError, "current cSources"):
            check_installed(self.package)

    def test_stream_callback_lifetime_checked(self):
        self.mutate("src/stream.xl", '@lifetime("callback")', '@lifetime("owned")')
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "callback binding"):
            mail.language_mapping(self.table)

    def test_builder_must_trace_callback(self):
        self.mutate("native/stream.c", ".TraceRaw = traceBuilder", ".TraceRaw = NULL")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "callback adapter"):
            mail.language_mapping(self.table)

    def test_builder_must_drop_callback(self):
        self.mutate("native/stream.c", "owner->Owner.Drop(owner->Owner.reference.Data)", "true")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "callback adapter"):
            mail.language_mapping(self.table)

    def test_wrong_tail_size(self):
        self.mutate("include/xlang_xmail_stream.h", "builder->TailSize", "builder->Written")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "tail getter"):
            mail.language_mapping(self.table)

    def test_missing_and_failed_lookups_not_conflated(self):
        self.mutate("native/message.c", "xrtGetError() ? -1 : 0", "0")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "parameter ownership"):
            mail.language_mapping(self.table)

    def test_param_data_must_outlive_the_owner(self):
        self.mutate("native/message.c", "return xrtValueRetain(owner->Data);", "return owner->Data;")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "data getter"):
            mail.language_mapping(self.table)

    def test_composition_columns_must_match(self):
        self.mutate("src/compose.xl", '0,"Bcc","BccCount"', '0,"Cc","CcCount"')
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "composition declarations"):
            mail.language_mapping(self.table)

    def test_compose_write_requires_output_count(self):
        self.mutate("include/xlang_xmail_compose.h", "&sink, written", "&sink, NULL")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "callback adapter"):
            mail.language_mapping(self.table)

    def test_compose_must_call_native_initializer(self):
        self.mutate("include/xlang_xmail_compose.h", "xrtMailMessageInit(&message)", "message = (xmailmessage){0}")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "composition call"):
            mail.language_mapping(self.table)


if __name__ == "__main__":
    unittest.main()
