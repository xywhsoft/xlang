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
        self.assertEqual(len(mapping), 63)
        self.assertEqual(len(constants), 108)
        self.assertEqual(sum(map(len, fields.values())), 170)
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

    def test_encode_fields_number(self):
        self.reject("src/encode.xl", "@c_pack(0,\"xrpcoutgoing\",0,2)", "@c_pack(0,\"xrpcoutgoing\",0,1)")

    def test_encode_field_size(self):
        self.reject("src/encode.xl", "\"Id.Size\",1,\"text_size\",\"size_t\"", "\"Id.Size\",1,\"text_size\",\"int\"")

    def test_encode_field_data(self):
        self.reject("src/encode.xl", "\"Method.Data\",2", "\"Method.Data\",1")

    def test_encode_array_data(self):
        self.reject("src/encode.xl", "\"ErrorData.Data\",\"ErrorData.Size\",7", "\"ErrorData.Data\",\"ErrorData.Size\",1")

    def test_encode_array_count(self):
        self.reject("src/encode.xl", "@c_array_group(2,1,8,\"size_t\",9)", "@c_array_group(2,1,8,\"size_t\",8)")

    def test_encode_array_shape(self):
        self.reject("src/encode.xl", "int count=-1, bool batch=true", "int count=0, bool batch=true")

    def test_encode_array_kind(self):
        self.reject("src/encode.xl", "array<c_uint> kinds", "array<c_int> kinds")

    def test_encode_config(self):
        self.reject("src/encode.xl", "c_size MaxOutputBytes", "c_uint MaxOutputBytes")

    def test_encode_config_slot(self):
        self.reject("src/encode.xl", "@c_ref(9)", "@c_ref(8)")

    def test_encode_capacity(self):
        self.reject("src/encode.xl", "@c_span(0,\"void*\",\"size_t\")", "@c_span(0,\"void*\",\"int\")")

    def test_encode_default_string(self):
        self.reject("src/encode.xl", "string id, bool batch=false", "string id=\"\", bool batch=false")

    def test_encode_default_shape(self):
        self.reject("src/encode.xl", "bool batch=false", "bool batch=true")

    def test_encode_array_target(self):
        self.reject("src/encode.xl", "xl6RpcEncodeWriteDefault", "xl6RpcEncodeOneWrite")

    def test_encode_vector_alias(self):
        self.reject("include/xlang_xrpc_encode.h", "#define xl6RpcEncodeSizeDefault xl6RpcEncodeSize", "#define xl6RpcEncodeSizeDefault xl6RpcEncodeOneSize")

    def test_encode_single_alias(self):
        self.reject("include/xlang_xrpc_encode.h", "#define xl6RpcEncodeOneWriteFields1 xl6RpcEncodeOneWrite", "#define xl6RpcEncodeOneWriteFields1 xl6RpcEncodeWrite")

    def test_encode_single_count(self):
        self.reject("include/xlang_xrpc_encode.h", "xrpcEncodeSize(item, 1,", "xrpcEncodeSize(item, 2,")

    def test_encode_write_count(self):
        self.reject("include/xlang_xrpc_encode.h", "capacity, items, count,", "capacity, items, 1,")

    def test_encode_size_config(self):
        self.reject("include/xlang_xrpc_encode.h", "xrpcEncodeSize(items, count, batch, config", "xrpcEncodeSize(items, count, batch, NULL")

    def test_dispatch_handler_kind(self):
        self.reject("src/dispatch.xl", "Request, Reply) as c_int", "Request, Reply) as bool")

    def test_dispatch_emit_kind(self):
        self.reject("src/dispatch.xl", "Outgoing, bool, c_size", "Outgoing, bool, c_uint")

    def test_dispatch_borrow(self):
        self.reject("src/dispatch.xl", "@lifetime(\"callback\")", "@lifetime(\"owned\")")

    def test_dispatch_code(self):
        self.reject("src/dispatch.xl", "c_int XRPC_DISPATCH_SINK = 2004", "c_uint XRPC_DISPATCH_SINK = 2004")

    def test_dispatch_result(self):
        self.reject("src/dispatch.xl", "c_int UNHANDLED = 0", "c_int UNHANDLED = 1")

    def test_dispatch_config(self):
        self.reject("src/dispatch.xl", "EncodeConfig Reply", "DecodeConfig Reply")

    def test_dispatch_byte_count(self):
        self.reject("src/dispatch.xl", "c_size OutputBytes", "c_uint OutputBytes")

    def test_dispatch_exception(self):
        self.reject("src/dispatch.xl", "@c_sync_callback(1,-1,-1", "@c_sync_callback(1,-1,0")

    def test_dispatch_sink(self):
        self.reject("src/dispatch.xl", "@c_sync_callback(3,-1,0", "@c_sync_callback(3,-1,1")

    def test_method_forwarding(self):
        self.reject("native/methods.c", "routeMessage, &route", "routeMessage, NULL")

    def test_method_lifetime(self):
        self.reject("native/methods.c", "xrpcMethodsRetain(methods)", "methods != NULL")

    def test_method_slot(self):
        self.reject("native/methods.c", "(void*)(uintptr_t)i", "NULL")

    def test_method_lookup_error(self):
        self.reject("native/methods.c", "XRPC_METHODS_ERROR) return 0", "XRPC_METHODS_ERROR) return 1")

    def test_dispatch_method(self):
        self.reject("src/dispatch.xl", "xrpcReplyResult\"", "xrpcReplyAbort\"")

    def test_dispatch_cause(self):
        self.reject("src/dispatch.xl", "@c_const(1) func abort", "func abort")

    def test_dispatch_error(self):
        self.reject("src/dispatch.xl", "@c_text_view(2) @c_result(\"bool_status\") func error", "@c_text_view(1) @c_result(\"bool_status\") func error")

    def test_dispatch_call(self):
        self.reject("native/dispatch.c", "handler->Call(message, reply, handler->User)", "handler->Call(message, reply, NULL)")

    def test_dispatch_negative(self):
        self.reject("native/dispatch.c", "if (status < 0)", "if (status == 0)")

    def test_dispatch_nested(self):
        self.reject("native/dispatch.c", "if (dispatcher->Active)", "if (false)")

    def test_dispatch_commit(self):
        self.reject("native/dispatch.c", "emit, emitUser, &dispatcher->Info", "emit, emitUser, NULL")

    def test_dispatch_reset(self):
        self.reject("native/dispatch.c", "dispatcher->Active = false;", "")

    def test_dispatch_limit(self):
        self.reject("native/dispatch.c", "- sizeof(XL6RpcDispatcher)", "- 1")

    def test_dispatch_thread(self):
        self.reject("native/dispatch.c", "dropDispatcher\n};", "dropDispatcher, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF\n};")

    def test_dispatch_write(self):
        self.reject("include/xlang_xrpc_dispatch.h", "item, 1, false", "item, 1, true")

    def test_dispatch_span(self):
        self.reject("include/xlang_xrpc_dispatch.h", "return request->Id.Raw", "return request->Params.Raw")

    def test_dispatch_out(self):
        self.reject("include/xlang_xrpc_dispatch.h", "return item->ErrorMessage", "return item->ErrorData")

    def test_dispatch_diagnostic(self):
        self.reject("include/xlang_xrpc_dispatch.h", ".Message = message", ".Message = domain")

    def test_dispatch_projection(self):
        self.reject("include/xlang_xrpc_dispatch.h", "xl6RpcProjectMessage(request->Wire", "xl6RpcProjectMessage(request->Method.Raw")

    def test_call_timeout(self):
        self.reject("src/call.xl", "int64 Timeout", "c_int Timeout")

    def test_call_result(self):
        self.reject("src/call.xl", "c_size Count", "c_int Count")

    def test_call_status(self):
        self.reject("src/call.xl", "c_uint XRPC_CALL_OK", "c_int XRPC_CALL_OK")

    def test_call_wait(self):
        self.reject("src/call.xl", "XWAIT_CLOSED = 3", "XWAIT_CLOSED = 4")

    def test_call_factory(self):
        self.reject("src/call.xl", "@factory(3,0,_dropCall)", "@factory(2,0,_dropCall)")

    def test_call_sent(self):
        self.reject("src/call.xl", "func markSent() as bool", "func markSent() as c_int")

    def test_call_deadline(self):
        self.reject("src/call.xl", "@c_const(0) func deadline()", "func deadline()")

    def test_call_close(self):
        self.reject("src/call.xl", "@policy(\"xl6RpcCallPolicy\")", "@policy(\"xl6RpcWakeSignalPolicy\")")

    def test_call_finish(self):
        self.reject("src/call.xl", "@c_const(4) @c_result", "@c_const(3) @c_result")

    def test_call_array(self):
        self.reject("src/call.xl", "\"const size_t*\"", "\"const unsigned int*\"")

    def test_call_nullable(self):
        self.reject("src/call.xl", "responses() as Responses?", "responses() as Responses")

    def test_call_completed(self):
        self.reject("src/call.xl", "@c_result(\"integer_min\",0) func poll()", "@c_result(\"integer_min\",1) func poll()")

    def test_call_config(self):
        self.reject("include/xlang_xrpc_call.h", "config.Size, config.Timeout", "config.Size, 0")

    def test_call_none(self):
        self.reject("include/xlang_xrpc_call.h", "return SIZE_MAX;", "return 0;")

    def test_call_map(self):
        self.reject("include/xlang_xrpc_call.h", "indices, count, cause);", "indices, 1, cause);")

    def test_call_reclaim(self):
        self.reject("native/call.c", ".DestroyUnadopted = destroyCall", ".DestroyUnadopted = NULL")

    def test_call_signal(self):
        self.reject("native/call.c", "config.Wake = xl6RpcWakeSignalSet;", "config.Wake = NULL;")

    def test_call_drop(self):
        self.reject("native/call.c", "config.Drop = dropSignal;", "config.Drop = NULL;")

    def test_call_direction(self):
        self.reject("native/call.c", "return create(config, true, count", "return create(config, false, count")

    def test_call_admit(self):
        self.reject("native/call.c", "&empty, slot, XMEMORY_ACQ_REL", "&empty, NULL, XMEMORY_ACQ_REL")

    def test_call_publish(self):
        self.reject("native/call.c", "slot->Batch = batch;", "slot->Batch = false;")

    def test_call_retry(self):
        self.reject("native/call.c", "&slot->Observer, NULL, XMEMORY_RELEASE", "&slot->Observer, NULL, XMEMORY_RELAXED")

    def test_call_consume(self):
        self.reject("native/call.c", "if (raw && raw != slot)", "if (raw)")

    def test_call_hold(self):
        self.reject("native/call.c", "xl6RpcResponsesRetain(r->Responses, output)", "0")

    def test_call_bounds(self):
        self.reject("native/call.c", "!slot->Batch || item >=", "!slot->Batch || item >")

    def test_call_cause(self):
        self.reject("native/call.c", "xrtSetError(r->Cause);", "xrtSetError(NULL);")

    def test_call_project(self):
        self.reject("native/call.c", "r->Index,", "0,")

    def test_call_release(self):
        self.reject("native/call.c", "xrtFutureDestroy(xrtAtomicPtrLoad(&slot->Observer, XMEMORY_ACQUIRE));", "")

    def test_call_error(self):
        self.reject("src/dispatch.xl", "abort(error cause)", "abort(string cause)")

    def test_duplex_width(self):
        self.reject("src/duplex.xl", "c_size MaxOperations", "c_uint MaxOperations")

    def test_duplex_info(self):
        self.reject("src/duplex.xl", "uint64 ControlRefusals", "c_uint ControlRefusals")

    def test_duplex_reason(self):
        self.reject("src/duplex.xl", "c_uint Reason", "c_int Reason")

    def test_duplex_expiry(self):
        self.reject("src/duplex.xl", "@lifetime(\"callback\")", "@lifetime(\"owned\")")

    def test_duplex_callback(self):
        self.reject("src/duplex.xl", "func(DuplexJob) as bool", "func(DuplexJob) as c_int")

    def test_duplex_handler(self):
        self.reject("src/duplex.xl", "@c_owned_callback(1,-1,", "@c_owned_callback(0,-1,")

    def test_duplex_context(self):
        self.reject("src/duplex.xl", "@c_result(\"bytes_view\")", "@c_result(\"text_view\")")

    def test_duplex_metadata(self):
        self.reject("src/duplex.xl", "@c_bytes_view(1)", "@c_text_view(1)")

    def test_duplex_batch(self):
        self.reject("src/duplex.xl", "\"Params.Data\",\"Params.Size\",2", "\"Params.Data\",\"Params.Size\",1")

    def test_duplex_nullable(self):
        self.reject("src/duplex.xl", "func next() as DuplexOutput?", "func next() as DuplexOutput")

    def test_duplex_release(self):
        self.reject("src/duplex.xl", "func dispose()", "func cleanup()")

    def test_duplex_sent(self):
        self.reject("src/duplex.xl", "\"xl6RpcDuplexSent\"", "\"xl6RpcDuplexStarted\"")

    def test_duplex_borrow(self):
        self.reject("src/duplex.xl", "@c_array_field(1,\"Notify\",0", "@c_array_field(1,\"Notify\",2")

    def test_duplex_token(self):
        self.reject("src/duplex.xl", "extern \"Token\"", "extern \"User\"")

    def test_duplex_status(self):
        self.reject("src/duplex.xl", "c_int XRPC_DUPLEX_ACCEPTED", "c_uint XRPC_DUPLEX_ACCEPTED")

    def test_duplex_layout(self):
        self.reject("include/xlang_xrpc_duplex.h", "RPC_CONFIG_FIELD(MaxControlBytes);", "")

    def test_duplex_prefix(self):
        self.reject("include/xlang_xrpc_duplex.h", "offsetof(xrpcduplexconfig, Wake)", "offsetof(xrpcduplexconfig, User)")

    def test_duplex_bounds(self):
        self.reject("include/xlang_xrpc_duplex.h", "index >= job->Document->Count", "index > job->Document->Count")

    def test_duplex_message(self):
        self.reject("include/xlang_xrpc_duplex.h", "job->Messages + index", "job->Messages")

    def test_duplex_finish(self):
        self.reject("include/xlang_xrpc_duplex.h", "xl6ForeignViewCloseV1(view) && ended", "ended")

    def test_duplex_reservation(self):
        self.reject("native/duplex.c", "if (!xl6RpcCallFutureReserve(slot))", "if (false)")

    def test_duplex_publish(self):
        self.reject("native/duplex.c", "xl6RpcCallFuturePublish(slot, true, future)", "xl6RpcCallFuturePublish(slot, false, future)")

    def test_duplex_rollback(self):
        self.reject("native/duplex.c", "else xl6RpcCallFutureRollback(slot);", "")

    def test_duplex_retain(self):
        self.reject("native/duplex.c", "!owner->Hold(owner->reference.Data)", "false")

    def test_duplex_trace(self):
        self.reject("native/duplex.c", ".TraceRaw = traceEndpoint", ".TraceRaw = NULL")

    def test_duplex_diagnostic(self):
        self.reject("native/duplex.c", "if (!document) endpoint->Diagnostic", "if (document) endpoint->Diagnostic")

    def test_duplex_dispatch(self):
        self.reject("native/duplex.c", "endpoint->Handler(&job, endpoint->User)", "endpoint->Handler(&job, NULL)")

    def test_duplex_notify(self):
        self.reject("native/duplex.c", "xrpcDuplexNotify(native, method, params", "xrpcDuplexCall(native, method, params")

    def test_duplex_sender(self):
        self.reject("native/duplex.c", "leaveSender(sender);", "")

    def test_duplex_exclude(self):
        self.reject("native/duplex.c", "&idle, UINT32_MAX,", "&idle, 1,")

    def test_duplex_retry(self):
        self.reject("native/duplex.c", "&endpoint->Sender->Active, 0, XMEMORY_RELEASE", "&endpoint->Sender->Active, 1, XMEMORY_RELEASE")

    def test_duplex_drain(self):
        self.reject("native/duplex.c", "if (info.Drained) break;", "break;")

    def test_duplex_wakeup(self):
        self.reject("native/duplex.c", "xl6RpcWakeSignalSet(endpoint->Signal);", "")

    def test_duplex_echo(self):
        self.reject("native/duplex.c", "xrpcDuplexReply(endpoint->Native, token, reply)", "xrpcDuplexReply(endpoint->Native, 0, reply)")

    def test_duplex_retainOutput(self):
        self.reject("native/duplex.c", "xrpcDuplexOutputRelease(raw);", "")

    def test_duplex_send(self):
        self.reject("native/duplex.c", "xrpcDuplexStarted(endpoint->Native, token)", "xrpcDuplexSent(endpoint->Native, token)")

    def test_duplex_owner(self):
        self.reject("native/duplex.c", ".flags = XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE", ".flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF")


if __name__ == "__main__":
    unittest.main()
