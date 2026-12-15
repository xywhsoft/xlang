"""Guard the Rpc binding surface independently of execution or a release tree."""

import json
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xrpc as rpc
from inventory_xrt_extlibs import inventory


class RpcMappingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        body = (rpc.PACKAGE / "vendor/xrpc.h").read_text(encoding="utf8")
        cls.table = inventory(body.split("#if defined(XRPC_IMPLEMENTATION) && !defined(XRPC_IMPLEMENTATION_ONCE)")[0])

    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.package = Path(folder.name) / "xrpc"
        shutil.copytree(rpc.PACKAGE, self.package)
        self.manifest = json.loads((self.package / "xlang.package.json").read_bytes())

    def audit(self):
        with patch.object(rpc, "PACKAGE", self.package):
            return rpc.language_mapping(self.table, self.manifest)

    def reject(self, file, before, after):
        path = self.package / file
        text = path.read_text(encoding="utf8")
        self.assertIn(before, text)
        path.write_text(text.replace(before, after, 1), encoding="utf8")
        with self.assertRaises(ValueError):
            self.audit()

    def test_profile(self):
        mapping, constants, fields = self.audit()
        self.assertEqual(len(mapping), 21)
        self.assertEqual(len(constants), 64)
        self.assertEqual(sum(map(len, fields.values())), 63)
        self.assertEqual(mapping["xrpcPendingTakeBatch"], "Pending.takeBatch")

    def test_broader_sources_need_review(self):
        self.manifest["artifact"]["cSources"].append("native/second.c")
        with self.assertRaises(ValueError):
            self.audit()

    def test_id_defaults(self):
        self.reject("src/id.xl", "@c_null(1,", "@c_null(0,")

    def test_id_placement(self):
        self.reject("src/id.xl", "@c_ref(2)", "@c_ref(1)")

    def test_id_buffer(self):
        self.reject("include/xlang_xrpc.h", "output, capacity, input", "output, 0, input")

    def test_id_width(self):
        self.reject("src/id.xl", "c_size MaxKeyBytes", "c_uint MaxKeyBytes")

    def test_key_constant(self):
        self.reject("src/id.xl", "XRPC_ID_VALUE", "XRPC_ID_VAL")

    def test_pending_tag(self):
        self.reject("src/pending.xl", "c_size User", "uint64 User")

    def test_token_order(self):
        self.reject("src/pending.xl", "uint64 Serial", "c_size Serial")

    def test_token_width(self):
        self.reject("src/pending.xl", "c_size Slot", "int Slot")

    def test_expiry(self):
        self.reject("src/pending.xl", "uint64 now", "int64 now")

    def test_constructor(self):
        self.reject("src/pending.xl", "@factory(1,0,_destroyPending)", "@factory(0,0,_destroyPending)")

    def test_table_policy(self):
        self.reject("native/pending.c", ".Destroy = dropPending", ".Destroy = dropResolutions")

    def test_batch_policy(self):
        self.reject("native/pending.c", ".Destroy = dropResolutions", ".Destroy = dropPending")

    def test_thread_affinity(self):
        self.reject("native/pending.c", ".Destroy = dropPending", ".flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF, .Destroy = dropPending")

    def test_user_word(self):
        self.reject("include/xlang_xrpc_pending.h", "(ptr)(uintptr_t)user", "NULL")

    def test_user_result(self):
        self.reject("include/xlang_xrpc_pending.h", "(size_t)(uintptr_t)call->User", "0")

    def test_pending_tags(self):
        self.reject("src/pending.xl", "c_uint XRPC_PENDING_MATCHED", "c_int XRPC_PENDING_MATCHED")

    def test_output(self):
        self.reject("include/xlang_xrpc_pending.h", "*out = xl6RpcCallValue(&call);", "")

    def test_missing_call(self):
        self.reject("include/xlang_xrpc_pending.h", "call = {0};", "call;")

    def test_missing_token(self):
        self.reject("include/xlang_xrpc_pending.h", "*token = (xrpcpendingtoken){0};", "")

    def test_capacity(self):
        self.reject("native/pending.c", "count > output->Capacity", "count >= output->Capacity")

    def test_overflow(self):
        self.reject("native/pending.c", "SIZE_MAX - sizeof", "SIZE_MAX + sizeof")

    def test_batch_publish(self):
        self.reject("native/pending.c", "output->Count = count;", "output->Count = 0;")

    def test_batch_preflight(self):
        self.reject("native/pending.c", "output->Count = 0;", "")

    def test_resolution_index(self):
        self.reject("native/pending.c", "index >= items->Count", "index > items->Count")

    def test_batch_array(self):
        self.reject("src/pending.xl", '@c_array_record(1,"xstrview")', '@c_array_record(1,"xbytesview")')

    def test_take_error(self):
        self.reject("include/xlang_xrpc_pending.h", "*status != XRPC_PENDING_ERROR", "true")

    def test_wrong_client(self):
        self.reject("include/xlang_xrpc_pending.h", "xrpcPendingTakeId(table, id, &call)", "xrpcPendingTakeId(NULL, id, &call)")

    def test_decode_mode(self):
        self.reject("src/decode.xl", "c_uint Mode", "c_int Mode")

    def test_decode_depth(self):
        self.reject("src/decode.xl", "c_uint MaxDepth", "c_size MaxDepth")

    def test_decode_id(self):
        self.reject("src/decode.xl", "Value Id", "Value Result")

    def test_decode_text(self):
        self.reject("src/decode.xl", "c_size Offset", "c_int Offset")

    def test_decode_flags(self):
        self.reject("src/decode.xl", "c_uint XRPC_METHOD_RESERVED", "c_int XRPC_METHOD_RESERVED")

    def test_decode_config(self):
        self.reject("src/decode.xl", "@c_null(2,", "@c_null(3,")

    def test_decode_role(self):
        self.reject("src/decode.xl", "c_uint XRPC_INVALID_NONE", "c_int XRPC_INVALID_NONE")

    def test_document_size(self):
        self.reject("src/decode.xl", "c_size InvalidCount", "int InvalidCount")

    def test_output_kind(self):
        self.reject("src/decode.xl", "@c_output_view(2,\"text\") func text(TextRange", "@c_output_view(2,\"bytes\") func text(TextRange")

    def test_snapshot_order(self):
        self.reject("src/decode.xl", "_releaseResponses) func snapshot()", "_dropDecoder) func snapshot()")

    def test_response_config(self):
        self.reject("src/decode.xl", "DecodeConfig Decode", "IdConfig Decode")

    def test_response_info(self):
        self.reject("src/decode.xl", "c_size OwnedBytes", "c_int OwnedBytes")

    def test_receive_info(self):
        self.reject("src/decode.xl", "c_size Repeated", "c_uint Repeated")

    def test_receive_status(self):
        self.reject("src/pending.xl", "@c_output(5,1) func receive", "@c_output(5,0) func receive")

    def test_decode_rollback(self):
        self.reject("native/decode.c", "decoder->Count = 0;", "")

    def test_decode_bounds(self):
        self.reject("native/decode.c", "index >= decoder->Count", "index > decoder->Count")

    def test_offset(self):
        self.reject("native/decode.c", "span.Data - input.Data", "span.Data - span.Data")

    def test_size(self):
        self.reject("native/decode.c", "span.Size > input.Size - span.Offset", "span.Size > input.Size")

    def test_boundary(self):
        self.reject("native/decode.c", "!boundary(input, span.Offset + span.Size)", "false")

    def test_message_projection(self):
        self.reject("native/decode.c", "valueOf(input, m->ErrorCode)", "valueOf(input, m->ErrorData)")

    def test_decode_diagnostic(self):
        self.reject("native/decode.c", "decoder->Diagnostic = xrtTakeError();", "xrtClearError();")

    def test_drop_diagnostic(self):
        self.reject("native/decode.c", "xrtErrorFree(decoder->Diagnostic)", "xrtClearError()")

    def test_snapshot_count(self):
        self.reject("native/decode.c", "xrpcResponsesRelease(decoder->Snapshot);", "")

    def test_snapshot_policy(self):
        self.reject("native/decode.c", ".Destroy = dropResponses,", ".Destroy = dropDecoder,")

    def test_snapshot_thread(self):
        self.reject("native/decode.c", "XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF", "0")

    def test_snapshot_retain(self):
        self.reject("native/decode.c", "return xl6RpcResponsesRetain(decoder->Snapshot, output)", "return 0")

    def test_snapshot_output(self):
        self.reject("native/decode.c", "decoder->Snapshot = snapshot;", "")

    def test_response_local(self):
        self.reject("native/decode.c", "*status == XRPC_RESPONSE_LOCAL_ERROR", "false")

    def test_response_bounds(self):
        self.reject("native/decode.c", "index >= info.Count", "index > info.Count")

    def test_response_info_call(self):
        self.reject("native/decode.c", "xrpcResponsesInfo(responses, info)", "xrpcResponsesInfo(NULL, info)")

    def test_response_info_ids(self):
        self.reject("native/decode.c", "info.Ids[index]", "info.Ids[0]")

    def test_response_info_messages(self):
        self.reject("native/decode.c", "info.Wire, &info.Messages[index]", "info.Wire, &info.Messages[0]")

    def test_response_wire(self):
        self.reject("native/decode.c", "*output = info.Wire;", "")

    def test_receive_target(self):
        self.reject("native/decode.c", "xrpcReceive(table, input", "xrpcReceive(NULL, input")

    def test_receive_capacity(self):
        self.reject("native/decode.c", "output->Items, output->Capacity", "output->Items, decoder->Capacity")

    def test_receive_results(self):
        self.reject("native/decode.c", "output->Count = receipt.Count", "output->Count = 0")

    def test_receive_receipt(self):
        self.reject("native/decode.c", "decoder->Receipt = receipt", "decoder->Receipt = (xrpcreceiveinfo){0}")


if __name__ == "__main__":
    unittest.main()
