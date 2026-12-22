"""Audit all xrpc declarations and verify duplex endpoints, calls, dispatch, encoding, decoding, snapshots and pending calls with xl."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

from check_xhttp_client import BINDINGS, verify
from check_xjwt import ROOT, run, sha256
from inventory_xrt_extlibs import BASELINE, DEFAULT_OUT, inventory, render
from snapshot_xrt_extlibs import read_blobs
from stage_xjwt_dynamic import write_text, xrt_imports
from xrt_declaration_probe import declaration_probe, field_names


PACKAGE = BINDINGS / "xrpc"
HOST = ROOT / "src/runtime/xl6_host_xrt_symbols.h"
CONTRACTS = {
    "duplex_abandon": "xrpc duplex abandoned call and callback cycles prepared for module retirement",
    "duplex_admission": "xrpc duplex invalid config, rejected admission, pending limits and bounded drain passed",
    "duplex_allocations": "xrpc duplex callback owner OOM, batch rollback and atomic selection passed",
    "duplex_batch": "xrpc duplex out-of-order responses and independent batch indices passed",
    "duplex_callbacks": "xrpc duplex exceptions, request refusal, reentry, expiry and malformed input passed",
    "duplex_concurrent": "xrpc duplex concurrent producers, wake, close and cancellation passed",
    "duplex_contract": "xrpc duplex client output selection, delivery and independent results passed",
    "duplex_host": "xrpc duplex APP request borrow, binary context and reply token passed",
    "duplex_lifetime": "xrpc duplex destruction retry, selection tokens, first close and stale senders passed",
    "duplex_quota": "xrpc duplex retained output and result quotas, refusal and retry passed",
    "duplex_race": "xrpc duplex sender admission racing with close and destruction passed",
    "duplex_stops": "xrpc duplex send boundaries, partial cancellation, late and premature responses passed",
    "call_contract": "xrpc immutable result outlives both producer and observer",
    "call_batch": "xrpc checked batch maps, notifications and retained remote errors passed",
    "call_cancel": "xrpc wake, cooperative cancellation, deadline precedence and discarded payloads passed",
    "call_causes": "xrpc explicit retained diagnostics and caught errors passed",
    "call_failures": "xrpc rejected construction, pending retries, notification rules and independent close passed",
    "call_owner": "xrpc concurrent cancellation, serialized producer and competing observer admission passed",
    "call_allocations": "xrpc allocation rollback, observer retry and preallocated completion passed",
    "call_receive": "xrpc correlated out-of-order results, repeated IDs and shared immutable replies passed",
    "id_contract": "xrpc exact decimal, string and null ID comparison passed",
    "id_failures": "xrpc ID errors, bounds and unchanged destination passed",
    "pending_contract": "xrpc pending exact ID, quota, expiry, slot reuse and batch passed",
    "pending_failures": "xrpc pending failed batch rollback, deadline order, draining and closed access passed",
    "pending_allocations": "xrpc pending allocation rollback and independent results passed",
    "pending_owner": "xrpc pending rejects cross-thread access without removing the call",
    "decode_contract": "xrpc decode exact spans, roles, reserved names and invalid items passed",
    "decode_failures": "xrpc decode local vs parse errors, duplicate names, ambiguity and bounds passed",
    "response_contract": "xrpc response owned wire, raw error fields and independent readers passed",
    "response_owner": "xrpc cross-thread immutable response and creator-only scratch passed",
    "response_failures": "xrpc response mode, empty and closed roots, index and span guards passed",
    "receive_contract": "xrpc receive batch correlation, repeated, unknown and null IDs passed",
    "receive_failures": "xrpc failed receive preserves pending calls, prior snapshot and receipt passed",
    "receive_allocations": "xrpc response allocation, removal commit and retryable snapshot passed",
    "encode_contract": "xrpc single call, notification and error escaping with exact tokens passed",
    "encode_batch": "xrpc response vector, escaped ID, explicit null and bounded prefix passed",
    "encode_failures": "xrpc invalid raw tokens, batch shape, limits and unchanged wire passed",
    "encode_allocations": "xrpc prepared single encode without heap and vector preflight rollback passed",
    "encode_fields": "xrpc all eight scalar field projections passed",
    "methods": "xrpc immutable methods, exact lookup and limits passed",
    "methods_routing": "xrpc method dispatch, nested calls and callback expiry passed",
    "methods_threads": "xrpc independent method references across threads passed",
    "dispatch_contract": "xrpc typed dispatch with exact ID passed",
    "dispatch_exceptions": "xrpc handler exceptions, sink exceptions and abort ownership passed",
    "dispatch_limits": "xrpc untouched admission info, output limits, rejection and sticky reply failure passed",
    "dispatch_protocol": "xrpc mixed protocol responses, silent notifications and exact byte accounting passed",
    "dispatch_lifetime": "xrpc nested dispatch, reentrant reply, expired borrows and creator thread passed",
    "dispatch_allocations": "xrpc dispatcher and callback allocation failure, accepted prefix and retry passed",
}
EXAMPLES = {
    "pending_deadlines": "expired 30\ndrained 80",
    "dispatch_errors": "{\"jsonrpc\":\"2.0\",\"error\":{\"code\":-32001,\"message\":\"busy\",\"data\":{\"retry\":true}},\"id\":7}\nlocal abort true",
    "duplex_batch_order": "first 1 last 0",
    "duplex_notify": "{\"jsonrpc\":\"2.0\",\"method\":\"tick\",\"params\":[1]}\nsent true",
    "duplex_exchange": "{\"jsonrpc\":\"2.0\",\"method\":\"ping\",\"id\":\"1\"}\n{\"jsonrpc\":\"2.0\",\"id\":\"1\",\"result\":\"pong\"}\nreplied true",
    "duplex_wake": "cancelled true\nnot sent true",
    "call_reply": "42",
    "call_cancel_demo": "pending true\ncancelled true\nnot sent true",
    "call_batch_demo": "10\nnotification\n20",
    "id_keys": "equal numbers true\nsame as text false\nescaped text true",
    "pending_reply": "reply matched 100\nstill pending 0",
    "pending_batch": "matched 1\nrepeated in batch\nunknown ID",
    "decode_requests": "call \"add\" id 42\nnotification \"log\"",
    "response_snapshot": "result 9007199254740993",
    "receive_reply": "still pending 1\nmatched user 7",
    "encode_call": "{\"jsonrpc\":\"2.0\",\"method\":\"add\",\"params\":[2,3],\"id\":42}",
    "encode_requests": "messages 2\nnotification \"log\"",
    "methods_dispatch": "{\"jsonrpc\":\"2.0\",\"result\":\"pong\",\"id\":42}",
    "methods_lookup": "3\n1\n2\n-1",
    "dispatch_reply": "{\"jsonrpc\":\"2.0\",\"result\":\"pong\",\"id\":42}",
    "dispatch_batch": "notifications 1 replies 1\n[{\"jsonrpc\":\"2.0\",\"result\":true,\"id\":1}]",
}
MODULES = ("ID", "PENDING", "DECODE", "RESPONSE", "RECEIVE", "ENCODE", "DISPATCH", "METHODS", "CALL", "DUPLEX")


def lock_inputs(xrt, out):
    lock, index = (json.loads(p.read_bytes()) for p in (BASELINE, DEFAULT_OUT))
    product = lock["products"]["xrpc"]
    header = product["declarationHeader"]
    revision = lock["revision"]
    if revision != index["revision"]:
        raise ValueError("rebuild the XRT inventory")
    items = [product["implementationHeader"], header, product["manifest"], lock["rootLicense"]]
    blobs = read_blobs(xrt, revision, [item["path"] for item in items])
    for item in items:
        if hashlib.sha256(blobs[item["path"]]).hexdigest() != item["sha256"]:
            raise ValueError(f"unexpected upstream input: {item['path']}")
    for key in (items[0], items[-1]):
        if sha256(PACKAGE / "vendor" / Path(key["path"]).name) != key["sha256"]:
            raise ValueError(f"restage upstream file: {key['path']}")
    table = dict(product="xrpc", revision=revision, header=header, **inventory(blobs[header["path"]].decode("utf8")))
    path = out / "xrpc.json"
    path.write_bytes(render(table))
    if sha256(path) != index["products"]["xrpc"]["inventorySha256"]:
        raise ValueError("xrpc inventory changed")
    return table


def selected(items):
    guards = {f"if defined(XRPC_FEATURE_XRPC_{module})" for module in MODULES}
    guards.add("if defined(XRPC_FEATURE_XRPC_DECODE) || defined(XRPC_FEATURE_XRPC_ENCODE)")
    return {name: rows for name, rows in items.items() if guards.intersection(rows[0]["guards"])}


# C inputs are the source of truth. Keep the public overloads and the
# physical call expressions separate so a swapped slot or argument is visible.
OPERATIONS = {
    "DispatchConfigInit": ("Dispatcher.configInit", "config"),
    "EncodeConfigInit": ("Encoder.configInit", "config"),
    "IdConfigInit": ("Id.configInit", "config"),
    "IdKeySize": ("Id.keySize", "input, config, required"),
    "IdKeyWrite": ("Id.keyWrite", "output, capacity, input, config, written"),
    "PendingConfigInit": ("Pending.configInit", "config"),
    "PendingCreate": ("Pending.open", "config, output"),
    "PendingDestroy": ("Pending.close", "raw"),
    "PendingInfo": ("Pending.info", "table, info"),
    "PendingInsert": ("Pending.insert", "table, id, deadline, (ptr)(uintptr_t)user, token"),
    "PendingTakeId": ("Pending.takeId", "table, id, &call"),
    "PendingTakeToken": ("Pending.takeToken", "table, token, &call"),
    "PendingExpire": ("Pending.expire", "table, now, &call"),
    "PendingTakeFirst": ("Pending.takeFirst", "table, &call"),
    "PendingTakeBatch": ("Pending.takeBatch", "table, ids, count, output->Items"),
    "DecodeConfigInit": ("Decoder.configInit", "config"),
    "Decode": ("Decoder.decode", "input, config, messages, decoder->Capacity, document"),
    "ResponseConfigInit": ("Responses.configInit", "config"),
    "ResponsesRead": ("Decoder.read", "input, config, scratch, decoder->Capacity, &snapshot"),
    "ResponsesRetain": ("Responses.retain", "responses"),
    "ResponsesRelease": ("Responses.close", "raw"),
    "ResponsesInfo": ("Responses.info", "responses, info"),
    "Receive": ("Pending.receive", "table, input, config, scratch, decoder->Capacity, output->Items, output->Capacity, &snapshot, &receipt"),
}

RECORDS = {
    "xrpcmethodsconfig": ("MethodsConfig", "c_size c_size c_size c_size c_size c_size"),
    "xrpcmethodsinfo": ("MethodsInfo", "c_size c_size c_size c_size"),
    "xrpcduplexinfo": ("DuplexInfo", "c_size bool bool bool bool c_uint c_size c_size c_size c_size c_size c_size c_size c_size c_size c_size c_size c_size c_size uint64 uint64 uint64 uint64 uint64 uint64 uint64 uint64 uint64 c_double bool"),
    "xrpcdispatchconfig": ("DispatchConfig", "c_size DecodeConfig EncodeConfig c_size c_size"),
    "xrpcdispatchinfo": ("DispatchInfo", "c_size bool bool c_size c_size c_size c_size c_size c_size"),
    "xrpcencodeconfig": ("EncodeConfig", "c_size c_size c_uint c_size c_size c_size c_size c_size c_size"),
    "xrpcdecodeconfig": ("DecodeConfig", "c_size c_uint c_size c_uint c_size c_size c_size c_size c_size c_size"),
    "xrpcdocument": ("Document", "bool c_size c_size"),
    "xrpcmessage": ("Message", "c_uint c_uint c_uint TextRange Value Value Value Value Value Value Value Value"),
    "xrpcvalue": ("Value", "c_uint TextRange"),
    "xrpcresponseconfig": ("ResponseConfig", "c_size c_size DecodeConfig"),
    "xrpcresponseinfo": ("ResponseInfo", "c_size c_size c_size bool"),
    "xrpcreceiveinfo": ("ReceiveInfo", "c_size bool c_size c_size c_size c_size"),
    "xrpcidconfig": ("IdConfig", "c_size c_size c_size c_size"),
    "xrpcpendingconfig": ("PendingConfig", "c_size c_size c_size IdConfig"),
    "xrpcpendingtoken": ("PendingToken", "uint64 c_size"),
    "xrpcpendingcall": ("PendingCall", "PendingToken uint64 c_size"),
    "xrpcpendingresolution": ("PendingResolution", "c_uint PendingCall"),
    "xrpcpendinginfo": ("PendingInfo", "c_size c_size c_size c_size uint64"),
}



CALL_API = {
    "CallConfigInit": ("configInit", "xrpcCallConfigInit(&config)"),
    "CallCreate": ("open", "xrpcCallCreate(options, output, &observer)"),
    "BatchCallCreate": ("openBatch", "xrpcBatchCallCreate(options, count, output, &observer)"),
    "CallDestroy": ("close", "return xrpcCallDestroy(raw);"),
    "CallFinish": ("finish", "xrpcCallFinish(call, (xrpccallstatus)status, responses, index, cause)"),
    "BatchCallFinish": ("finishBatch", "xrpcBatchCallFinish(call, responses, indices, count, cause)"),
    "CallPoll": ("poll", "return xrpcCallPoll(call);"),
    "CallMarkSent": ("markSent", 'extern "xrpcCallMarkSent" @no_raise func markSent() as bool'),
    "CallDeadline": ("deadline", 'extern "xrpcCallDeadline" @no_raise @c_const(0) func deadline() as c_double'),
    "CallCancellationRequested": ("cancellationRequested", 'extern "xrpcCallCancellationRequested" @no_raise @c_const(0) func cancellationRequested() as bool'),
}
XRT_CONSTANTS = {
    **{f"XFUTURE_{k}": ("c_int", str(i)) for i, k in enumerate(("PENDING", "RESOLVED", "FAILED", "CANCELLED", "CLOSED"))},
    **{f"XWAIT_{k}": ("c_int", str(i)) for i, k in enumerate(("ERROR", "OK", "TIMEOUT", "CANCELLED", "CLOSED"), -1)},
    "XRT_WAIT_FOREVER": ("int64", "-1"),
}


def check_calls(language, records, callbacks, fields):
    source = "\n".join((PACKAGE / path).read_text(encoding="utf8") for path in
                       ("include/xlang_xrpc_call.h", "native/call.c"))
    flat = " ".join(source.split())
    if set(callbacks) != {"xrpccallconfig.Wake", "xrpccallconfig.Drop", "xrpcduplexconfig.Wake"}:
        raise ValueError("review RPC cancellation callback fields")
    for name, keys in (("xrpccallconfig", "Size Timeout Wake Drop User"),
                       ("xrpccallresult", "Status Delivery Responses Index Cause"),
                       ("xrpcbatchcallresult", "Call Count Indices")):
        names = list(field_names(records[name][0]["fieldDeclarations"]))
        if names != keys.split():
            raise ValueError(f"review call record {name}")
        fields[name] = names
    for public, keys in (("CallConfig", "c_size Size int64 Timeout"),
                         ("CallResult", "c_uint Status c_uint Delivery c_size Index c_size Count bool HasResponses bool HasCause")):
        token = f'export extern "XL6Rpc{public}" struct {public} @header("xlang_xrpc_call.h") {keys} end'
        if token not in " ".join(language.split()):
            raise ValueError(f"review return types for {public}")
    producer, = re.findall(r'^export extern "xrpccall\*" class Call\b.*?\nend$', language, re.M | re.S)
    for suffix, (method, expression) in CALL_API.items():
        targets = [line for line in producer.splitlines() if f" func {method}(" in line]
        finish = suffix.endswith("Finish")
        if len(targets) != (2 if finish or suffix.endswith("Create") else 1):
            raise ValueError(f"review RPC call overloads {method}")
        if expression.startswith("extern"):
            if expression not in targets[0]:
                raise ValueError(f"review direct operation {suffix}")
            continue
        if flat.count(expression) != (2 if finish or suffix == "CallConfigInit" else 1):
            raise ValueError(f"review physical RPC call {expression}")
        for i, line in enumerate(targets):
            adapter = "xl6Rpc" + suffix + ("Error" if finish and i else "")
            if suffix == "CallDestroy":
                adapter = "xl6ForeignViewCloseV1"
            if f'extern "{adapter}"' not in line:
                raise ValueError(f"review producer mapping {adapter}")
            if finish or suffix == "CallPoll":
                if '@c_result("integer_min",0)' not in line or not line.endswith(" as c_int"):
                    raise ValueError(f"review completion status {suffix}")
            if finish:
                tail = "error cause)" if i else "Diagnostic? cause=null)"
                if tail not in line or (not i and "@c_const(4)" not in line):
                    raise ValueError("review borrowed RPC cause")
                if suffix == "BatchCallFinish" and ('@c_array_group(2,1,1,"size_t",2) '
                        '@c_array_input(2,0,"const size_t*","value")' not in line or
                        "finishBatch(Responses responses, array<c_size> indices, int count" not in line):
                    raise ValueError("review batch index ABI")
            if suffix.endswith("Create"):
                output = 4 if suffix.startswith("Batch") else 3
                config = '@c_ref(0)' if i else '@c_null(0,"const XL6RpcCallConfig*")'
                if (f'{config} @c_result("owned_view") @factory({output},0,_dropCall)' not in line or
                        "CallFuture output, WakeSignal? wake=null) as Call" not in line):
                    raise ValueError("review producer and observer ownership")
    for name in ("Call", "CallFuture", "WakeSignal"):
        if f'@lifetime("owned") @policy("xl6Rpc{name}Policy")' not in language:
            raise ValueError(f"review owner {name}")
    for token in ('@factory(0,0,_dropCallFuture) func allocate() as CallFuture',
                  '@factory(0,0,_dropWakeSignal) func allocate() as WakeSignal',
                  '@factory(1,0,_releaseResponses) func responses() as Responses?',
                  '@c_output(1,1) func result() as CallResult', '@c_output(2,1) func index(c_size item) as c_size',
                  'extern "xl6RpcReplyAbortError" @no_raise func abort(error cause) as bool'):
        if token not in language:
            raise ValueError(f"review observer or error API {token}")
    if (flat.count("XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF") != 2 or
            "XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF" in flat.split("int xl6RpcWakeSignalAllocate(XL6RpcWakeSignal** output)")[0]):
        raise ValueError("review RPC producer thread affinity")
    for token in ("config.Size, config.Timeout", "config.Size = source->Size; config.Timeout = source->Timeout;",
                  "return SIZE_MAX;", ".Destroy = destroyCall, .DestroyUnadopted = destroyCall",
                  "return create(config, false, 0, slot, signal, output);",
                  "return create(config, true, count, slot, signal, output);",
                  "if (!xl6RpcWakeSignalRetain(signal)) goto rollback; config.Wake = xl6RpcWakeSignalSet; config.Drop = dropSignal; config.User = signal;",
                  "xrtEventSet(&signal->Event);", "xrtAtomic32FetchSub(&signal->References, 1, XMEMORY_ACQ_REL) == 1",
                  "if (signal) dropSignal(signal); goto rollback;", "xrtEventWaitFor(&signal->Event, timeout)",
                  "xrtAtomicPtrCompareExchange(&slot->Observer, &empty, slot, XMEMORY_ACQ_REL, XMEMORY_ACQUIRE)",
                  "slot->Batch = batch; xrtAtomicPtrStore(&slot->Observer, observer, XMEMORY_RELEASE);",
                  "rollback: xl6RpcCallFutureRollback(slot);", "xrtAtomicPtrStore(&slot->Observer, NULL, XMEMORY_RELEASE);",
                  "xrtAtomicPtrLoad(&slot->Observer, XMEMORY_ACQUIRE); if (raw && raw != slot) return raw;",
                  "xrtFutureDestroy(xrtAtomicPtrLoad(&slot->Observer, XMEMORY_ACQUIRE));",
                  "xrtFutureCancel(future)", "xrtFutureDone(future)", "xrtFutureState(future)",
                  "xrtFutureWaitFor(future, timeout)", "xrtFutureValue(future)",
                  "r->Status, r->Delivery, r->Index, slot->Batch ? ((const xrpcbatchcallresult*)r)->Count : 0, "
                  "r->Responses != NULL, r->Cause != NULL",
                  "!slot->Batch || item >= ((const xrpcbatchcallresult*)r)->Count",
                  "*output = ((const xrpcbatchcallresult*)r)->Indices[item];",
                  "r->Responses ? xl6RpcResponsesRetain(r->Responses, output) : 0", "xrtSetError(r->Cause);"):
        if token not in flat:
            raise ValueError(f"review RPC call lifecycle {token}")
    return {"xrpc" + suffix: "Call." + row[0] for suffix, row in CALL_API.items()}


DUPLEX_API = {
    "ConfigInit": ("Duplex.configInit", 'xrpcDuplexConfigInit(&config)'),
    "Create": ("Duplex.open / Duplex.host", 'xrpcDuplexCreate(&config, &endpoint->Native)'),
    "Call": ("Duplex.call / DuplexSender.call", 'xrpcDuplexCall(native, method, params, timeout, &future)'),
    "Notify": ("Duplex.notify / DuplexSender.notify", 'xrpcDuplexNotify(native, method, params, timeout, &future)'),
    "Batch": ("Duplex.batch / DuplexSender.batch", 'xrpcDuplexBatch(native, items, count, timeout, &future)'),
    "Receive": ("Duplex.receive", 'xrpcDuplexReceive(endpoint->Native, input, context)'),
    "Reply": ("Duplex.reply", 'xrpcDuplexReply(endpoint->Native, token, reply)'),
    "Step": ("Duplex.step", 'return xrpcDuplexStep(endpoint->Native);'),
    "Next": ("Duplex.next / Duplex.selectionToken", 'xrpcDuplexNext(endpoint->Native, output, &endpoint->Token)'),
    "Started": ("Duplex.started", 'return xrpcDuplexStarted(endpoint->Native, token);'),
    "Sent": ("Duplex.sent", 'return xrpcDuplexSent(endpoint->Native, token);'),
    "OutputWire": ("DuplexOutput.wire", 'extern "xrpcDuplexOutputWire" @no_raise @c_const(0) @c_result("text_view") func wire() as string'),
    "OutputRetain": ("DuplexOutput.retain", 'xrpcDuplexOutputRetain(wire)'),
    "OutputRelease": ("DuplexOutput.close", 'xrpcDuplexOutputRelease(raw);'),
    "Close": ("Duplex.close / DuplexSender.close", 'return xrpcDuplexClose(endpoint->Native, (xrpccallstatus)reason);'),
    "Info": ("Duplex.info", 'return xrpcDuplexInfo(endpoint->Native, info);'),
    "Destroy": ("Duplex.dispose", 'if (!xrpcDuplexDestroy(endpoint->Native)) return false;'),
}


def check_duplex(language, records, fields):
    source = "\n".join((PACKAGE / path).read_text(encoding="utf8") for path in
                       ("include/xlang_xrpc_duplex.h", "native/duplex.c"))
    flat = " ".join(source.split())
    for record in ("xrpcduplexitem", "xrpcduplexconfig"):
        fields[record] = list(field_names(records[record][0]["fieldDeclarations"]))
    if fields["xrpcduplexitem"] != ["Notify", "Method", "Params"]:
        raise ValueError("review duplex batch input")
    keys = fields["xrpcduplexconfig"]
    if keys[-3:] != ["Wake", "User", "OnRequest"] or len(keys) != 17:
        raise ValueError("review duplex callback fields")
    block, = re.findall(r'^export extern "XL6RpcDuplexConfig" struct DuplexConfig .*?\n(.*?)^end$',
                        language, re.M | re.S)
    types = ["c_size", "EncodeConfig", "ResponseConfig"] + ["c_size"] * 11
    if [line.split() for line in block.splitlines()] != [[t, k] for t, k in zip(types, keys[:-3], strict=True)]:
        raise ValueError("review duplex config")
    for key in keys[:-3]:
        if f"RPC_CONFIG_FIELD({key});" not in source:
            raise ValueError(f"review duplex config layout {key}")
    for suffix, (public, expression) in DUPLEX_API.items():
        if expression not in (language if expression.startswith("extern") else flat):
            raise ValueError(f"review RPC physical call {suffix}")
        for entry in public.split(" / "):
            owner, name = entry.split(".")
            body, = re.findall(rf'^export extern "[^"]+" class {owner} .*?\n(.*?)^end$', language, re.M | re.S)
            methods = [line for line in body.splitlines() if f" func {name}(" in line]
            expected = {"Duplex.host": "xl6RpcDuplexHost", "Duplex.selectionToken": "xl6RpcDuplexToken",
                        "DuplexOutput.close": "xl6ForeignViewCloseV1", "DuplexOutput.wire": "xrpcDuplexOutputWire"}
            target = expected.get(entry, "xl6Rpc" + ("Sender" if owner == "DuplexSender" else "Duplex") + suffix)
            if len(methods) != (2 if name in ("open", "receive") else 1):
                raise ValueError(f"review duplex member {entry}")
            for line in methods:
                if (f'extern "{target}"' not in line and
                        not (name == "receive" and 'extern "xl6RpcDuplexReceiveText"' in line)):
                    raise ValueError(f"review duplex target {entry}")
                if name in ("batch", "notify", "call", "reply", "receive") and '@c_result("integer_min",0)' not in line:
                    raise ValueError(f"review admission outcome {entry}")
                if name == "batch" and ('@c_array_group(1,0,3,"size_t",3) @c_array_record(1,"xrpcduplexitem") '
                        '@c_array_field(1,"Notify",0,"value") @c_array_span_field(1,"Method.Data","Method.Size",1,'
                        '"const char*","size_t") @c_array_span_field(1,"Params.Data","Params.Size",2,"const char*","size_t")'
                        not in line or "batch(array<bool> notifications, array<string> methods, array<string> parameterSets,"
                        " int count, int64 timeout, CallFuture output)" not in line):
                    raise ValueError("review batch mapping")
    for token in ('class DuplexJob @header("xlang_xrpc_duplex.h") @lifetime("callback")',
                  'export typedef DuplexRequest = func(DuplexJob) as bool',
                  '@c_result("bytes_view") func context() as bytes', 'extern "Token" @c_field get token() as uint64',
                  '@c_ref(0) @c_owned_callback(1,-1,"XL6RpcJobOwner",0) @c_result("owned_view") @factory(5,0,_dropDuplex)',
                  '@factory(1,0,_releaseOutput) func next() as DuplexOutput?',
                  '@factory(1,0,_dropSender) func sender() as DuplexSender',
                  '@c_control(0) @c_result("bool_status") func dispose()', '@policy("xl6RpcDuplexPolicy")',
                  '@policy("xl6RpcSenderPolicy")', '@policy("xl6RpcOutputPolicy")',
                  '@c_text_view(0) @c_bytes_view(1) @c_result("integer_min",0) func receive(',
                  '@c_output(1,1) @c_output_size(1,"Size") func info() as DuplexInfo'):
        if token not in language:
            raise ValueError(f"review duplex language contract {token}")
    for token in ("sizeof(XL6RpcDuplexConfig) == offsetof(xrpcduplexconfig, Wake)",
                  "if (source) memcpy(&config, source, sizeof(*source));", "memcpy(output, &config, sizeof(*output));",
                  "const XL6RpcJob job = {token, input, context, document, messages};",
                  "if (!document) endpoint->Diagnostic = xrtTakeError();",
                  "bool accepted = endpoint->Handler(&job, endpoint->User);",
                  "xl6RpcProjectMessage(job->Input, job->Messages + index)", "index >= job->Document->Count",
                  "config.OnRequest = handler ? onRequest : NULL;", "config.Wake = signal ? wakeOwner : NULL;",
                  "config.User = endpoint;", "xl6RpcWakeSignalSet(endpoint->Signal);",
                  "!xl6RpcWakeSignalRetain(signal)", "xl6RpcWakeSignalDrop(endpoint->Signal)",
                  "visit(endpoint->Owner.reference, context)", ".TraceRaw = traceEndpoint",
                  "!owner->Hold(owner->reference.Data)", "endpoint->Owner.Drop(endpoint->Owner.reference.Data)",
                  "xrtAtomic32CompareExchange(&endpoint->Sender->Active, &idle, UINT32_MAX,",
                  "xrtAtomic32Store(&endpoint->Sender->Active, 0, XMEMORY_RELEASE)",
                  "while (active < UINT32_MAX - 1)",
                  "bool consumed = excluded ? destroyNative(endpoint) : failState();",
                  "if (!consumed) return false; return xl6ForeignViewCloseV1(view) && ended;",
                  "if (info.Drained) break;", "if (!info.More || !xrpcDuplexStep(endpoint->Native)) return false;",
                  "return status < 0 ? -1 : 0;", "return endpoint->Token;",
                  "xrpcDuplexClose(native, (xrpccallstatus)reason)"):
        if token not in flat:
            raise ValueError(f"review duplex lifetime {token}")
    for token, count in (("xrpcduplex* native = enterSender(sender);", 4), ("leaveSender(sender);", 4),
                         ("if (!xl6RpcCallFutureReserve(slot)) return XRPC_DUPLEX_ERROR;", 3),
                         ("else xl6RpcCallFutureRollback(slot);", 3),
                         ("if (status == XRPC_DUPLEX_ACCEPTED) xl6RpcCallFuturePublish(slot, true, future);", 1),
                         ("if (status == XRPC_DUPLEX_ACCEPTED) xl6RpcCallFuturePublish(slot, false, future);", 2),
                         ("XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF", 2)):
        if flat.count(token) != count:
            raise ValueError(f"review duplex ownership {token}")
    return {"xrpcDuplex" + key: row[0] for key, row in DUPLEX_API.items()}


def check_methods(language, records, fields):
    fields["xrpcmethod"] = list(field_names(records["xrpcmethod"][0]["fieldDeclarations"]))
    if fields["xrpcmethod"] != ["Name", "Call", "User"]:
        raise ValueError("review the native method record")
    adapter = "\n".join((PACKAGE / name).read_text(encoding="utf8") for name in
                        ("include/xlang_xrpc_methods.h", "native/methods.c"))
    # MethodRequest embeds the input as its first member. This depends on
    # the pinned native adapter forwarding that same address to the handler.
    vendor = (PACKAGE / "vendor/xrpc.h").read_text(encoding="utf8")
    if vendor.count("return Status == XRPC_METHODS_FOUND ? Binding.Call(Request, Reply, Binding.User) : false;") != 1:
        raise ValueError("review xrpcMethodsCall request forwarding")
    contracts = {
        "ConfigInit": ("configInit", "xrpcMethodsConfigInit(config)", 1),
        "Create": ("open", "xrpcMethodsCreate(count ? entries : NULL, count, config, output)", 1),
        "Retain": ("retain", "xrpcMethodsRetain(methods)", 1),
        "Info": ("info", "xrpcMethodsInfo(methods, info)", 1),
        "Find": ("find", "xrpcMethodsFind(methods, raw, &binding)", 1),
        "Call": ("dispatch", "xrpcMethodsCall(&request.Message, reply, route->Methods)", 2),
    }
    block, = re.findall(r'^export extern "xrpcmethods\*" class Methods .*?\n(.*?)^end$', language, re.M | re.S)
    mapping = {"xrpcMethodsRelease": "Methods.close"}
    for suffix, (method, expr, count) in contracts.items():
        target = "Dispatch" if suffix == "Call" else suffix
        entries = [row for row in block.splitlines() if f" func {method}(" in row]
        if (len(entries) != count or any(f'extern "xl6RpcMethods{target}"' not in line for line in entries)
                or adapter.count(expr) != 1):
            raise ValueError(f"review RPC method binding {suffix}")
        mapping["xrpcMethods" + suffix] = "Methods." + method
    for token in ('@policy("xl6RpcMethodsPolicy")', 'extern "xrpcMethodsRelease"',
                  '@factory(3,0,_releaseMethods)', '@factory(1,0,_releaseMethods)',
                  '@c_array_group(0,0,1,"size_t",1) @c_array_record(0,"xstrview")',
                  '@c_array_span_field(0,"Data","Size",0,"const char*","size_t") @c_ref(2)',
                  'export typedef MethodCall = func(c_size, Request, Reply) as c_int',
                  '@c_sync_callback(2,-1,-1,"last","xlang_xrpc_methods.h")',
                  '@c_sync_callback(3,-1,-1,"last","xlang_xrpc_methods.h")'):
        if token not in language:
            raise ValueError("review RPC method declaration " + token)
    for token in ('xrpcMethodsRelease(raw);', '.Destroy = dropMethods',
                  '.flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF',
                  'xrpcmessage Message; const MethodRoute* Route;', 'MethodRequest request = {*message, route};',
                  'names[i], invoke, (void*)(uintptr_t)i', 'if (entries != local) xrtFree(entries);',
                  'route->Call((size_t)(uintptr_t)slot, message, reply, route->User)',
                  'if (status < 0) return xrpcReplyAbort(reply, NULL);',
                  'MethodRoute route = {methods, call, user};',
                  'if (status == XRPC_METHODS_ERROR) return 0;',
                  'status == XRPC_METHODS_FOUND ? (int64)(uintptr_t)binding.User : -1;',
                  'xl6RpcDispatch(dispatcher, input, config, routeMessage, &route, emit, emitUser)'):
        if token not in " ".join(adapter.split()):
            raise ValueError("review RPC method lifetime or routing " + token)
    return mapping


def language_mapping(table, manifest):
    artifact = manifest["artifact"]
    if (artifact["xlSources"] != ["src/id.xl", "src/pending.xl", "src/decode.xl", "src/encode.xl", "src/dispatch.xl", "src/methods.xl", "src/call.xl", "src/duplex.xl"]
            or artifact["cSources"] != ["native/xrpc.c", "native/pending.c", "native/decode.c", "native/dispatch.c", "native/methods.c", "native/call.c", "native/duplex.c"]
            or artifact["xrtModules"] != ["XRT_MODULE_CORE", "XRT_MODULE_JSON_READ", "XRT_MODULE_UNICODE", "XRT_MODULE_ATOMIC", "XRT_MODULE_JSON_ESCAPE", "XRT_MODULE_FUTURE", "XRT_MODULE_TIME", "XRT_MODULE_EVENT", "XRT_MODULE_MUTEX"]):
        raise ValueError("review the xrpc module selection")
    language = "\n".join((PACKAGE / name).read_text(encoding="utf8") for name in artifact["xlSources"])
    adapter = "\n".join((PACKAGE / name).read_text(encoding="utf8") for name in
                        ("include/xlang_xrpc.h", "include/xlang_xrpc_pending.h", "native/pending.c"))
    decoder = "\n".join((PACKAGE / name).read_text(encoding="utf8") for name in
                        ("include/xlang_xrpc_decode.h", "native/decode.c"))
    encoder = (PACKAGE / "include/xlang_xrpc_encode.h").read_text(encoding="utf8")
    dispatch = "\n".join((PACKAGE / name).read_text(encoding="utf8") for name in
                         ("include/xlang_xrpc_dispatch.h", "native/dispatch.c"))
    check_dispatch(language, dispatch, selected(table["callbacks"]))
    combined = dispatch + "\n" + adapter + "\n" + encoder + "\n" + re.sub(r",\s*\n +", ", ", decoder)
    records = selected(table["records"])
    fields = {"xrpcoutgoing": list(field_names(records["xrpcoutgoing"][0]["fieldDeclarations"]))}
    check_encoder(language, encoder, fields["xrpcoutgoing"])
    for name, (public, types) in RECORDS.items():
        native = "XL6Rpc" + public if public in ("PendingCall", "PendingResolution", "Value", "Message", "ResponseInfo") else name
        block, = re.findall(rf'^export extern "{native}" struct {public} .*?\n(.*?)^end$', language, re.M | re.S)
        expected = list(field_names(records[name][0]["fieldDeclarations"]))
        fields[name] = expected
        if name == "xrpcresponseinfo":
            if expected[4:] != ["Wire", "Messages", "Ids"]:
                raise ValueError("review the response snapshot accessors")
            expected = expected[:4]
        if [row.split() for row in block.splitlines()] != [[t, k] for t, k in zip(types.split(), expected, strict=True)]:
            raise ValueError(f"review xrpc record {name}")
    calls = check_calls(language, records, selected(table["callbackFields"]), fields)
    duplex = check_duplex(language, records, fields)
    methods = check_methods(language, records, fields)
    if set(fields) != {n for n, (row,) in records.items() if row["kind"] != "enum"}:
        raise ValueError("incomplete RPC record coverage")
    constants = {}
    statuses = {}
    core = {}
    for kind, key, value in re.findall(r"^export const (\w+) (\w+) = (-?\d+)$", language, re.M):
        if key in ("HANDLED", "UNHANDLED") and kind == "c_int" and key not in statuses:
            statuses[key] = value
            continue
        if key in XRT_CONSTANTS and key not in core:
            core[key] = (kind, value)
            continue
        if key in table["macros"]:
            if key in constants or kind != ("c_uint" if key == "XRPC_METHOD_RESERVED" else "c_int"):
                raise ValueError(f"review xrpc macro {key}")
            constants[key] = value
            continue
        if key not in table["enumerators"]:
            raise ValueError(f"unknown xrpc constant {key}")
        entry, = table["enumerators"][key]
        unsigned = {"xrpcpendingresolutionstatus", "xrpcdecodemode", "xrpcvaluekind", "xrpcmessagekind", "xrpcinvalidreason", "xrpccallstatus", "xrpcdelivery"}
        if key in constants or kind != ("c_uint" if entry["owner"] in unsigned else "c_int"):
            raise ValueError(f"review xrpc constant {key}")
        constants[key] = value
    if core != XRT_CONSTANTS:
        raise ValueError("review future and wait constants")
    if statuses != {"HANDLED": "1", "UNHANDLED": "0"}:
        raise ValueError("review xrpc handler result mapping")
    if set(constants) != selected(table["enumerators"]).keys() | selected(table["macros"]).keys():
        raise ValueError("review xrpc constants")
    mapping = {"xrpcEncodeSize": "Encoder.size", "xrpcEncodeWrite": "Encoder.write",
               "xrpcDispatch": "Dispatcher.dispatch", "xrpcReplyResult": "Reply.result",
               "xrpcReplyError": "Reply.error", "xrpcReplyAbort": "Reply.abort"}
    mapping.update(calls)
    mapping.update(duplex)
    mapping.update(methods)
    for suffix, (method, args) in OPERATIONS.items():
        symbol = "xrpc" + suffix
        owner, operation = method.split(".")
        block, = re.findall(rf"^export (?:extern [^\n]* )?class {owner}\b[^\n]*\n(.*?)^end$", language, re.M | re.S)
        declarations = [line for line in block.splitlines() if f" func {operation}(" in line]
        adapter_name = "xl6Rpc" + suffix
        overloads = 2 if suffix in ("IdKeySize", "IdKeyWrite", "PendingCreate", "Decode", "ResponsesRead", "Receive") else 1
        if suffix in ("PendingDestroy", "ResponsesRelease"):
            adapter_name = "xl6ForeignViewCloseV1"
            body = f"static bool drop{owner}(void* raw)"
            if (f'extern "{symbol}"' not in language or not re.search(
                    re.escape(body) + rf"\s*\{{\s*{symbol}\(raw\);", combined)):
                raise ValueError(f"review RPC destructor {symbol}")
        else:
            target = "responseInfo" if suffix == "ResponsesInfo" else adapter_name
            function, = re.findall(rf"\b{target}\([^;{{}}]*\)\s*\{{(.*?)^\}}", combined, re.M | re.S)
            if f"{symbol}({args})" not in function:
                raise ValueError(f"review physical call {symbol}")
        if (len(declarations) != overloads or any(f'extern "{adapter_name}"' not in line for line in declarations)
                or combined.count(f"{symbol}({args})") != 1):
            raise ValueError(f"review xrpc method {method}")
        mapping[symbol] = method
    if set(mapping) != selected(table["functions"]).keys():
        raise ValueError("incomplete xrpc mapping")
    for token in ('@c_text_view(0) @c_ref(1) @c_output(2,1) func keySize',
                  '@c_span(0,"void*","size_t") @c_text_view(1) @c_null(3,"const xrpcidconfig*") @c_output(4,1)',
                  '@c_ref(0) @c_result("owned_view") @factory(1,0,_destroyPending)',
                  '@c_result("owned_view") @factory(1,0,_destroyResolutions)',
                  '@c_text_view(0) @c_outputs(2,3) @c_status(1) func takeId(string id)',
                  '@c_outputs(2,3) @c_status(1) func takeToken(PendingToken token)',
                  '@c_outputs(2,3) @c_status(1) func expire(uint64 now)',
                  '@c_outputs(1,2) @c_status(1) func takeFirst()',
                  '@c_output(1,1) @c_output_size(1,"Size") func info() as PendingInfo',
                  '@c_span(0,"void*","size_t") @c_text_view(1) @c_ref(2) @c_output(4,1)',
                  '@c_text_view(0) @c_null(1,"const xrpcidconfig*") @c_output(2,1)',
                  '@c_null(0,"const xrpcpendingconfig*") @c_result("owned_view") @factory(1,0,_destroyPending)',
                  '@c_text_view(0) @c_outputs(4,5) @c_status(1) func insert(string id, uint64 deadline, c_size user=0)',
                  '@c_array_group(1,0,1,"size_t",1) @c_array_record(1,"xstrview")',
                  '@c_array_span_field(1,"Data","Size",0,"const char*","size_t")',
                  '@policy("xl6RpcPendingPolicy")', '@policy("xl6RpcResolutionsPolicy")'):
        if token not in language:
            raise ValueError(f"missing xrpc binding contract {token}")
    for token in ("(size_t)(uintptr_t)call->User", "call->Token, call->Deadline", "index >= items->Count",
                  "capacity > (SIZE_MAX - sizeof(XL6RpcResolutions)) / sizeof(xrpcpendingresolution)",
                  ".Destroy = dropPending", "items->Items[index]", "output->Count = 0;", ".Destroy = dropResolutions", "r->Status, xl6RpcCallValue(&r->Call)"):
        if token not in adapter:
            raise ValueError(f"missing xrpc ownership or projection check {token}")
    if (adapter.count("xrpcpendingcall call = {0};") != 4 or adapter.count("*out = xl6RpcCallValue(&call);") != 4
            or adapter.count("*token = (xrpcpendingtoken){0};") != 1):
        raise ValueError("review ordinary non-success outputs")
    if ("XL6_FOREIGN_VIEW_THREAD_NEUTRAL" in adapter or adapter.count("return *status != XRPC_PENDING_ERROR;") != 5
            or not re.search(r"output->Count = 0;.*?count > output->Capacity.*?"
                             r"if \(!xrpcPendingTakeBatch\(.*?\)\) return false;\s*output->Count = count;", adapter, re.S)):
        raise ValueError("review xrpc error, batch and owner boundaries")
    check_decoder(language, decoder)
    return mapping, constants, fields


def check_dispatch(language, source, callbacks):
    if set(callbacks) != {"xrpcdispatchcall", "xrpcdispatchemit", "xrpcduplexrequesthandler"}:
        raise ValueError("review the xrpc dispatch callbacks")
    header = "xlang_xrpc_dispatch.h"
    for name, native in (("Request", "const xrpcmessage*"), ("Reply", "xrpcreply*"),
                         ("Outgoing", "const xrpcoutgoing*")):
        if f'export extern "{native}" class {name} @header("{header}") @lifetime("callback")' not in language:
            raise ValueError(f"invalid dispatch borrow {name}")
    for token in ("export typedef DispatchCall = func(Request, Reply) as c_int",
                  "export typedef DispatchEmit = func(Outgoing, bool, c_size) as bool",
                  '@policy("xl6RpcDispatcherPolicy")', '@policy("xl6RpcDiagnosticPolicy")',
                  '@factory(1,0,_dropDispatcher) func allocate(c_size capacity)',
                  '@c_text_view(0) @c_text_view(2) @c_result("owned_view") @factory(3,0,_dropDiagnostic) '
                  'func state(string domain, c_int code, string message)',
                  'extern "xl6RpcDispatchConfigInit" @no_raise @c_output(0,1) func configInit() as DispatchConfig',
                  'extern "xl6RpcDispatchInfo" @no_raise @c_output(1) func info() as DispatchInfo',
                  'extern "xrpcReplyResult" @no_raise @c_text_view(0) @c_result("bool_status") func result(string raw)',
                  'extern "xrpcReplyAbort" @no_raise @c_const(1) func abort(Diagnostic cause) as bool',
                  'extern "xl6RpcReplyAbort" @no_raise func abort() as bool',
                  'extern "xl6RpcRequestMessage" @no_raise @c_output(1) func message() as Message'):
        if token not in language:
            raise ValueError(f"review dispatch contract {token}")
    for slot in (1, 2):
        config = '@c_null(2,"const xrpcdispatchconfig*")' if slot == 1 else '@c_ref(1)'
        extra = "" if slot == 1 else "DispatchConfig config, "
        tokens = (f'extern "xl6RpcDispatch" @no_raise @c_text_view(0) {config} '
                  f'@c_sync_callback({slot},-1,-1,"last","{header}") '
                  f'@c_sync_callback({slot+1},-1,0,"last","{header}") @c_result("bool_status") '
                  f'func dispatch(string input, {extra}DispatchCall? call, DispatchEmit emit)')
        if tokens not in language:
            raise ValueError(f"review handler/sink slots {slot}")
        target = "xl6RpcReplyError" if slot == 1 else "xrpcReplyError"
        attrs = " ".join(f"@c_text_view({i})" for i in range(slot + 1))
        tail = "" if slot == 1 else ", string data"
        if (f'extern "{target}" @no_raise {attrs} @c_result("bool_status") '
                f'func error(string code, string message{tail})') not in language:
            raise ValueError(f"review reply error {target}")
    for entry, fields, object_ in (("Request", ("Wire", "Id.Raw", "Method.Raw", "Params.Raw"), "request"),
                                   ("Outgoing", ("Id", "Result", "ErrorCode", "ErrorMessage", "ErrorData"), "item")):
        for field in fields:
            stem = field.split(".")[0]
            method = stem[0].lower() + stem[1:]
            key = "xl6Rpc" + entry + stem
            if (f'{key}(const xrpc' + ("message" if entry == "Request" else "outgoing") +
                    f'* {object_}) {{ return {object_}->{field}; }}' not in source or
                    f'extern "{key}" @no_raise @c_result("text_view") func {method}()' not in language):
                raise ValueError(f"review borrowed {entry}.{method}")
    compact = " ".join(source.split())
    for token in ("return xrpcDispatchConfigInit(config);", "if (dispatcher->Active)",
                  "DispatchHandler handler = {call, callUser};", "int status = handler->Call(message, reply, handler->User);",
                  "if (status < 0) return xrpcReplyAbort(reply, NULL); return status != 0;",
                  "dispatcher->Active = true; bool ok = xrpcDispatch(input, config, dispatcher->Scratch, "
                  "dispatcher->Capacity, call ? handleRequest : NULL, call ? &handler : NULL, "
                  "emit, emitUser, &dispatcher->Info); dispatcher->Active = false; return ok;",
                  "*output = dispatcher->Info;", "return xrpcReplyError(reply, code, message, (xstrview){0});",
                  "*output = xl6RpcProjectMessage(request->Wire, request);",
                  "return xrpcEncodeWrite(output, capacity, item, 1, false, config, written);",
                  "capacity > (SIZE_MAX - sizeof(XL6RpcDispatcher)) / sizeof(xrpcmessage)",
                  ".Destroy = dropDispatcher };", ".Destroy = dropDiagnostic, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF",
                  "xrtErrorFree(raw);", ".Code = code, .Domain = domain, .Message = message}; *value = xrtErrorBuildView(&desc)"):
        if token not in compact:
            raise ValueError(f"review dispatch control, ownership or output {token}")


def check_encoder(language, header, fields):
    # A missing column is zero-initialized by c_pack. Default string literals
    # would allocate even when the wire has no such field.
    columns = ["Kind", "Id", "Method", "Params", "Result", "ErrorCode", "ErrorMessage", "ErrorData"]
    if fields != columns:
        raise ValueError("review xrpc outgoing fields")
    block, = re.findall(r"^export class Encoder\n(.*?)^end$", language, re.M | re.S)
    declarations = block.splitlines()
    for method in ("Size", "Write"):
        writing = method == "Write"
        start, slot = int(writing), 2 * int(writing)
        for vector in (False, True):
            target = "xl6RpcEncode" + ("" if vector else "One") + method
            args = (["output", "capacity"] if writing else []) + (["items", "count"] if vector else ["item", "1"])
            args += ["batch", "config", "written" if writing else "required"]
            body, = re.findall(rf"static inline int {target}\([^;{{}}]*\)\s*\{{([^{{}}]*)\}}", header)
            if body.strip() != f"return xrpcEncode{method}({', '.join(args)});":
                raise ValueError(f"review native RPC call {target}")
            for width in ([8] if vector else range(1, 9)):
                for configured in ([False, True] if width == 8 else [False]):
                    suffix = "Default" if vector and not configured else f"Fields{width}" if width < 8 else ""
                    if suffix and f"#define {target}{suffix} {target}\n" not in header:
                        raise ValueError(f"RPC overload alias {target}{suffix}")
                    attrs = [f'static extern "{target}{suffix}"', '@header("xlang_xrpc_encode.h")', '@no_raise']
                    params = ["Buffer output"] if writing else []
                    if writing:
                        attrs.append('@c_span(0,"void*","size_t")')
                    if vector:
                        attrs.extend([f'@c_array_group({slot},{start},8,"size_t",{8 + start})',
                                      f'@c_array_record({slot},"xrpcoutgoing")', f'@c_array_field({slot},"Kind",0,"value")'])
                        params.append("array<c_uint> kinds")
                    else:
                        attrs.extend([f'@c_pack({slot},"xrpcoutgoing",{start},{width})',
                                      f'@c_pack_field({slot},"Kind",{start},"value")'])
                        params.append("c_uint kind")
                    for i, field in enumerate(columns[1:width], 1):
                        key = field[0].lower() + field[1:]
                        if vector:
                            attrs.append(f'@c_array_span_field({slot},"{field}.Data","{field}.Size",{i},"const char*","size_t")')
                            plural = {"params": "parameterSets", "errorData": "errorData"}.get(key, key + "s")
                            params.append("array<string> " + plural)
                        else:
                            attrs.extend([f'@c_pack_record({slot},"{field}","xstrview")',
                                          f'@c_pack_field({slot},"{field}.Data",{start+i},"text_data")',
                                          f'@c_pack_field({slot},"{field}.Size",{start+i},"text_size","size_t")'])
                            params.append("string " + key)
                    if vector:
                        params.append("int count" + ("" if configured else "=-1"))
                    params.append("bool batch" + ("" if configured else "=true" if vector else "=false"))
                    config = slot + 2 + int(vector)
                    if configured:
                        attrs.append(f"@c_ref({len(params)})")
                        params.append("EncodeConfig config")
                    else:
                        attrs.append(f'@c_null({config},"const xrpcencodeconfig*")')
                    attrs.append(f"@c_output({config+1},1)")
                    contract = f"    {' '.join(attrs)} func {method.lower()}({', '.join(params)}) as c_size"
                    if declarations.count(contract) != 1:
                        raise ValueError(f"review RPC encoder {target}{suffix} config={configured}")
    if len(declarations) != 23:
        raise ValueError("review the RPC encoder overloads")


def check_decoder(language, decoder):
    for token in ('@c_text_view(0) @c_null(2,"const xrpcdecodeconfig*") @c_outputs(3,4) @c_status(1)',
                  '@c_text_view(0) @c_ref(1) @c_outputs(3,4) @c_status(1) func decode',
                  '@c_text_view(0) @c_null(2,"const xrpcresponseconfig*") @c_output(3,1)',
                  '@c_text_view(0) @c_ref(1) @c_output(3,1) func read',
                  '@c_text_view(0) @c_null(4,"const xrpcresponseconfig*") @c_output(5,1)',
                  '@c_text_view(0) @c_ref(3) @c_output(5,1) func receive',
                  '@c_result("owned_view") @factory(1,0,_dropDecoder)',
                  '@c_result("owned_view") @factory(1,0,_releaseResponses) func snapshot()',
                  '@c_result("owned_view") @factory(1,0,_releaseResponses) func retain()',
                  '@c_output_view(2,"text") func id(c_size index)',
                  '@c_output_view(1,"text") func wire()', '@c_output_view(2,"text") func text(TextRange span)',
                  '@c_output_view(2,"text") func text(string input, TextRange span)',
                  '@c_output(1,1) func receiveInfo()', '@c_result("bool_status") func raiseDiagnostic()',
                  '@policy("xl6RpcDecoderPolicy")', '@policy("xl6RpcResponsesPolicy")',
                  '    c_size Offset\n    c_size Size\nend'):
        if token not in language:
            raise ValueError(f"missing xrpc decoder contract {token}")
    for token in ("sizeof(XL6RpcMessage) == sizeof(xrpcmessage)", "capacity > (SIZE_MAX - sizeof(XL6RpcDecoder))",
                  ".Destroy = dropDecoder", ".Destroy = dropResponses,\n    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF",
                  "index >= decoder->Count", "index >= info.Count", "span.Size > input.Size - span.Offset",
                  "span.Offset > input.Size", "!boundary(input, span.Offset + span.Size)", "span.Data - input.Data",
                  "rangeOf(input, m->Wire)", "decoder->Count = document->Count", "decoder->Count = 0;",
                  "memcpy(messages + i, &item, sizeof(item))", "xrtSetError(decoder->Diagnostic)",
                  "xrtErrorFree(decoder->Diagnostic)", "return xl6RpcResponsesRetain(decoder->Snapshot, output)",
                  "info.Size, info.Count, info.OwnedBytes, info.Batch", "info.Ids[index]", "info.Wire, &info.Messages[index]",
                  "return xl6RpcText(info.Wire, span, output)", "*output = info.Wire;",
                  "decoder->Receipt = (xrpcreceiveinfo){0}", "decoder->Receipt = receipt", "output->Count = receipt.Count"):
        if token not in decoder:
            raise ValueError(f"missing RPC projection or owner check {token}")
    if re.findall(r"valueOf\(input, m->(\w+)\)", decoder) != [
            "Id", "Method", "Params", "Result", "Error", "ErrorCode", "ErrorMessage", "ErrorData"]:
        raise ValueError("review xrpc message value order")
    for token, count in [("decoder->Diagnostic = xrtTakeError();", 3), ("beginDecode(decoder);", 3),
                         ("xrtErrorFree(decoder->Diagnostic);", 2),
                         ("xrpcResponsesRelease(decoder->Snapshot);", 3), ("decoder->Snapshot = snapshot;", 2),
                         ("XL6_FOREIGN_VIEW_THREAD_NEUTRAL", 1), ("index >= info.Count", 2),
                         ("if (*status == XRPC_RESPONSE_LOCAL_ERROR) return 0;", 2)]:
        if decoder.count(token) != count:
            raise ValueError(f"review xrpc publication or cleanup {token}")


def audit(xrt, sdk, out):
    out.mkdir(parents=True)
    table = lock_inputs(xrt, out)
    env = dict(os.environ)
    flags = ["gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", sdk, "-I", PACKAGE / "include"]
    manifest = json.loads((PACKAGE / "xlang.package.json").read_bytes())
    mapping, constants, fields = language_mapping(table, manifest)
    single = (PACKAGE / "vendor/xrpc.h").read_text(encoding="utf8")
    # The feature table normally precedes declarations in an upstream build.
    modules = sorted(set(re.findall(r"^#define (XRT_MODULE_\w+)", single, re.M)))
    full = out / "full.c"
    write_text(full, "".join("#define " + key + "\n" for key in modules) +
               '#include <xrt.h>\n#define XRPC_MODULE_ALL\n#define XRPC_IMPLEMENTATION\n#include "../vendor/xrpc.h"\n')
    probe = out / "abi.c"
    write_text(probe, declaration_probe(table, constants, include='#include "full.c"', api="XRPC_API"))
    with probe.open("a", encoding="utf8", newline="\n") as f:
        f.write('TYPE(uint32, unsigned int);\nTYPE(xrpcdecodemode, unsigned int);\nTYPE(xrpcmessagekind, unsigned int);\n')
        f.write("TYPE(xrpccallstatus, unsigned int); TYPE(xrpcdelivery, unsigned int); TYPE(xrpccallfinish, int); TYPE(xrpcduplexadmission, int);\n")
        for key, (_, value) in XRT_CONSTANTS.items():
            f.write(f'_Static_assert({key} == {value}, "{key}");\n')
    run([*flags, "-fsyntax-only", probe], out, env)
    catalog = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", HOST.read_text(encoding="utf8"), re.M))

    # The full amalgamation gives a few helpers external linkage. Review
    # these against the locked internal declarations, never as public API.
    internal = single.split("/* internal: extlibs/xrpc/src/internal/", 1)[1].split("/* source:", 1)[0]
    private = set(re.findall(r"^\w+\*?\s+(xrpc[A-Z]\w+)\s*\(", internal, re.M))
    if len(private) != 15 or private.intersection(table["functions"]):
        raise ValueError("review the internal xrpc declarations")

    def compile_object(source, obj, options, expected, helpers=frozenset()):
        run([*flags, *options, "-c", source, "-o", obj], out, env, timeout=240)
        symbols = run(["nm", "-g", "--defined-only", obj], out, env)
        public = set(re.findall(r"^\w+\s+T\s+(xrpc[A-Z]\w+)$", symbols, re.M))
        if delta := public ^ (expected | helpers):
            raise ValueError(f"unexpected exports in {obj.name}: {sorted(delta)}")
        imports = xrt_imports(obj, out, env)
        return dict(exports=sorted(public - helpers), internal=sorted(helpers), resident=sorted(catalog.intersection(imports)),
                    missing=sorted(set(imports) - catalog), objectSha256=sha256(obj))

    complete = compile_object(full, out / "full.o", [], table["functions"].keys(), private)
    options = ["-D" + key for key in manifest["artifact"]["xrtModules"]]
    helpers = {"xrpcEncodeWriteMeasured", "xrpcCallCreateEntered", "xrpcBatchCallCreateEntered",
               "xrpcCallPollAt", "xrpcCallCreateQuota", "xrpcCallPollReplied", "xrpcPendingProbeBatch",
               "xrpcResponsesReadQuota", "xrpcResultQuotaAlloc", "xrpcResultQuotaAllocCharged", "xrpcResultQuotaCreate",
               "xrpcResultQuotaFits", "xrpcResultQuotaFree", "xrpcResultQuotaInfo", "xrpcResultQuotaRelease"}
    if helpers != private:
        raise ValueError("review the internal RPC symbols")
    candidate = compile_object(PACKAGE / "native/xrpc.c", out / "codec.o", options, mapping.keys(), helpers)
    if candidate["missing"]:
        raise ValueError("RPC implementation requires missing host symbols")
    result = dict(revision=table["revision"], implementationSha256=sha256(PACKAGE / "vendor/xrpc.h"),
                  sdkSha256=sha256(sdk / "xrt.h"), hostSha256=sha256(HOST),
                  inventorySha256=sha256(out / "xrpc.json"), probeSha256=sha256(probe), unitSha256=sha256(full),
                  compiler=run(["gcc", "--version"], out, env).splitlines()[0], coreModules=modules,
                  counts={key: len(table[key]) for key in ("functions", "aliases", "records", "macros",
                                                           "enumerators", "callbacks", "callbackFields")},
                  fields=sum(len(list(field_names(r[0].get("fieldDeclarations", [])))) for r in table["records"].values()),
                  diagnostic=complete, codec=candidate, mapping=mapping, constants=constants, codecFields=fields,
                  mappedCallbacks=sorted(selected(table["callbacks"])),
                  mappedCallbackFields=sorted(selected(table["callbackFields"])), coreConstants=XRT_CONSTANTS,
                  unmapped=sorted(table["functions"].keys() - mapping.keys()))
    write_text(out / "report.json", json.dumps(result, indent=2, sort_keys=True) + "\n")
    return result


def check_installed(package):
    artifact = json.loads((PACKAGE / "xlang.package.json").read_bytes())["artifact"]
    for name in (*artifact["xlSources"], *(p for p in artifact["cSources"] if p != "native/xrpc.c"),
                 *(p.relative_to(PACKAGE) for p in (PACKAGE / "include").glob("*.h")), "vendor/xrpc.h", "vendor/LICENSE",
                 *(p.relative_to(PACKAGE) for p in (PACKAGE / "native").glob("*.inc")),
                 *(f"examples/{name}.xl" for name in EXAMPLES)):
        if sha256(package / name) != sha256(PACKAGE / name):
            raise ValueError(f"restage the native xrpc package before testing {name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("xl", "out", "xrt"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--source", action="store_true")
    args = parser.parse_args()
    xl, out = args.xl.resolve(), args.out.resolve()
    try:
        out.mkdir(parents=True)
        if not args.source:
            check_installed(xl.parent / "extlibs/xrpc")
        audit(args.xrt.resolve(), xl.parent / "include", out / "audit")
        verify(xl, out / "runs", args.source, 180, source_root=PACKAGE, peers=("xrpc",),
               contracts=CONTRACTS, examples=EXAMPLES)
    except (ValueError, KeyError, OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xrpc verification failed: {error}\n")


if __name__ == "__main__":
    main()
