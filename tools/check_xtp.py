"""Qualify the XTP 3.0 codec, reader, session and transport adapters with the full XWS and XRUDP provider set."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

from check_xhttp_client import verify
from check_xhttp_policy import artifacts
from check_xjwt import ROOT, run, sha256
from inventory_xrt_extlibs import BASELINE, DEFAULT_OUT, inventory, render
from snapshot_xrt_extlibs import read_blobs
from stage_xjwt_dynamic import write_text
from xrt_declaration_probe import declaration_probe, field_layout, single


BINDINGS = ROOT / "lib/bindings"
PACKAGE = BINDINGS / "xtp"
DEPENDENCIES = ("xws", "xrudp")
PEERS = (*DEPENDENCIES, "xtp")
TLS_GROUP = {"source": "native/tls.c", "providedSymbols": ["xl6XtpDrainTls", "xl6XtpWriteTls"],
             "requiredSymbols": ["xl6ForeignTlsStreamVisitV1"]}
LINK = {
    "xws": ["xrtWsConnBinary", "xrtWsConnProtocol"],
    "xrudp": ["xrtRudpSessionDatagramWrite", "xrtRudpSessionState", "xrtRudpSessionStreamWrite"],
}
WS_PEERS = (*PEERS, "xhttp", "xhttp-policy", "xhttp-client", "xws-client")
WS_CONTRACTS = {"ws_writer": "xtp WebSocket subprotocol, reliable record, retry and callback scope passed"}
WS_EXAMPLES = {"interop/ws_write": "11 34"}
CONTRACTS = {"packets": "xtp packet boundaries passed", "params": "xtp table and array passed",
             "allocations": "xtp allocation and retry passed",
             "visit": "xtp single decode, table and array iteration and scoped access passed",
             "visit_failures": "xtp visitor invalid input, exception cleanup and allocation failure guard passed",
             "reader": "xtp reader fragments, pause, record drops and deadlines passed",
             "reader_failures": "xtp reader callback errors, reentry and expiry passed",
             "reader_allocations": "xtp reader allocation rollback and prefix progress passed",
             "duplex": "xtp session duplex, short writes and request lifetime passed",
             "session_params": "xtp session parameters, scoped reads, replies and retry passed",
             "session_pressure": "xtp session lanes, pause, record limits and bounded close passed",
             "session_failures": "xtp session handler failure and callback expiry passed",
             "session_allocations": "xtp session allocation failures, retry and retirement passed",
             "batch_params": "xtp batch limits, parameter ranges and atomic encoding passed",
             "batch_allocations": "xtp mixed submission, allocation rollback, retry and callback passed",
             "submit_batch": "xtp atomic submission, operation tokens and batch prefixes passed",
             "session_delivery": "xtp delivery lost ack, retained push and deduplication passed",
             "drain": "xtp drain accepted prefixes, writer lifetime and record drops passed",
             "ws_input": "xtp websocket record boundaries, pause, stale binding and errors passed",
             "tls_transport": "xtp TLS ALPN, prefixes, callback scope, record rejection and stream replacement passed",
             "tcp": "xtp TCP prefixes, callback scope, record rejection and stream replacement passed",
             "rudp_writer": "xtp xrudp stream prefixes, datagram retry, drop and lifetime passed",
             "tls_policy": "xtp TLS policy lists, order and standard library copies passed"}
EXAMPLES = {"limits": "1048576 64 256", "packet": "35 42 true", "table": "true 0\ntrue",
            "array": "true 3", "delivery": "256 5 -1", "iterate": "topic 4\nnote 0",
            "resume_lane": "34 1\n34 2\nend",
            "stream": "12 0\nhi\n22 1", "pause": "0 0\n42\n32 1",
            "records": "true\n1 1 1", "deadline": "110\ntrue\ntrue",
            "lanes": "1 true\n2 true",
            "offer": "34\n31\ntrue",
            "codec_batch": "71\nhi\nhello",
            "mixed_batch": "2 2 96\nsunny\nTokyo",
            "batch": "2 2 68",
            "answer": "ping\n7 pong",
            "notify_params": "Tokyo\ntrue 0\ntrue",
            "reply_params": "Tokyo\n18 C",
            "writer": "8\n8\n8\n8\n2\n34 1",
            "operation_deadline": "20\ntrue true",
            "ws_fragments": "7\n42\n25 1\nfalse",
            "tcp_stream": "34 1 5", "tls_stream": "34 1 5",
            "rudp_stream": "1 34\n7",
            "tls_preferences": "true 2\n1"}
CONTROLS = {"codec_control": ("codec_peer.c", "0")}
CODEC = {
    "xtpCodecConfigInit": ["configInit"],
    "xtpEncodeSize": ["encodeSize", "encodeSizeArray", "encodeSizeTable", "encodeSizeBatch", "encodeSizeBatchParams"],
    "xtpEncode": ["encode", "encodeArray", "encodeTable", "encodeBatch", "encodeBatchParams"],
    "xtpDecode": ["decode", "visit", "FrameView.info"],
    "xtpParamAt": ["paramAt", "FrameView.paramAt", "MessageView.paramAt", "CompletionView.paramAt"],
    "xtpParamFind": ["paramFind", "FrameView.paramFind", "MessageView.paramFind", "CompletionView.paramFind"],
    "xtpParams": ["FrameView.params", "MessageView.params", "CompletionView.params"],
    "xtpParamNext": ["ParamIterator.next"],
}
READER = {
    "xtpReaderConfigInit": ["Reader.configInit"],
    "xtpReaderCreate": ["Reader.open"],
    "xtpReaderDestroy": ["Reader.close"],
    "xtpReaderInput": ["Reader.input", "Reader.inputRange"],
    "xtpReaderResume": ["Reader.resume"],
    "xtpReaderEnd": ["Reader.finish"],
    "xtpReaderReset": ["Reader.reset"],
    "xtpReaderDrive": ["Reader.drive"],
    "xtpReaderInfo": ["Reader.info", "ReaderView.info"],
}
SESSION = {
    "xtpConfigInit": ["Session.configInit"],
    "xtpCreate": ["Session.open", "MessageView.info", "MessageView.name",
                  "MessageView.body", "MessageView.packet", "CompletionView.info",
                  "CompletionView.body", "CompletionView.packet", "FaultView.info"],
    "xtpDestroy": ["Session.release"],
    "xtpBind": ["Session.bind", "Session.bindDelivery"],
    "xtpUnbind": ["Session.unbind"],
    "xtpInput": ["Session.input", "Session.inputRange", "Session.lastProgress"],
    "xtpEnd": ["Session.finish"],
    "xtpResume": ["Session.resume"],
    "xtpSubmit": ["Session.submit", "Session.submitArray", "Session.submitTable",
                  "SessionView.submit", "SessionView.submitArray", "SessionView.submitTable"],
    "xtpSubmitBatch": ["Session.submitBatch", "SessionView.submitBatch",
                       "Session.submitBatchParams", "SessionView.submitBatchParams"],
    "xtpReply": ["Session.reply", "Session.replyArray", "Session.replyTable",
                  "SessionView.reply", "SessionView.replyArray", "SessionView.replyTable"],
    "xtpOutput": ["Session.output"],
    "xtpAdvance": ["Session.advance"],
    "xtpDrain": ["Session.drain", "Session.lastWrite", "OutputView.info",
                  "OutputView.data", "OutputView.size", "Accepted.report"],
    "xtpDrive": ["Session.drive"],
    "xtpClose": ["Session.close", "SessionView.close"],
    "xtpInfo": ["Session.info", "SessionView.info"],
}
ADAPTERS = {
    "xtpWsBegin": ["Session.wsBegin"],
    "xtpWsData": ["Session.wsData", "Session.wsDataRange"],
    "xtpWsEnd": ["Session.wsEnd"],
    "xtpWsWrite": ["Session.wsWrite"],
    "xtpTlsPolicyInit": ["Session.tlsPolicyInit"],
    "xtpTcpWrite": ["OutputView.writeTcp", "Session.drainTcp"],
    "xtpTlsWrite": ["OutputView.writeTls", "Session.drainTls"],
    "xtpXrudpWrite": ["OutputView.writeRudp", "Session.drainRudp"],
}
MAPPING = {**CODEC, **READER, **SESSION, **ADAPTERS}
INLINE = {"xtpDeliveryConfigInit": "configInit", "xtpAccept": "accept", "xtpBusy": "busy",
          "xtpPause": "pause", "xtpReject": "reject", "xtpCommandIsName": "FrameView.commandIsName"}
SCOPED = {
    "FrameView.info": "xl6XtpFrameInfo",
    "FrameView.paramAt": "xl6XtpViewAt",
    "FrameView.paramFind": "xl6XtpViewFind",
    "FrameView.params": "xl6XtpParams",
    "FrameView.commandIsName": "xl6XtpCommandIsName",
    "ParamIterator.next": "xl6XtpParamNext",
    "FrameView.slice": "xl6XtpFrameSlice",
    "Reader.open": "xl6XtpReaderCreate",
    "Reader.configInit": "xl6XtpReaderConfigInit",
    "Reader.close": "xl6ForeignViewCloseV1",
    "Reader.input": "xl6XtpReaderInput",
    "Reader.inputRange": "xl6XtpReaderRange",
    "Reader.lastProgress": "xl6XtpReaderProgress",
    "Reader.resume": "xl6XtpReaderResume",
    "Reader.finish": "xl6XtpReaderEnd",
    "Reader.reset": "xl6XtpReaderReset",
    "Reader.drive": "xl6XtpReaderDrive",
    "Reader.info": "xl6XtpReaderInfo",
    "ReaderView.info": "xl6XtpReaderViewInfo",
    "OutputView.info": "xl6XtpOutputInfo",
    "OutputView.size": "xl6XtpOutputSize",
    "OutputView.data": "xl6XtpOutputData",
    "Accepted.report": "xl6XtpAccepted",
    "FaultView.info": "xl6XtpFaultInfo",
    "MessageView.slice": "xl6XtpMessageSlice",
    "MessageView.paramAt": "xl6XtpMessageAt",
    "MessageView.paramFind": "xl6XtpMessageFind",
    "MessageView.params": "xl6XtpMessageParams",
    "MessageView.info": "xl6XtpMessageInfo",
    "MessageView.name": "xl6XtpMessageName",
    "MessageView.body": "xl6XtpMessageBody",
    "MessageView.packet": "xl6XtpMessagePacket",
    "CompletionView.slice": "xl6XtpCompletionSlice",
    "CompletionView.paramAt": "xl6XtpCompletionAt",
    "CompletionView.paramFind": "xl6XtpCompletionFind",
    "CompletionView.params": "xl6XtpCompletionParams",
    "CompletionView.info": "xl6XtpCompletionInfo",
    "CompletionView.body": "xl6XtpCompletionBody",
    "CompletionView.packet": "xl6XtpCompletionPacket",
    "SessionView.submitArray": "xl6XtpSessionViewSubmitArray",
    "SessionView.submitTable": "xl6XtpSessionViewSubmitTable",
    "SessionView.replyArray": "xl6XtpSessionViewReplyArray",
    "SessionView.replyTable": "xl6XtpSessionViewReplyTable",
    "SessionView.info": "xl6XtpSessionViewInfo",
    "SessionView.close": "xl6XtpSessionViewClose",
    "SessionView.submit": "xl6XtpSessionViewSubmit",
    "SessionView.submitBatchParams": "xl6XtpSessionViewBatchParams",
    "SessionView.submitBatch": "xl6XtpSessionViewBatch",
    "SessionView.reply": "xl6XtpSessionViewReply",
    "Session.configInit": "xl6XtpConfigInit",
    "Session.open": "xl6XtpSessionCreate",
    "Session.submitArray": "xl6XtpSessionSubmitArray",
    "Session.submitTable": "xl6XtpSessionSubmitTable",
    "Session.replyArray": "xl6XtpSessionReplyArray",
    "Session.replyTable": "xl6XtpSessionReplyTable",
    "Session.info": "xl6XtpSessionInfo",
    "Session.bind": "xl6XtpSessionBind",
    "Session.bindDelivery": "xl6XtpSessionBindDelivery",
    "Session.unbind": "xl6XtpSessionUnbind",
    "Session.input": "xl6XtpSessionInput",
    "Session.inputRange": "xl6XtpSessionRange",
    "Session.lastProgress": "xl6XtpSessionProgress",
    "Session.finish": "xl6XtpSessionEnd",
    "Session.resume": "xl6XtpSessionResume",
    "Session.submit": "xl6XtpSessionSubmit",
    "Session.submitBatchParams": "xl6XtpSessionBatchParams",
    "Session.submitBatch": "xl6XtpSessionBatch",
    "Session.reply": "xl6XtpSessionReply",
    "Session.output": "xl6XtpSessionOutput",
    "Session.advance": "xl6XtpSessionAdvance",
    "Session.drain": "xl6XtpSessionDrain",
    "Session.wsBegin": "xl6XtpWsBegin",
    "Session.wsData": "xl6XtpWsData",
    "Session.wsDataRange": "xl6XtpWsDataRange",
    "Session.wsEnd": "xl6XtpWsEnd",
    "Session.wsWrite": "xl6XtpWsWrite",
    "Session.tlsPolicyInit": "xl6XtpTlsPolicyInit",
    "OutputView.writeTcp": "xl6XtpWriteTcp",
    "OutputView.writeTls": "xl6XtpWriteTls",
    "Session.drainTcp": "xl6XtpDrainTcp",
    "Session.drainTls": "xl6XtpDrainTls",
    "OutputView.writeRudp": "xl6XtpWriteRudp",
    "Session.drainRudp": "xl6XtpDrainRudp",
    "Session.lastWrite": "xl6XtpSessionWritten",
    "Session.drive": "xl6XtpSessionDrive",
    "Session.close": "xl6XtpSessionClose",
    "Session.release": "xl6XtpSessionRelease",
}
TRANSPORT = {"xtpTcpWrite", "xtpTlsWrite", "xtpTlsPolicyInit", "xtpWsBegin", "xtpWsData",
             "xtpWsEnd", "xtpWsWrite", "xtpXrudpWrite"}


def check_batch_projection(line, method, mixed):
    submit = method == "submitBatch"
    write = method == "encodeBatch"
    physical, first = (2, 1) if submit else (3, 2) if write else (1, 1)
    count = (4 if submit else 3) + int(mixed)
    record = "XL6XtpItem" if submit else "XL6XtpPacket"
    path = ""
    if mixed:
        path = "Item." if submit else "Packet."
        record += "Params"
    tags = ["@no_raise"]
    if not submit:
        tags.append('@c_span(0,"void*","size_t") @c_ref(1)' if write else "@c_ref(0)")
    tags.extend([
        f'@c_array_group({physical},{first},{count},"size_t",{first+count})',
        f'@c_array_record({physical},"{record}")',
        f'@c_array_field({physical},"{path}{"Message" if submit else "Header"}",0,"value")',
        f'@c_array_span_field({physical},"{path}Name.Data","{path}Name.Size",1,"const uint8_t*","size_t")',
        f'@c_array_span_field({physical},"{path}Body.Data","{path}Body.Size",2,"const uint8_t*","size_t")',
    ])
    if submit:
        tags.append(f'@c_array_field({physical},"{path}Options",3,"value")')
    args = ("uint64 nowUs, array<Message> messages" if submit else
            ("Buffer output, " if write else "") + "CodecConfig config, array<Header> packets")
    args += ", array<bytes> names, array<bytes> bodies"
    if submit:
        args += ", array<SubmitOptions> options"
    if mixed:
        a, b, start = physical + 2, physical + 4, first + count + 1
        tags.extend([
            f'@c_array_field({physical},"Params",{count-1},"value")',
            f'@c_array_group({a},{start},1,"size_t",{start+1})',
            f'@c_array_record({a},"xbytesview")',
            f'@c_array_span_field({a},"Data","Size",0,"const uint8_t*","size_t")',
            f'@c_array_group({b},{start+2},2,"size_t",{start+4})',
            f'@c_array_record({b},"xtpfield")',
            f'@c_array_span_field({b},"Key.Data","Key.Size",0,"const char*","size_t")',
            f'@c_array_span_field({b},"Value.Data","Value.Size",1,"const uint8_t*","size_t")',
        ])
        method += "Params"
        args += (", array<ParamRange> params, int count, array<bytes> values, int valueCount,"
                 " array<bytes> keys, array<bytes> fields, int fieldCount=-1")
    else:
        args += ", int count=-1"
    tags.append(f"@c_outputs(-1,{physical + (6 if mixed else 2)})")
    result = "(c_int,Operations)" if submit else "(c_int, c_size)"
    if not line.endswith(f"{' '.join(tags)} func {method}({args}) as {result}"):
        raise ValueError(f"invalid XTP batch projection for {method}")


def language_mapping(table, source):
    if source.splitlines()[:2] != ["import xws", "import xrudp"]:
        raise ValueError("missing XTP peer imports")
    constants, methods = {}, {}
    signed = {"xtpresult", "xtpstatus", "xtpparamresult"}
    for native, owner in (("const xtpframeview*", "FrameView"), ("XL6XtpIterator*", "ParamIterator")):
        declaration = f'export extern "{native}" class {owner} @header("xlang_xtp_codec.h") @lifetime("callback")'
        if source.splitlines().count(declaration) != 1:
            raise ValueError(f"expected one callback-scoped {owner}")
    if source.count('export extern "XL6XtpParamRange" struct ParamRange @header("xlang_xtp_codec.h")\n'
                    '    c_uint Kind\n    c_size Offset\n    c_size Count\nend') != 1:
        raise ValueError("invalid XTP batch parameter range")
    required = [
        'import "xrudp" as rudp',
        'import "xws" as ws',
        'export extern "XL6XtpWsInput" struct WsInput @header("xlang_xtp_session.h")',
        'export extern "XL6XtpTlsPolicy" struct TlsPreferences @header("xlang_xtp_session.h")',
        'export extern "XL6XtpReader*" class Reader @header("xlang_xtp_reader.h") '
        '@lifetime("owned") @policy("xl6XtpReaderPolicy")',
        'export extern "xtpreader*" class ReaderView @header("xlang_xtp_reader.h") @lifetime("callback")',
        'export typedef ReaderFrame = func(ReaderView,FrameView) as c_uint',
        'export typedef ReaderDrop = func(ReaderView,c_int)',
        'export extern "const xtpoutput*" class OutputView @header("xlang_xtp_session.h") @lifetime("callback")',
        'export extern "size_t*" class Accepted @header("xlang_xtp_session.h") @lifetime("callback")',
        'export typedef Writer = func(OutputView,Accepted) as c_int',
        'export extern "const xtpfault*" class FaultView @header("xlang_xtp_session.h") @lifetime("callback")',
        'export extern "const xtpmessageview*" class MessageView @header("xlang_xtp_session.h") @lifetime("callback")',
        'export extern "const xtpcompletion*" class CompletionView @header("xlang_xtp_session.h") @lifetime("callback")',
        'export extern "xtpsession*" class SessionView @header("xlang_xtp_session.h") @lifetime("callback")',
        'export typedef MessageHandler = func(SessionView,MessageView) as Decision',
        'export typedef CompletionHandler = func(SessionView,CompletionView)',
        'export typedef FaultHandler = func(SessionView,FaultView)',
        'export extern "XL6XtpSession*" class Session @header("xlang_xtp_session.h") @lifetime("owned") @policy("xl6XtpSessionPolicy")',
    ]
    if any(source.splitlines().count(line) != 1 for line in required):
        raise ValueError("invalid XTP lifetime or handler type")
    owner_class = None
    for row in source.splitlines():
        line = row.strip()
        if line.startswith("export const "):
            match = re.fullmatch(r"export const (c_int|c_uint) (XTP_\w+) = (-?\d+)", line)
            if not match:
                raise ValueError(f"invalid XTP constant {line}")
            kind, key, value = match.groups()
            owner = table["enumerators"][key][0]["owner"] if key in table["enumerators"] else None
            if key in constants or kind != ("c_int" if owner in signed else "c_uint"):
                raise ValueError(f"invalid XTP constant type or duplicate {line}")
            constants[key] = int(value)
        owner = re.match(r'export (?:extern "[^"]+" )?class (\w+)', line)
        if owner:
            owner_class = owner[1]
        elif line == "end":
            owner_class = None
        if line.startswith(("static extern ", "extern ")):
            if owner_class is None:
                for target in ("Reader", "Session"):
                    rollback = (f'extern "xl6Xtp{target}Rollback" @header("xlang_xtp_{target.lower()}.h") '
                                f'@no_raise @nonblocking @c_result("local_drop") func _drop{target}({target} {target.lower()})')
                    if line == rollback:
                        methods.setdefault((None, "_drop" + target, "xl6Xtp" + target + "Rollback"), []).append(line)
                        break
                else:
                    raise ValueError(f"unexpected XTP helper {line}")
                continue
            prefix = (r'static extern "(\w+)" @header\("xlang_xtp_codec\.h"\)'
                      if line.startswith("static ") and owner_class not in ("Reader", "Session") else
                      r'static extern "(\w+)"' if line.startswith("static ") else r'extern "(\w+)"')
            match = re.fullmatch(prefix + r' @no_raise .*?func (\w+)\(.*', line)
            if not match:
                raise ValueError(f"invalid XTP method {line}")
            symbol, name = match.groups()
            methods.setdefault((owner_class, name, symbol), []).append(line)
    if constants.keys() != table["macros"].keys() | table["enumerators"].keys():
        raise ValueError("unexpected XTP constants")

    def take(member, entry, count=1):
        if member in SCOPED:
            entry = SCOPED[member]
            owner, name = member.split(".")
        else:
            owner, name = ("Delivery" if entry in INLINE else "Codec"), member
        lines = methods.pop((owner, name, entry), [])
        if len(lines) != count:
            raise ValueError(f"unexpected XTP overloads for {member}")
        if member == "visit" or member.endswith(".params"):
            slot = 2 if member == "visit" else 0
            tag = f'@c_sync_callback({slot},-1,0,"last","xlang_xtp_codec.h")'
            if any(tag not in row for row in lines):
                raise ValueError(f"missing synchronous visitor for {member}")
        if count == 2 and member not in ("Session.drain", "Session.drainTcp", "Session.drainTls", "Session.drainRudp"):
            param = "data" if member.startswith("Session.ws") else "input"
            inputs = {kind for row in lines for kind in re.findall(r"\b(bytes|Buffer) " + param, row)}
            if inputs != {"bytes", "Buffer"}:
                raise ValueError(f"wrong XTP input pair for {member}")
        return lines

    for target in ("Reader", "Session"):
        if len(methods.pop((None, "_drop" + target, "xl6Xtp" + target + "Rollback"), [])) != 1:
            raise ValueError(f"missing or duplicate {target} rollback")
    mapping = {}
    for symbol, names in MAPPING.items():
        signatures = []
        for name in names:
            entry = symbol if symbol == "xtpCodecConfigInit" else "xl6Xtp" + name[0].upper() + name[1:]
            dual = name in ("decode", "paramAt", "paramFind", "visit", "Reader.input", "Reader.inputRange",
                            "Session.input", "Session.inputRange", "Session.drain", "Session.drainTcp",
                            "Session.drainTls", "Session.drainRudp",
                            "Session.wsData", "Session.wsDataRange")
            signatures.extend(take(name, entry, 2 if dual else 1))
        mapping[symbol] = dict(c=single(table["functions"][symbol]), language=signatures)
    if '@c_output(1,1) func tlsPolicyInit(bool chachaOnly=false) as TlsPreferences' not in mapping["xtpTlsPolicyInit"]["language"][0]:
        raise ValueError("invalid XTP TLS policy")
    if ('@c_outputs(-1,3) func wsBegin(WsInput cursor, c_uchar opcode) as (c_int,WsInput)'
            not in mapping["xtpWsBegin"]["language"][0]
            or '@c_outputs(-1,3,4) func wsEnd(WsInput cursor, uint64 nowUs) as (c_int,WsInput,ReadProgress)'
            not in mapping["xtpWsEnd"]["language"][0]):
        raise ValueError("invalid XTP WebSocket cursor")
    if mapping["xtpWsWrite"]["language"] != [
        'static extern "xl6XtpWsWrite" @no_raise @c_ref(1) @c_span(2,"const void*","size_t") '
        '@c_outputs(-1,4) func wsWrite(ws.ConnectionView connection, OutputInfo info, bytes data) as (c_int,c_size)'
    ]:
        raise ValueError("invalid XTP WebSocket connection or offer")
    for line in mapping["xtpWsData"]["language"]:
        index = 7 if "func wsDataRange(" in line else 5
        if ('@c_span(1,"const void*","size_t")' not in line or f"@c_outputs(-1,{index})" not in line
                or "WsInput cursor" not in line or not line.endswith("as (c_int,ReadProgress)")):
            raise ValueError("invalid XTP WebSocket progress")
    for kind in ("Tcp", "Tls"):
        if mapping[f"xtp{kind}Write"]["language"] != [
            f'extern "xl6XtpWrite{kind}" @no_raise func write{kind}({kind}Stream transport, Accepted accepted) as c_int',
            f'extern "xl6XtpDrain{kind}" @no_raise @c_null(3,"const xtpwritebudget*") @c_outputs(-1,5) '
            f'func drain{kind}(c_uint lane, {kind}Stream transport, uint64 nowUs) as (c_int,WriteProgress)',
            f'extern "xl6XtpDrain{kind}" @no_raise @c_ref(2) @c_outputs(-1,5) '
            f'func drain{kind}(c_uint lane, {kind}Stream transport, WriteBudget budget, uint64 nowUs) as (c_int,WriteProgress)',
        ]:
            raise ValueError(f"invalid XTP {kind} owner, writer or budget")
    write, *turns = mapping["xtpXrudpWrite"]["language"]
    if ("uint64 nowUs, Accepted accepted) as c_int" not in write
            or any("rudp.Session transport, c_uint streamID, c_uint channelID" not in v for v in [write, *turns])
            or any("@c_outputs(-1,7)" not in v for v in turns)
            or sum("@c_ref(4)" in v for v in turns) != 1
            or sum('@c_null(5,"const xtpwritebudget*")' in v for v in turns) != 1):
        raise ValueError("invalid XTP XRUDP owner, writer or budget")
    session_create = mapping["xtpCreate"]["language"][0]
    for tag in ('@c_ref(0)', '@c_pack(1,"XL6XtpEvents",1,3)', '@c_pack_callback_group(1,"Data",2)',
                '@c_result("owned_view")', '@factory(3,0,_dropSession)'):
        if session_create.count(tag) != 1:
            raise ValueError(f"invalid XTP session factory {tag}")
    for slot, role in enumerate(("OnMessage", "OnComplete", "OnFault"), 1):
        if (f'@c_pack_field(1,"{role}",{slot},"owned_callback")' not in session_create
                or f'@c_owned_callback({slot},-1,"XL6XtpReaderOwner",0)' not in session_create):
            raise ValueError(f"wrong XTP session callback {role}")
    for symbol, method, shape in (
        ("xtpParamAt", "paramAt", "@c_outputs(-1,2) func paramAt(c_size index) as (c_int,Span)"),
        ("xtpParamFind", "paramFind", "@c_bytes_view(0) @c_outputs(-1,2) func paramFind(bytes key) as (c_int,Span)"),
        ("xtpParams", "params", "func params(ParamVisitor visit)"),
    ):
        for line in mapping[symbol]["language"][-3:]:
            if not line.endswith(shape):
                raise ValueError(f"invalid XTP view {method}")
    for symbol, slot, method in (("xtpSubmit", 6, "submit"), ("xtpReply", 5, "reply")):
        for i, line in enumerate(mapping[symbol]["language"]):
            columns = i % 3
            variant = ("", "Array", "Table")[columns]
            args = ("Message message, bytes name, bytes body, SubmitOptions options, uint64 nowUs"
                    if method == "submit" else "RequestToken request, c_int status, bytes body, uint64 nowUs")
            tags = ("@c_ref(0) @c_bytes_view(1) @c_bytes_view(2) @c_ref(3)"
                    if method == "submit" else "@c_bytes_view(2)")
            if columns:
                tags += f' @c_array_group({slot},{slot-1},{columns},"size_t",{slot-1+columns})'
                if columns == 1:
                    tags += (f' @c_array_record({slot},"xbytesview")'
                             f' @c_array_span_field({slot},"Data","Size",0,"const uint8_t*","size_t")')
                else:
                    tags += (f' @c_array_record({slot},"xtpfield")'
                             f' @c_array_span_field({slot},"Key.Data","Key.Size",0,"const char*","size_t")'
                             f' @c_array_span_field({slot},"Value.Data","Value.Size",1,"const uint8_t*","size_t")')
                    args += ", array<bytes> keys"
                args += ", array<bytes> values, int limit=-1"
            result = "c_int"
            if method == "submit":
                tags += f" @c_outputs(-1,{8 if columns else 6})"
                result = "(c_int,OperationToken)"
            if not line.endswith(f"@no_raise {tags} func {method}{variant}({args}) as {result}"):
                raise ValueError(f"invalid XTP session parameter mapping for {method}{variant}")
    for symbol, method in (("xtpEncode", "encodeBatch"), ("xtpEncodeSize", "encodeSizeBatch")):
        plain, mixed = mapping[symbol]["language"][-2:]
        check_batch_projection(plain, method, False)
        check_batch_projection(mixed, method, True)
    for i, line in enumerate(mapping["xtpSubmitBatch"]["language"]):
        check_batch_projection(line, "submitBatch", i >= 2)
    drains = mapping["xtpDrain"]["language"][:2]
    if (any('@c_sync_callback(1,-1,-4,"first","xlang_xtp_session.h")' not in line
            or '@c_outputs(-1,6)' not in line for line in drains)
            or sum('@c_ref(2)' in line for line in drains) != 1
            or sum('@c_null(4,"const xtpwritebudget*")' in line for line in drains) != 1):
        raise ValueError("invalid XTP drain callback or budget")
    if '@c_output_view(4,"bytes")' not in mapping["xtpOutput"]["language"][0]:
        raise ValueError("missing XTP output conversion")
    reader_create = mapping["xtpReaderCreate"]["language"][0]
    for tag in ('@c_ref(0)', '@c_pack(1,"XL6XtpReaderEvents",1,2)', '@c_pack_callback_group(1,"Data",2)',
                '@c_pack_field(1,"Frame",1,"owned_callback")', '@c_pack_field(1,"Drop",2,"owned_callback")',
                '@c_owned_callback(1,-1,"XL6XtpReaderOwner",0)', '@c_owned_callback(2,-1,"XL6XtpReaderOwner",0)',
                '@c_result("owned_view")', '@factory(3,0,_dropReader)',
                'func open(ReaderConfig config, ReaderFrame frame, ReaderDrop? drop=null) as Reader'):
        if reader_create.count(tag) != 1:
            raise ValueError(f"invalid XTP reader factory {tag}")
    for line in mapping["xtpReaderInput"]["language"]:
        index = 7 if "func inputRange(" in line else 5
        if (f"@c_outputs(-1,{index})" not in line or '@c_span(0,"const void*","size_t")' not in line
                or not line.endswith("as (c_int,ReadProgress)")):
            raise ValueError("invalid XTP reader progress")
    if "@c_output(1)" not in take("Reader.lastProgress", None)[0]:
        raise ValueError("invalid XTP reader progress helper")
    for owner in ("FrameView", "MessageView", "CompletionView"):
        line = take(owner + ".slice", None)[0]
        if not line.endswith('@c_ref(0) @c_output(2,1) @c_output_view(2,"bytes") func slice(Span part) as bytes'):
            raise ValueError(f"invalid XTP slice for {owner}")
    for symbol, name in INLINE.items():
        mapping[symbol] = dict(c=single(table["inline"][symbol]), language=take(name, symbol))
    for kind, helper in (("bytes", "xl6XtpSlice"), ("Buffer", "xl6XtpBufferSlice")):
        if f"func slice({kind} input, Span part)" not in take("slice", helper)[0]:
            raise ValueError(f"wrong XTP slice input for {kind}")
    if methods:
        raise ValueError("unexpected XTP methods")
    return mapping, constants


def probe(table, constants):
    code = declaration_probe(table, constants, include='#include "xlang_xtp.h"', api="XTP_API")
    for name, entries in table["inline"].items():
        signature = single(entries).removeprefix("static inline ")
        if signature.count(name + "(") != 1:
            raise ValueError(f"unexpected inline declaration {name}")
        code += "extern " + signature.replace(name + "(", "expected_" + name + "(") + ";\n"
        code += f"TYPE(__typeof__(&{name}), __typeof__(&expected_{name}));\n"
    for key, (record,) in table["records"].items():
        if record["kind"] == "enum":
            expected = "int" if key in {"xtpresult", "xtpstatus", "xtpparamresult"} else "unsigned int"
            code += f"TYPE({key}, {expected});\n"
    return code + "TYPE(int32_t, int);\nTYPE(uint32_t, unsigned int);\n"

def negative_tests(flags, out, env, source):
    changes = {
        "output": ("xtpframeview* Frame);", "xtpframeview** Frame);"),
        "callback": ("xtpresult (*expected_xtpwriteproc)", "void (*expected_xtpwriteproc)"),
        "token": ("uint64_t _Opaque[4];", "uint64_t _Opaque[3];"),
        "union": ("union { uint32_t ID;", "union { int32_t ID;"),
        "result": ("expected_XTP_E_ARGUMENT=-1,", "expected_XTP_E_ARGUMENT=-2,"),
        "inline": ("expected_xtpReject(int32_t status)", "expected_xtpReject(uint32_t status)"),
    }
    results = {}
    for name, (before, after) in changes.items():
        if before not in source:
            raise ValueError(f"review {name} negative probe")
        path, log = out / (name + ".c"), out / (name + ".log")
        write_text(path, source.replace(before, after, 1))
        proc = subprocess.run([*flags, "-fsyntax-only", path], cwd=out, env=env, capture_output=True, timeout=90)
        log.write_bytes(proc.stdout + proc.stderr)
        if not proc.returncode or b"static assertion failed" not in proc.stderr:
            raise ValueError(f"missing static assertion for {name}")
        results[name] = dict(sourceSha256=sha256(path), diagnosticSha256=sha256(log))
    return results


def check_object(obj, out, env, exports, peer_symbols, host):
    names = run(["nm", "-g", obj], out, env)
    defined = set(re.findall(r"^\w+\s+T\s+(\w+)$", names, re.M))
    internal = {s for s in defined if s.startswith("xtp__")}
    imports = set(re.findall(r"^\s*U\s+(?:__imp_)?(\w+)$", names, re.M))
    api = {s for s in imports if s.startswith(("xrt", "xtp"))}
    if (defined - internal != exports or not peer_symbols <= api or peer_symbols & host
            or api - peer_symbols - host or len(internal) != (2 if len(exports) == 8 else 12)):
        raise ValueError(f"unexpected XTP object surface for {obj.name}")
    return dict(exports=sorted(exports), internal=sorted(internal), resident=sorted(api - peer_symbols),
                peers=sorted(peer_symbols), other=sorted(imports - api), sha256=sha256(obj))


def audit(xrt, sdk, out):
    out.mkdir(parents=True)
    lock = json.loads(BASELINE.read_bytes())
    ref = lock["revision"]
    index = json.loads(DEFAULT_OUT.read_bytes())
    products = lock["products"]
    desc = products["xtp"]["declarationHeader"]
    paths = ["single/xrt.h", desc["path"], "extlibs/xtp/include/xtp/features.h", "LICENSE"]
    paths.extend(products[p]["implementationHeader"]["path"] for p in PEERS)
    paths.extend(item["path"] for item in products["xtp"]["licenses"])
    blobs = read_blobs(xrt, ref, paths)
    inputs = {k: hashlib.sha256(v).hexdigest() for k, v in blobs.items()}
    for item in [desc, lock["rootLicense"], *products["xtp"]["licenses"]]:
        if inputs[item["path"]] != item["sha256"]:
            raise ValueError("stale XTP declaration or license")
    table = dict(product="xtp", revision=ref, header=desc, **inventory(blobs[desc["path"]].decode("utf8")))
    inv = out / "inventory.json"
    inv.write_bytes(render(table))
    if index["revision"] != ref or sha256(inv) != index["products"]["xtp"]["inventorySha256"]:
        raise ValueError("stale XTP declaration inventory")
    headers, deps = {}, []
    for name in PEERS:
        pkg = BINDINGS / name
        data = json.loads((pkg / "xlang.package.json").read_bytes())
        path = f"vendor/{name}.h"
        spec = products[name]["implementationHeader"]
        if sha256(pkg / path) != spec["sha256"] or inputs[spec["path"]] != spec["sha256"]:
            raise ValueError(f"wrong {name} implementation")
        if name != "xtp":
            deps.append({k: data[k] for k in ("name", "version", "abiVersion")})
            paths = [path, "vendor/LICENSE", f"include/xlang_{name}.h"]
            headers[name] = dict(modules=data["artifact"]["xrtModules"], files={p: sha256(pkg / p) for p in paths})
    if (data["name"] != "xtp" or data["version"] != "3.0.0" or data["abiVersion"] != "1"
            or data["dependencies"] != deps or sha256(PACKAGE / "vendor/LICENSE") != inputs["LICENSE"]):
        raise ValueError("unexpected XTP package metadata")
    features = blobs["extlibs/xtp/include/xtp/features.h"].decode("utf8")
    modules = re.findall(r"^#define (XRT_MODULE_\w+)", features, re.M)
    if data["artifact"]["xrtModules"] != modules:
        raise ValueError("stale XTP Core modules")
    source = PACKAGE / "src/codec.xl"
    reader = PACKAGE / "src/reader.xl"
    session = PACKAGE / "src/session.xl"
    if (data["artifact"]["xlSources"] != ["src/codec.xl", "src/reader.xl", "src/session.xl"]
            or data["artifact"].get("cSourceGroups") != [TLS_GROUP]
            or data["artifact"].get("runtimeSymbols") != ["xl6ForeignTcpVisitV1"]
            or data["artifact"]["cSources"] != ["native/xtp.c", "native/codec.c", "native/reader.c",
                                                "native/session.c", "native/tcp.c"]):
        raise ValueError("unexpected XTP source set")
    mapping, constants = language_mapping(table, source.read_text(encoding="utf8") + "\n" +
                                          reader.read_text(encoding="utf8") + "\n" + session.read_text(encoding="utf8"))
    abi = out / "abi.c"
    code = probe(table, constants)
    write_text(abi, code)
    env = dict(os.environ, LC_ALL="C")
    flags = ["gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror"]
    selected = sorted(set(modules).union(*(v["modules"] for v in headers.values())))
    full = [*flags, *("-D" + m for m in selected)]
    for name in PEERS:
        full.extend(["-I", BINDINGS / name / "include"])
    host = ROOT / "src/runtime/xl6_host_xrt_symbols.h"
    catalog = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", host.read_text(encoding="utf8"), re.M))
    exports = set(table["functions"])
    sets = {"full": exports, "core": exports - TRANSPORT, "codec": set(CODEC)}
    if [len(e) for e in sets.values()] != [42, 34, 8]:
        raise ValueError("unexpected XTP public declarations")
    upstream = out / "upstream"
    upstream.mkdir()
    (upstream / "xrt.h").write_bytes(blobs["single/xrt.h"])
    for mode, module in (("core", "XTP"), ("codec", "XTP_CODEC")):
        write_text(out / (mode + ".c"), f'#include <xrt.h>\n#define XTP_MODULE_{module}\n'
                   '#define XTP_IMPLEMENTATION\n#include "xtp.h"\n')
    objects = {}
    for target, include in (("upstream", upstream), ("sdk", sdk)):
        common = [*full, "-I", include]
        run([*common, "-fsyntax-only", abi], out, env)
        if target == "sdk":
            negative = negative_tests(common, out, env, code)
        for mode, public in sets.items():
            obj = out / f"{target}-{mode}.o"
            if mode == "full":
                command = [*common, "-c", PACKAGE / "native/xtp.c"]
                peers = set().union(*LINK.values())
            else:
                command = [*flags, "-DXRT_MODULE_RANDOM_SECURE", "-I", include, "-I", PACKAGE / "vendor",
                           "-c", out / (mode + ".c")]
                peers = set()
            run([*command, "-o", obj], out, env)
            proof = check_object(obj, out, env, public, peers, catalog)
            if len(proof["resident"]) != {"full": 11, "core": 3, "codec": 0}[mode]:
                raise ValueError(f"unexpected {mode} host imports")
            if target == "sdk":
                for field in ("resident", "internal", "peers", "exports"):
                    if proof[field] != objects["upstream-" + mode][field]:
                        raise ValueError(f"the SDK changed {mode} {field}")
            objects[target + "-" + mode] = proof
    fields = {k: [] if row["kind"] == "enum" else [p for p, _ in field_layout(row["fieldDeclarations"])]
              for k, (row,) in table["records"].items()}
    report = dict(revision=ref, inputs=inputs, inventorySha256=sha256(inv), headers=headers,
                  implementationSha256=sha256(PACKAGE / "vendor/xtp.h"), sdkSha256=sha256(sdk / "xrt.h"),
                  linkDependencies=LINK, objects=objects, codec=objects["sdk-full"], codecFields=fields,
                  probeSha256=sha256(abi), negative=negative, constants=constants, mapping=mapping,
                  unmapped=sorted(exports - MAPPING.keys()), sourceSha256=sha256(source),
                  readerSourceSha256=sha256(reader), sessionSourceSha256=sha256(session))
    write_text(out / "report.json", json.dumps(report, indent=2, sort_keys=True) + "\n")
    return report


def check_installed(root):
    for name in PEERS:
        pkg, original = root / name, BINDINGS / name
        artifacts(pkg)
        for path in (f"vendor/{name}.h", "vendor/LICENSE"):
            if sha256(pkg / path) != sha256(original / path):
                raise ValueError(f"wrong {name} input {path}")
    dynamic = json.loads((root / "xtp/xlang.package.json").read_bytes())["artifact"]
    static_root = root / "xtp/native/static"
    static = json.loads((static_root / "xlang.package.json").read_bytes())["artifact"]
    if (dynamic.get("cSourceGroups") != [TLS_GROUP] or
            static.get("cSourceGroups") != [dict(TLS_GROUP, source="tls.c")] or
            any(item.endswith("tls.c") for variant in (dynamic, static) for item in variant["cSources"]) or
            sha256(static_root / "tls.c") != sha256(PACKAGE / TLS_GROUP["source"])):
        raise ValueError("stale or eager XTP TLS adapter")
    for adapter in ("native/codec.c", "native/reader.c", "native/session.c", "native/tcp.c", TLS_GROUP["source"]):
        if sha256(PACKAGE / adapter) != sha256(root / "xtp" / adapter):
            raise ValueError(f"stale xtp adapter {adapter}")
    for folder in ("examples", "include", "src"):
        for path in (PACKAGE / folder).rglob("*"):
            if path.is_file() and path.name != ".gitattributes" and sha256(path) != sha256(root / "xtp" / path.relative_to(PACKAGE)):
                raise ValueError(f"stale xtp file {path}")


def check_tls_group(inputs, expected):
    members = [item for item in inputs["files"] if Path(item["path"]).name == "tls.c"
               and "xtp" in Path(item["path"]).parts]
    if len(members) != int(expected) or (expected and members[0]["sha256"] != sha256(PACKAGE / TLS_GROUP["source"])):
        raise ValueError("missing, stale, duplicate or unexpected XTP TLS source")


def check_tls_selection(out):
    cases = json.loads((out / "report.json").read_bytes())["cases"]
    for name in ("tls_stream", "tls_transport", "tcp", "tcp_stream", "tls_policy", "tls_preferences"):
        variants = cases[name]["standalone"]
        if not variants:
            raise ValueError(f"missing standalone build for {name}")
        for variant, record in variants.items():
            inputs = out / name / variant / "inputs.json"
            if sha256(inputs) != record["inputsSha256"]:
                raise ValueError(f"changed standalone inputs for {name} {variant}")
            check_tls_group(json.loads(inputs.read_bytes()), name in ("tls_stream", "tls_transport"))


def check(xl, out, source, *, ws_client=False):
    if not source:
        check_installed(xl.parent / "extlibs")
    lessons = PACKAGE / "examples"
    if {f.relative_to(lessons).with_suffix("").as_posix() for f in lessons.rglob("*.xl")} != EXAMPLES.keys() | WS_EXAMPLES.keys():
        raise ValueError("missing xtp example or expectation")
    if ws_client:
        if not source:
            fixture = Path("xws-client/examples/loopback_peer.xl")
            if sha256(BINDINGS / fixture) != sha256(xl.parent / "extlibs" / fixture):
                raise ValueError("stale XWS client fixture")
        verify(xl, out, source, 420, source_root=PACKAGE, peers=WS_PEERS, contracts=WS_CONTRACTS,
               examples=WS_EXAMPLES, check_binding=False)
        return
    verify(xl, out, source, 420, source_root=PACKAGE, peers=PEERS, contracts=CONTRACTS,
           examples=EXAMPLES, native_controls=CONTROLS)
    check_tls_selection(out)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source", action="store_true")
    parser.add_argument("--ws-client", action="store_true", help="run only the optional XWS client integration")
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve(), args.source, ws_client=args.ws_client)
