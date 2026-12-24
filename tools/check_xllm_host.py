"""Verify both model inventories, native definitions and direct language declarations."""

from functools import partial
import hashlib
import json
import os
import re
import subprocess

from check_xjwt import ROOT, run, sha256
from inventory_xrt_extlibs import BASELINE, DEFAULT_OUT, inventory, render
from snapshot_xrt_extlibs import read_blobs
from stage_xjwt_dynamic import undefined_symbols, write_text, xrt_imports
from xrt_declaration_probe import declaration_probe, field_layout, single


BINDINGS = ROOT / "lib/bindings"
HOST = ROOT / "src/runtime/xl6_host_xrt_symbols.h"
PRODUCTS = ("xllm", "xllm-session")
CLOCK = "extlibs/xllm/src/internal/xllm_time.h"
SHARED = {"xllmEstimateTextTokens", "xllmEstimateMessageTokens"}
NAMES = {
    "xllm": {"ErrorCode": ("xllm_error_code", "code"), "ErrorDomain": ("xllm_error_domain", "domain"),
             "ErrorStage": ("xllm_error_stage", "stage"), "FinishReason": ("xllm_finish", "reason")},
    "xllm-session": {"SessionState": ("xllm_session_state", "state")},
}
VERSION = {"xllm": ("3.2.0", "2"), "xllm-session": ("3.0.0-dev", "3")}


def data_mapping(table, expected, functions):
    fields = {
        "xllm_stream_callbacks": ["void* pUserData", "xllm_event_fn OnEvent"],
        "xllm_wire": ["uint32_t uAttempt", "uint32_t uHttpStatus", "char* sBody", "size_t iBodySize",
                      "size_t iBodyCapacity", "uint32_t uReserved[4]"],
        "xllm_hooks": [
            "bool (*pOnRequest)(xllm_client* pClient, xllm_request* pRequest, void* pUserData)",
            "bool (*pOnRequestBody)(xllm_client* pClient, xllm_wire* pWire, void* pUserData)",
            "bool (*pOnRetry)(xllm_client* pClient, const xllm_diagnostics* pDiagnostics,\n"
            "        uint32_t uNextAttempt, void* pUserData)",
            "bool (*pOnResponseBody)(xllm_client* pClient, xllm_wire* pWire, void* pUserData)",
            "bool (*pOnToolCall)(xllm_client* pClient, xllm_tool_call* pCall,\n"
            "        uint32_t uIndex, void* pUserData)",
            "bool (*pOnResponse)(xllm_client* pClient, xllm_response* pResponse, void* pUserData)",
            "void* pUserData", "uint32_t uReserved[4]",
        ],
        "xllm_usage": ["uint64_t uInputTokens", "uint64_t uOutputTokens", "uint64_t uTotalTokens",
                       "uint64_t uCachedInputTokens", "uint64_t uCacheWriteTokens", "uint64_t uReasoningTokens"],
        "xllm_stats": ["xllm_usage tUsage", "uint64_t uConnectMs", "uint64_t uFirstByteMs", "uint64_t uFirstTokenMs",
                       "uint64_t uTotalMs", "double fOutputTokensPerSec", "uint64_t uRequestBytes",
                       "uint64_t uResponseBytes", "uint32_t uAttempts", "bool bReusedConnection"],
        "xllm_block": ["xllm_block_kind eKind", "char* sText", "size_t iToolIndex", "char* sNative"],
        "xllm_response": [
            "char* sId", "char* sModel", "char* sContent", "char* sReasoningContent", "char* sRefusal",
            "char* sFinishReason", "xllm_finish eFinish", "char* sRequestId", "xllm_block* pBlocks",
            "size_t iBlockCount", "xllm_tool_call* pToolCalls", "size_t iToolCallCount", "size_t iToolCallCap",
            "xllm_usage tUsage", "uint32_t uHttpStatus", "xllm_diagnostics tDiagnostics", "xllm_stats tStats",
            "char* sResponsesReplay",
        ],
        "xllm_client_config": [
            "const char* sBaseUrl", "const char* sApiKey", "const char* sModel", "const char* sReasoningEffort",
            "const char* sUserAgent", "uint32_t uMaxOutputTokens", "uint32_t uTimeoutMs", "uint32_t uIdleTimeoutMs",
            "uint32_t uMaxAttempts", "uint32_t uRetryBaseDelayMs", "uint32_t uRetryMaxDelayMs",
            "uint32_t uMaxIdleConnections", "xnetengine* pNetEngine", "bool bVerifyPeer", "const char* sCaPem",
            "xx509store* pX509Store", "xllm_provider eProvider", "const xllm_model_profile* pModelProfile",
            "xllm_proxy_kind eProxyKind", "const char* sProxyHost", "uint16_t uProxyPort", "const char* sProxyUser",
            "const char* sProxyPass", "const char* sProxyBypass", "uint32_t uMaxHttpHeadBytes",
            "uint32_t uMaxResponseBodyBytes", "uint32_t uMaxSseLineBytes", "uint32_t uMaxSseEventBytes",
        ],
        "xllm_error": [
            "xllm_error_code eCode", "int32_t iTransportStatus", "int32_t iHttpStatus", "char sMessage[512]",
            "char sProviderMessage[2048]", "char sProviderCode[64]", "char sProviderType[64]",
            "char sRequestId[160]", "xllm_diagnostics tDiagnostics", "xllm_error_cause tCause",
        ],
        "xllm_error_cause": [
            "uint32_t Size", "uint32_t Version", "xllm_error_domain eDomain", "xllm_error_stage eStage",
            "int32_t iRuntimeKind", "int32_t iRuntimeCode", "int32_t iSystemCode", "char sOperation[48]",
            "char sMessage[192]",
        ],
        "xllm_diagnostics": [
            "uint32_t uAttemptCount", "uint32_t uMaxAttempts", "uint32_t uRetryAfterMs", "bool bRetryable",
            "bool bRetryExhausted", "bool bResponseStarted", "bool bModelDataDelivered",
            "bool bReusedConnection", "bool bContextAttached", "bool bToolCallDropped",
            "int32_t iTransportStatus", "int32_t iSystemError", "uint64_t uStartedMs",
            "uint64_t uConnectedMs", "uint64_t uRequestSentMs", "uint64_t uFirstByteMs",
            "uint64_t uFirstTokenMs", "uint64_t uHeadersMs", "uint64_t uCompletedMs",
            "uint64_t uConnectDurationMs", "uint64_t uTimeToFirstByteMs", "uint64_t uTransferDurationMs",
            "uint64_t uTotalDurationMs", "uint64_t uRequestBytes", "uint64_t uResponseBodyBytes",
            "uint64_t uContextDeadlineMs", "uint64_t uEffectiveTimeoutMs", "char sTransportError[32]",
            "char sTransportPhase[32]", "char sContextStatus[32]", "char sDialect[24]",
            "bool bIdempotencyKeyPresent",
        ],
        "xllm_model_profile": [
            "const char* sId", "const char* sModel", "xllm_provider eProvider",
            "xllm_capability_flags uCapabilities", "xllm_window_mode eWindowMode",
            "uint64_t uContextWindowTokens", "uint64_t uMaxInputTokens", "uint32_t uMaxOutputTokens",
            "uint32_t uRecommendedOutputReserveTokens", "uint32_t uRecommendedSummaryTokens",
        ],
        "xllm_tool": ["char* sName", "char* sDescription", "char* sParametersJson", "bool bStrict"],
        "xllm_request": [
            "xllm_message* pMessages", "size_t iMessageCount", "size_t iMessageCap", "xllm_tool* pTools",
            "size_t iToolCount", "size_t iToolCap", "bool* pbMessageBorrowed", "bool* pbToolBorrowed",
            "char* sModel", "char* sReasoningEffort", "char* sNamedTool", "uint32_t uReasoningBudgetTokens",
            "uint32_t uMaxOutputTokens", "double fTemperature", "bool bHasTemperature", "double fTopP",
            "bool bHasTopP", "char* sStop", "bool bParallelToolCalls", "xllm_tool_choice eToolChoice",
            "xllm_json_mode eJsonMode", "bool bStream", "const xllm_header* pExtraHeaders", "size_t iExtraHeaderCount",
            "char* sExtraBodyJson", "xcancel* pCancel", "uint64_t uDeadline", "int64_t iTimeout",
            "const xllm_hooks* pHooks", "void* pStablePrefixOwner", "uint64_t uStablePrefixStamp", "size_t iStableMessages",
            "char sReplayIdentity[65]",
        ],
        "xllm_executor_ctx": [
            "xcancel* pCancel", "uint64_t uDeadline", "uint64_t uRound", "uint64_t uTurn", "uint32_t uReserved[4]",
        ],
        "xllm_executor_result": [
            "char* sContent", "bool bSuccess", "const unsigned char* pImageBytes", "size_t iImageSize",
            "const char* sImageMime", "uint32_t uFlags", "uint32_t uReserved",
        ],
        "xllm_executor": [
            "bool (*pListTools)(void* pUserData, xllm_request* pRequest)",
            "bool (*pExecute)(void* pUserData, const xllm_tool_call* pCall,\n"
            "        const xllm_executor_ctx* pCtx, xllm_executor_result* pResult)",
            "void* pUserData", "uint32_t uAbiVersion", "uint32_t uStructSize", "uint32_t uReserved[2]",
            "xllm_executor_execute_batch_fn pExecuteBatch", "xllm_executor_batch_results_unit_fn pBatchResultsUnit",
        ],
        "xllm_tool_call": ["char* sId", "char* sName", "char* sArgumentsJson"],
        "xllm_part": ["xllm_part_kind eKind", "char* sText", "char* sNativeType", "char* sMediaType",
                      "char* sSourceUrl", "char* sDetail", "uint8_t* pData", "size_t iDataSize"],
        "xllm_message": ["xllm_role eRole", "char* sContent", "char* sReasoningContent", "char* sToolCallId",
                         "xllm_tool_call* pToolCalls", "size_t iToolCallCount", "size_t iToolCallCap",
                         "xllm_part* pParts", "size_t iPartCount", "size_t iPartCap", "char* sNative"],
    }
    for key, members in fields.items():
        if [row["fieldDeclarations"] for row in table["records"][key]] != [members]:
            raise ValueError(f"unexpected {key} fields")

    event = [
        "xllm_event_kind eKind",
        "union { struct { size_t iBlock; const char* sData; size_t iLen; } tText; "
        "struct { size_t iIndex; size_t iBlock; const char* sIdDelta; const char* sNameDelta; "
        "const char* sArgumentsDelta; } tToolCall; "
        "struct { size_t iBlock; xllm_block_kind eKind; bool bEnd; } tBlockMeta; "
        "xllm_usage tUsage; struct { uint32_t uHttpStatus; const char* sRequestId; } tResponse; } as",
    ]
    if [[" ".join(field.split()) for field in row["fieldDeclarations"]]
            for row in table["records"]["xllm_event"]] != [event]:
        raise ValueError("unexpected xllm_event fields")
    if single(table["callbacks"]["xllm_event_fn"]) != (
            "typedef bool (*xllm_event_fn)(void* pUserData, const xllm_event* pEvent);"):
        raise ValueError("unexpected xllm_event_fn signature")

    def remember(symbol, result, types, method, declaration, conversion):
        actual = single(table["functions"][symbol])
        signature = re.fullmatch(r"XRT_API (.+?) " + symbol + r"\((.*)\);", actual, re.S)
        if not signature or signature[1] != result or types != [
            arg.strip().rsplit(" ", 1)[0] for arg in signature[2].split(",")
        ]:
            raise ValueError(f"unexpected source signature {actual}")
        row = dict(method=owner + "." + method, language=declaration, conversion=conversion)
        if symbol in functions:
            functions[symbol].setdefault("overloads", []).append(row)
        else:
            functions[symbol] = dict(c=actual, **row)

    def direct(suffix, types, conversion, declaration):
        symbol = "xllm" + owner + suffix
        remember(symbol, "bool", [ptr, *types], declaration.split("(")[0], declaration, conversion)
        expected.append(f'extern "{symbol}" @no_raise {conversion} func {declaration}')

    def field(member, name, kind="string?"):
        conversion = ' @c_result("cstring")' if kind == "string?" else ""
        expected.append(f'extern "{member}" @c_field{conversion} get {name}() as {kind}')

    for owner in ("Part", "Message"):
        expected.append(f'extern "xllm{owner}Unit" @header("xlang_xllm_data.h") @no_raise @nonblocking '
                        f'@c_result("local_drop") func _drop{owner}({owner} {owner.lower()})')

    text = "const char*"
    for owner, key, enum in (("Part", "kind", "xllm_part_kind"), ("Message", "role", "xllm_role")):
        ptr = "xllm_" + owner.lower() + "*"
        expected.append(f'export extern "{ptr}" class {owner} @header("xlang_xllm_data.h") @lifetime("owned") '
                        f'@policy("xl6Xllm{owner}Policy")')
        expected.append("native point handle")
        factory = f"open(c_uint {key}) as {owner}"
        remember("xllm" + owner + "Init", "void", [ptr, enum], "open", factory, "in-place init, Unit on rollback")
        remember("xllm" + owner + "Unit", "void", [ptr], "close", "close()", "destroy then free holder")
        expected.append(f'static extern "xllm{owner}Init" @no_raise @c_result("owned_view") '
                        f'@factory(0,_drop{owner}) @c_inplace("xllm_{owner.lower()}") func {factory}')
        expected.append('extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()')
        field("e" + key.title(), key, "c_uint")
        if owner == "Part":
            for name in ("Text", "NativeType", "MediaType", "SourceUrl", "Detail"):
                field("s" + name, name[0].lower() + name[1:])
            field("iDataSize", "dataSize", "c_size")
            expected.append('extern "xl6XllmPartData" @no_raise @c_const(0) @c_output(1) '
                            '@c_output_view(1,"bytes") func data() as bytes')
            direct("SetText", [text], "@c_cstr(0)", "setText(string text) as bool")
            for kind in ("Image", "Audio", "File"):
                direct("Set" + kind + "Data", ["const void*", "size_t", text],
                       '@c_span(0,"const void*","size_t") @c_cstr(1)',
                       f"set{kind}Data(bytes data, string mediaType) as bool")
                if kind == "Image":
                    direct("SetImageUrl", [text, text], "@c_cstr(0) @c_cstr(1)",
                           "setImageUrl(string url, string mediaType) as bool")
                    direct("SetImageUrl", [text, text], '@c_cstr(0) @c_null(2,"const char*")',
                           "setImageUrl(string url) as bool")
            direct("SetNative", [text, text], "@c_cstr(0) @c_cstr(1)", "setNative(string nativeType, string json) as bool")
        else:
            field("sContent", "content")
            field("sReasoningContent", "reasoningContent")
            field("sToolCallId", "toolCallId")
            field("sNative", "nativeJson")
            field("iPartCount", "partCount", "c_size")
            field("iToolCallCount", "toolCallCount", "c_size")
            for key in ("PartKind", "PartData", "PartText", "PartNativeType", "PartMediaType", "PartSourceUrl",
                        "PartDetail", "ToolId", "ToolName", "ToolArguments"):
                result = {"PartKind": "c_uint", "PartData": "bytes"}.get(key, "string?")
                conversion = {"c_uint": "", "bytes": ' @c_output_view(2,"bytes")',
                              "string?": ' @c_output_view(2,"cstring")'}[result]
                expected.append(f'extern "xl6Xllm{key}At" @no_raise @c_const(0) @c_output(2,1){conversion} '
                                f'func {key[0].lower() + key[1:]}At(c_size index) as {result}')
            expected.append('extern "xl6XllmMoveMessage" @no_raise @c_result("owned_view") @factory(1,0,_dropSharedMessage) func moveToShared() as SharedMessage')
            for key, arg in (("Content", "text"), ("Reasoning", "text"), ("ToolCallId", "id")):
                direct("Set" + key, [text], "@c_cstr(0)", f"set{key}(string {arg}) as bool")
                if key != "Content":
                    direct("Set" + key, [text], '@c_null(1,"const char*")', f"clear{key}() as bool")
            direct("AddToolCall", [text] * 3, "@c_cstr(0) @c_cstr(1) @c_cstr(2)",
                   "addToolCall(string id, string name, string argumentsJson) as bool")
            direct("AddToolCall", [text] * 3, '@c_cstr(0) @c_cstr(1) @c_null(3,"const char*")',
                   "addToolCall(string id, string name) as bool")
            direct("AddPart", ["const xllm_part*"], "@c_const(1)", "addPart(Part part) as bool")
            direct("SetNative", [text], "@c_cstr(0)", "setNative(string json) as bool")
            remember("xllmMessageHasReplay", "bool", ["const xllm_message*"], "hasReplay",
                     "hasReplay() as bool", "@c_const(0)")
            expected.append('extern "xllmMessageHasReplay" @no_raise @c_const(0) func hasReplay() as bool')
            remember("xllmEstimateMessageTokens", "uint64_t", ["const xllm_message*"], "estimateTokens",
                     "estimateTokens() as uint64", "@c_const(0)")
            expected.append('extern "xllmEstimateMessageTokens" @no_raise @c_const(0) func estimateTokens() as uint64')
        expected.append("end")

    owner, ptr = "Request", "xllm_request*"
    expected.extend([
        'extern "xl6XllmReleaseSharedMessage" @header("xlang_xllm_data.h") @no_raise func _dropSharedMessage(SharedMessage item)',
        'extern "xl6XllmReleaseSharedTools" @header("xlang_xllm_data.h") @no_raise func _dropSharedTools(SharedTools item)',
        'export extern "XL6XllmSharedMessage*" class SharedMessage @header("xlang_xllm_data.h") @lifetime("owned") @policy("xl6XllmSharedMessagePolicy")',
        'native point handle',
        'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
        'end',
        'export extern "XL6XllmSharedTools*" class SharedTools @header("xlang_xllm_data.h") @lifetime("owned") @policy("xl6XllmSharedToolsPolicy")',
        'native point handle',
        'extern "count" @c_field get count() as c_size',
        'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
        'end',
        'extern "xl6XllmRequestRollback" @header("xlang_xllm_data.h") @no_raise func _dropRequest(Request request)',
    ])
    expected.extend([
        'export extern "const xllm_event*" class StreamEvent @header("xlang_xllm_data.h") @lifetime("callback")',
        'native point handle',
        'extern "eKind" @c_field get kind() as c_uint',
        'extern "xl6XllmEventBlock" @no_raise @c_output(1,1) func block() as c_size',
        'extern "xl6XllmEventText" @no_raise @c_output(1,1) @c_output_view(1,"text") func text() as string',
        'extern "xl6XllmEventLength" @no_raise @c_output(1,1) func byteLength() as c_size',
        'extern "xl6XllmEventTool" @no_raise @c_output(1,1) func toolIndex() as c_size',
        'extern "xl6XllmEventToolId" @no_raise @c_output(1,1) @c_output_view(1,"cstring") func idDelta() as string?',
        'extern "xl6XllmEventToolName" @no_raise @c_output(1,1) @c_output_view(1,"cstring") func nameDelta() as string?',
        'extern "xl6XllmEventToolArguments" @no_raise @c_output(1,1) @c_output_view(1,"cstring") func argumentsDelta() as string?',
        'extern "xl6XllmEventBlockKind" @no_raise @c_output(1,1) func blockKind() as c_uint',
        'extern "xl6XllmEventBlockEnd" @no_raise @c_output(1,1) func blockEnd() as bool',
        'extern "xl6XllmEventUsage" @no_raise @c_output(1,1) func usage() as Usage',
        'extern "xl6XllmEventStatus" @no_raise @c_output(1,1) func httpStatus() as c_uint',
        'extern "xl6XllmEventRequestId" @no_raise @c_output(1,1) @c_output_view(1,"cstring") func requestId() as string?',
        'end',
        'export typedef EventHandler = func(StreamEvent) as bool',
        'export extern "xllm_client*" class HookClient @header("xlang_xllm_data.h") @lifetime("callback")',
        'native point handle',
        'extern "xl6XllmHookModel" @no_raise @c_const(0) @c_result("cstring") get model() as string?',
        'extern "xl6XllmHookProvider" @no_raise @c_const(0) get provider() as c_uint',
        'end',
        'export extern "xllm_request*" class HookRequest @header("xlang_xllm_data.h") @lifetime("callback")',
        'native point handle',
        'extern "iMessageCount" @c_field get messageCount() as c_size',
        'extern "iToolCount" @c_field get toolCount() as c_size',
        'extern "sModel" @c_field @c_result("cstring") get model() as string?',
        'extern "sReasoningEffort" @c_field @c_result("cstring") get reasoningEffort() as string?',
        'extern "sNamedTool" @c_field @c_result("cstring") get namedTool() as string?',
        'extern "uReasoningBudgetTokens" @c_field get reasoningBudgetTokens() as c_uint',
        'extern "uReasoningBudgetTokens" @c_field let reasoningBudgetTokens(c_uint value)',
        'extern "uMaxOutputTokens" @c_field get maxOutputTokens() as c_uint',
        'extern "uMaxOutputTokens" @c_field let maxOutputTokens(c_uint value)',
        'extern "fTemperature" @c_field get temperature() as c_double',
        'extern "fTemperature" @c_field let temperature(c_double value)',
        'extern "bHasTemperature" @c_field get hasTemperature() as bool',
        'extern "bHasTemperature" @c_field let hasTemperature(bool value)',
        'extern "fTopP" @c_field get topP() as c_double',
        'extern "fTopP" @c_field let topP(c_double value)',
        'extern "bHasTopP" @c_field get hasTopP() as bool',
        'extern "bHasTopP" @c_field let hasTopP(bool value)',
        'extern "sStop" @c_field @c_result("cstring") get stop() as string?',
        'extern "bParallelToolCalls" @c_field get parallelToolCalls() as bool',
        'extern "bParallelToolCalls" @c_field let parallelToolCalls(bool value)',
        'extern "eToolChoice" @c_field get toolChoice() as c_uint',
        'extern "eJsonMode" @c_field get jsonMode() as c_uint',
        'extern "eJsonMode" @c_field let jsonMode(c_uint value)',
        'extern "bStream" @c_field get stream() as bool',
        'extern "bStream" @c_field let stream(bool value)',
        'extern "sExtraBodyJson" @c_field @c_result("cstring") get extraBodyJson() as string?',
        'extern "uDeadline" @c_field get deadline() as uint64',
        'extern "iTimeout" @c_field get timeout() as int64',
        'extern "xl6XllmRequestMessageRoleAt" @no_raise @c_const(0) @c_output(2,1) func messageRoleAt(c_size index) as c_uint',
        'extern "xl6XllmRequestMessageContentAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func messageContentAt(c_size index) as string?',
        'extern "xl6XllmRequestMessageReasoningAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func messageReasoningAt(c_size index) as string?',
        'extern "xl6XllmRequestMessageToolCallIdAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func messageToolCallIdAt(c_size index) as string?',
        'extern "xl6XllmRequestMessageNativeAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func messageNativeAt(c_size index) as string?',
        'extern "xl6XllmRequestMessagePartCountAt" @no_raise @c_const(0) @c_output(2,1) func messagePartCountAt(c_size index) as c_size',
        'extern "xl6XllmRequestMessageToolCallCountAt" @no_raise @c_const(0) @c_output(2,1) func messageToolCallCountAt(c_size index) as c_size',
        'extern "xl6XllmRequestToolNameAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func toolNameAt(c_size index) as string?',
        'extern "xl6XllmRequestToolDescriptionAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func toolDescriptionAt(c_size index) as string?',
        'extern "xl6XllmRequestToolParametersAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func toolParametersAt(c_size index) as string?',
        'extern "xl6XllmRequestToolStrictAt" @no_raise @c_const(0) @c_output(2,1) func toolStrictAt(c_size index) as bool',
        'extern "xllmRequestSetModel" @no_raise @c_cstr(0) func setModel(string name) as bool',
        'extern "xllmRequestSetModel" @no_raise @c_null(1,"const char*") func clearModel() as bool',
        'extern "xllmRequestSetReasoningEffort" @no_raise @c_cstr(0) func setReasoningEffort(string effort) as bool',
        'extern "xllmRequestSetReasoningEffort" @no_raise @c_null(1,"const char*") func clearReasoningEffort() as bool',
        'extern "xllmRequestSetStop" @no_raise @c_cstr(0) func setStop(string stop) as bool',
        'extern "xllmRequestSetExtraBody" @no_raise @c_cstr(0) func setExtraBody(string json) as bool',
        'extern "xllmRequestSetExtraBody" @no_raise @c_null(1,"const char*") func clearExtraBody() as bool',
        'extern "xllmRequestSetTimeout" @no_raise func setTimeout(int64 milliseconds)',
        'extern "xllmRequestSetDeadline" @no_raise func setDeadline(uint64 microseconds)',
        'extern "xllmRequestSetToolChoice" @no_raise @c_cstr(1) func setToolChoice(c_uint choice, string name) as bool',
        'extern "xllmRequestSetToolChoice" @no_raise @c_null(2,"const char*") func setToolChoice(c_uint choice) as bool',
        'extern "xllmRequestAddMessage" @no_raise @c_const(1) func addMessage(Message message) as bool',
        'extern "xllmRequestAddTextMessage" @no_raise @c_cstr(1) func addTextMessage(c_uint role, string text) as bool',
        'extern "xllmRequestAddToolResult" @no_raise @c_cstr(0) @c_cstr(1) func addToolResult(string id, string text) as bool',
        'extern "xllmRequestAddTool" @no_raise @c_cstr(0) @c_cstr(1) @c_cstr(2) func addTool(string name, string description, string parametersJson, bool strict) as bool',
        'extern "xllmRequestAddTool" @no_raise @c_cstr(0) @c_cstr(1) @c_null(3,"const char*") func addTool(string name, string description, bool strict) as bool',
        'end',
        'export extern "xllm_wire*" class Wire @header("xlang_xllm_data.h") @lifetime("callback")',
        'native point handle',
        'extern "uAttempt" @c_field get attempt() as c_uint',
        'extern "uHttpStatus" @c_field get httpStatus() as c_uint',
        'extern "iBodySize" @c_field get bodySize() as c_size',
        'extern "iBodyCapacity" @c_field get bodyCapacity() as c_size',
        'extern "sBody" @c_field @c_result("cstring") get body() as string?',
        'extern "xl6XllmWireCopy" @no_raise @c_text_view(0) func setBodyCopy(string text) as bool',
        'end',
        'export extern "const xllm_diagnostics*" class RetryDiagnostics @header("xlang_xllm_data.h") @lifetime("callback")',
        'native point handle',
        'extern "uAttemptCount" @c_field get attemptCount() as c_uint',
        'extern "uMaxAttempts" @c_field get maxAttempts() as c_uint',
        'extern "uRetryAfterMs" @c_field get retryAfterMs() as c_uint',
        'extern "bRetryable" @c_field get retryable() as bool',
        'extern "bRetryExhausted" @c_field get retryExhausted() as bool',
        'extern "bResponseStarted" @c_field get responseStarted() as bool',
        'extern "bModelDataDelivered" @c_field get modelDataDelivered() as bool',
        'extern "bReusedConnection" @c_field get reusedConnection() as bool',
        'extern "bContextAttached" @c_field get contextAttached() as bool',
        'extern "bToolCallDropped" @c_field get toolCallDropped() as bool',
        'extern "iTransportStatus" @c_field get transportStatus() as c_int',
        'extern "iSystemError" @c_field get systemError() as c_int',
        'extern "uStartedMs" @c_field get startedMs() as uint64',
        'extern "uConnectedMs" @c_field get connectedMs() as uint64',
        'extern "uRequestSentMs" @c_field get requestSentMs() as uint64',
        'extern "uFirstByteMs" @c_field get firstByteMs() as uint64',
        'extern "uFirstTokenMs" @c_field get firstTokenMs() as uint64',
        'extern "uHeadersMs" @c_field get headersMs() as uint64',
        'extern "uCompletedMs" @c_field get completedMs() as uint64',
        'extern "uConnectDurationMs" @c_field get connectDurationMs() as uint64',
        'extern "uTimeToFirstByteMs" @c_field get timeToFirstByteMs() as uint64',
        'extern "uTransferDurationMs" @c_field get transferDurationMs() as uint64',
        'extern "uTotalDurationMs" @c_field get totalDurationMs() as uint64',
        'extern "uRequestBytes" @c_field get requestBytes() as uint64',
        'extern "uResponseBodyBytes" @c_field get responseBodyBytes() as uint64',
        'extern "uContextDeadlineMs" @c_field get contextDeadlineMs() as uint64',
        'extern "uEffectiveTimeoutMs" @c_field get effectiveTimeoutMs() as uint64',
        'extern "xl6XllmHookTransportError" @no_raise @c_result("cstring") get transportError() as string',
        'extern "xl6XllmHookTransportPhase" @no_raise @c_result("cstring") get transportPhase() as string',
        'extern "xl6XllmHookContextStatus" @no_raise @c_result("cstring") get contextStatus() as string',
        'extern "xl6XllmHookDialect" @no_raise @c_result("cstring") get dialect() as string',
        'extern "bIdempotencyKeyPresent" @c_field get idempotencyKeyPresent() as bool',
        'end',
        'export extern "xllm_tool_call*" class HookTool @header("xlang_xllm_data.h") @lifetime("callback")',
        'native point handle',
        'extern "sId" @c_field @c_result("cstring") get id() as string?',
        'extern "sName" @c_field @c_result("cstring") get name() as string?',
        'extern "sArgumentsJson" @c_field @c_result("cstring") get argumentsJson() as string?',
        'extern "xl6XllmToolIdCopy" @no_raise @c_text_view(0) func setIdCopy(string text) as bool',
        'extern "xl6XllmToolNameCopy" @no_raise @c_text_view(0) func setNameCopy(string text) as bool',
        'extern "xl6XllmToolArgsCopy" @no_raise @c_text_view(0) func setArgumentsJsonCopy(string text) as bool',
        'end',
        'export extern "xllm_response*" class HookResponse @header("xlang_xllm_data.h") @lifetime("callback")',
        'native point handle',
        'extern "sId" @c_field @c_result("cstring") get id() as string?',
        'extern "sModel" @c_field @c_result("cstring") get model() as string?',
        'extern "sContent" @c_field @c_result("cstring") get content() as string?',
        'extern "sReasoningContent" @c_field @c_result("cstring") get reasoningContent() as string?',
        'extern "sRefusal" @c_field @c_result("cstring") get refusal() as string?',
        'extern "sFinishReason" @c_field @c_result("cstring") get finishReason() as string?',
        'extern "eFinish" @c_field get finish() as c_uint',
        'extern "sRequestId" @c_field @c_result("cstring") get requestId() as string?',
        'extern "sResponsesReplay" @c_field @c_result("cstring") get responsesReplay() as string?',
        'extern "iBlockCount" @c_field get blockCount() as c_size',
        'extern "iToolCallCount" @c_field get toolCallCount() as c_size',
        'extern "iToolCallCap" @c_field get toolCallCapacity() as c_size',
        'extern "tUsage" @c_field get usage() as Usage',
        'extern "uHttpStatus" @c_field get httpStatus() as c_uint',
        'extern "tStats" @c_field get stats() as Stats',
        'extern "xl6XllmResponseDiagnosticAttemptCount" @no_raise @c_const(0) get diagnosticAttemptCount() as c_uint',
        'extern "xl6XllmResponseDiagnosticMaxAttempts" @no_raise @c_const(0) get diagnosticMaxAttempts() as c_uint',
        'extern "xl6XllmResponseDiagnosticRetryAfterMs" @no_raise @c_const(0) get diagnosticRetryAfterMs() as c_uint',
        'extern "xl6XllmResponseDiagnosticRetryable" @no_raise @c_const(0) get diagnosticRetryable() as bool',
        'extern "xl6XllmResponseDiagnosticRetryExhausted" @no_raise @c_const(0) get diagnosticRetryExhausted() as bool',
        'extern "xl6XllmResponseDiagnosticResponseStarted" @no_raise @c_const(0) get diagnosticResponseStarted() as bool',
        'extern "xl6XllmResponseDiagnosticModelDataDelivered" @no_raise @c_const(0) get diagnosticModelDataDelivered() as bool',
        'extern "xl6XllmResponseDiagnosticReusedConnection" @no_raise @c_const(0) get diagnosticReusedConnection() as bool',
        'extern "xl6XllmResponseDiagnosticContextAttached" @no_raise @c_const(0) get diagnosticContextAttached() as bool',
        'extern "xl6XllmResponseDiagnosticToolCallDropped" @no_raise @c_const(0) get diagnosticToolCallDropped() as bool',
        'extern "xl6XllmResponseDiagnosticTransportStatus" @no_raise @c_const(0) get diagnosticTransportStatus() as c_int',
        'extern "xl6XllmResponseDiagnosticSystemError" @no_raise @c_const(0) get diagnosticSystemError() as c_int',
        'extern "xl6XllmResponseDiagnosticStartedMs" @no_raise @c_const(0) get diagnosticStartedMs() as uint64',
        'extern "xl6XllmResponseDiagnosticConnectedMs" @no_raise @c_const(0) get diagnosticConnectedMs() as uint64',
        'extern "xl6XllmResponseDiagnosticRequestSentMs" @no_raise @c_const(0) get diagnosticRequestSentMs() as uint64',
        'extern "xl6XllmResponseDiagnosticFirstByteMs" @no_raise @c_const(0) get diagnosticFirstByteMs() as uint64',
        'extern "xl6XllmResponseDiagnosticFirstTokenMs" @no_raise @c_const(0) get diagnosticFirstTokenMs() as uint64',
        'extern "xl6XllmResponseDiagnosticHeadersMs" @no_raise @c_const(0) get diagnosticHeadersMs() as uint64',
        'extern "xl6XllmResponseDiagnosticCompletedMs" @no_raise @c_const(0) get diagnosticCompletedMs() as uint64',
        'extern "xl6XllmResponseDiagnosticConnectDurationMs" @no_raise @c_const(0) get diagnosticConnectDurationMs() as uint64',
        'extern "xl6XllmResponseDiagnosticTimeToFirstByteMs" @no_raise @c_const(0) get diagnosticTimeToFirstByteMs() as uint64',
        'extern "xl6XllmResponseDiagnosticTransferDurationMs" @no_raise @c_const(0) get diagnosticTransferDurationMs() as uint64',
        'extern "xl6XllmResponseDiagnosticTotalDurationMs" @no_raise @c_const(0) get diagnosticTotalDurationMs() as uint64',
        'extern "xl6XllmResponseDiagnosticRequestBytes" @no_raise @c_const(0) get diagnosticRequestBytes() as uint64',
        'extern "xl6XllmResponseDiagnosticResponseBodyBytes" @no_raise @c_const(0) get diagnosticResponseBodyBytes() as uint64',
        'extern "xl6XllmResponseDiagnosticContextDeadlineMs" @no_raise @c_const(0) get diagnosticContextDeadlineMs() as uint64',
        'extern "xl6XllmResponseDiagnosticEffectiveTimeoutMs" @no_raise @c_const(0) get diagnosticEffectiveTimeoutMs() as uint64',
        'extern "xl6XllmResponseDiagnosticTransportError" @no_raise @c_const(0) @c_result("cstring") get diagnosticTransportError() as string',
        'extern "xl6XllmResponseDiagnosticTransportPhase" @no_raise @c_const(0) @c_result("cstring") get diagnosticTransportPhase() as string',
        'extern "xl6XllmResponseDiagnosticContextStatus" @no_raise @c_const(0) @c_result("cstring") get diagnosticContextStatus() as string',
        'extern "xl6XllmResponseDiagnosticDialect" @no_raise @c_const(0) @c_result("cstring") get diagnosticDialect() as string',
        'extern "xl6XllmResponseDiagnosticIdempotencyKeyPresent" @no_raise @c_const(0) get diagnosticIdempotencyKeyPresent() as bool',
        'extern "xl6XllmResponseBlockKindAt" @no_raise @c_const(0) @c_output(2,1) func blockKindAt(c_size index) as c_uint',
        'extern "xl6XllmResponseBlockTextAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func blockTextAt(c_size index) as string?',
        'extern "xl6XllmResponseBlockToolIndexAt" @no_raise @c_const(0) @c_output(2,1) func blockToolIndexAt(c_size index) as c_size',
        'extern "xl6XllmResponseBlockNativeAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func blockNativeAt(c_size index) as string?',
        'extern "xl6XllmResponseToolIdAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func toolIdAt(c_size index) as string?',
        'extern "xl6XllmResponseToolNameAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func toolNameAt(c_size index) as string?',
        'extern "xl6XllmResponseToolArgumentsAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func toolArgumentsAt(c_size index) as string?',
        'extern "xl6XllmResponseCopyTo" @no_raise @c_const(0) func copyTo(Message output) as bool',
        'extern "xl6XllmContentCopy" @no_raise @c_text_view(0) func setContentCopy(string text) as bool',
        'extern "xl6XllmReasoningCopy" @no_raise @c_text_view(0) func setReasoningContentCopy(string text) as bool',
        'extern "xl6XllmRefusalCopy" @no_raise @c_text_view(0) func setRefusalCopy(string text) as bool',
        'end',
        'export typedef RequestHook = func(HookClient, HookRequest) as bool',
        'export typedef WireHook = func(HookClient, Wire) as bool',
        'export typedef RetryHook = func(HookClient, RetryDiagnostics, c_uint) as bool',
        'export typedef ToolHook = func(HookClient, HookTool, c_uint) as bool',
        'export typedef ResponseHook = func(HookClient, HookResponse) as bool',
    ])
    expected.append('export extern "xllm_request*" class Request @header("xlang_xllm_data.h") '
                    '@lifetime("owned") @policy("xl6XllmRequestPolicy") @scope("XL6XllmRequestScope")')
    expected.append("native point handle")
    remember("xllmRequestInit", "void", [ptr], "open", "open() as Request", "native record with three trailing lender pointers")
    remember("xllmRequestUnit", "void", [ptr], "close", "close()", "destroy then free holder")
    expected.extend([
        'extern "xl6XllmRequestSetHooks" @no_raise @c_pack(1,"xllm_hooks",0,6) @c_pack_callback_group(1,"pUserData",2,"optional") @c_pack_field(1,"pOnRequest",0,"owned_callback") @c_pack_field(1,"pOnRequestBody",1,"owned_callback") @c_pack_field(1,"pOnRetry",2,"owned_callback") @c_pack_field(1,"pOnResponseBody",3,"owned_callback") @c_pack_field(1,"pOnToolCall",4,"owned_callback") @c_pack_field(1,"pOnResponse",5,"owned_callback") @c_owned_callback(0,-1,"XL6XllmCallbackOwner",0) @c_owned_callback(1,-1,"XL6XllmCallbackOwner",0) @c_owned_callback(2,-1,"XL6XllmCallbackOwner",0) @c_owned_callback(3,-1,"XL6XllmCallbackOwner",0) @c_owned_callback(4,-1,"XL6XllmCallbackOwner",0) @c_owned_callback(5,-1,"XL6XllmCallbackOwner",0) func setHooks(RequestHook? onRequest=null, WireHook? onRequestBody=null, RetryHook? onRetry=null, WireHook? onResponseBody=null, ToolHook? onToolCall=null, ResponseHook? onResponse=null) as bool',
        'static extern "xl6XllmRequestOpen" @no_raise @c_result("owned_view") @factory(0,0,_dropRequest) '
        'func open() as Request',
        'extern "xl6XllmMoveTools" @no_raise @c_result("owned_view") @factory(1,0,_dropSharedTools) func moveTools() as SharedTools',
        'extern "xl6XllmRequestAddMessageView" @no_raise func addMessageView(SharedMessage message) as bool',
        'extern "xl6XllmRequestSetToolsView" @no_raise func setToolsView(SharedTools tools) as bool',
        'extern "xl6XllmRequestClearTools" @no_raise func clearTools() as bool',
    ])
    remember("xllmRequestAddMessageView", "bool", [ptr, "const xllm_message*"],
             "addMessageView", "addMessageView(SharedMessage message) as bool",
             "shallow append with a retained immutable message")
    remember("xllmRequestSetToolsView", "bool", [ptr, "const xllm_tool*", "size_t"],
             "setToolsView", "setToolsView(SharedTools tools) as bool",
             "replace on success, retaining the immutable tool table")
    remember("xllmRequestSetToolsView", "bool", [ptr, "const xllm_tool*", "size_t"],
             "clearTools", "clearTools() as bool", "NULL and zero count")
    expected.append('extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()')
    for member, name, kind, writable in (
        ("iMessageCount", "messageCount", "c_size", False),
        ("iToolCount", "toolCount", "c_size", False),
        ("sModel", "model", "string?", False),
        ("sReasoningEffort", "reasoningEffort", "string?", False),
        ("sNamedTool", "namedTool", "string?", False),
        ("uReasoningBudgetTokens", "reasoningBudgetTokens", "c_uint", True),
        ("uMaxOutputTokens", "maxOutputTokens", "c_uint", True),
        ("fTemperature", "temperature", "c_double", True),
        ("bHasTemperature", "hasTemperature", "bool", True),
        ("fTopP", "topP", "c_double", True),
        ("bHasTopP", "hasTopP", "bool", True),
        ("sStop", "stop", "string?", False),
        ("bParallelToolCalls", "parallelToolCalls", "bool", True),
        ("eToolChoice", "toolChoice", "c_uint", False),
        ("eJsonMode", "jsonMode", "c_uint", True),
        ("bStream", "stream", "bool", True),
        ("sExtraBodyJson", "extraBodyJson", "string?", False),
        ("uDeadline", "deadline", "uint64", False),
        ("iTimeout", "timeout", "int64", False),
    ):
        if member == "uDeadline":
            expected.append('extern "xl6XllmReplayIdentity" @no_raise @c_const(0) @c_result("cstring") get replayIdentity() as string')
            expected.append('extern "xl6XllmSetReplayIdentity" @no_raise @c_text_view(0) @c_result("bool_status") func setReplayIdentity(string identity)')
        field(member, name, kind)
        if writable:
            expected.append(f'extern "{member}" @c_field let {name}({kind} value)')
    for key, result in (
        ("MessageRole", "c_uint"),
        ("MessageContent", "string?"),
        ("MessageReasoning", "string?"),
        ("MessageToolCallId", "string?"),
        ("MessageNative", "string?"),
        ("MessagePartCount", "c_size"),
        ("MessageToolCallCount", "c_size"),
        ("ToolName", "string?"),
        ("ToolDescription", "string?"),
        ("ToolParameters", "string?"),
        ("ToolStrict", "bool"),
    ):
        conversion = ' @c_output_view(2,"cstring")' if result == "string?" else ""
        expected.append(f'extern "xl6XllmRequest{key}At" @no_raise @c_const(0) @c_output(2,1){conversion} '
                        f'func {key[0].lower() + key[1:]}At(c_size index) as {result}')
    for key, arg in (("Model", "name"), ("ReasoningEffort", "effort"), ("Stop", "stop"), ("ExtraBody", "json")):
        direct("Set" + key, [text], "@c_cstr(0)", f"set{key}(string {arg}) as bool")
        if key != "Stop":
            direct("Set" + key, [text], '@c_null(1,"const char*")', f"clear{key}() as bool")
    for key, kind, arg in (("Timeout", "int64", "milliseconds"), ("Deadline", "uint64", "microseconds")):
        if key == "Deadline":
            remember("xllmRequestSetCancel", "void", [ptr, "xcancel*"], "setCancel",
                     "setCancel(CancellationToken token)", "checked token handle and retained XRT reference")
            remember("xllmRequestSetCancel", "void", [ptr, "xcancel*"], "clearCancel", "clearCancel()",
                     "clear borrowed pointer and release retained reference")
            expected.extend([
                'extern "xl6XllmRequestSetCancel" @no_raise @c_result("bool_status") func setCancel(CancellationToken token)',
                'extern "xl6XllmRequestClearCancel" @no_raise @c_result("bool_status") func clearCancel()',
            ])
        symbol = "xllmRequestSet" + key
        declaration = f"set{key}({kind} {arg})"
        remember(symbol, "void", [ptr, kind + "_t"], "set" + key, declaration, "direct")
        expected.append(f'extern "{symbol}" @no_raise func {declaration}')
    direct("SetToolChoice", ["xllm_tool_choice", text], "@c_cstr(1)",
           "setToolChoice(c_uint choice, string name) as bool")
    direct("SetToolChoice", ["xllm_tool_choice", text], '@c_null(2,"const char*")',
           "setToolChoice(c_uint choice) as bool")
    direct("AddMessage", ["const xllm_message*"], "@c_const(1)", "addMessage(Message message) as bool")
    direct("AddTextMessage", ["xllm_role", text], "@c_cstr(1)", "addTextMessage(c_uint role, string text) as bool")
    direct("AddToolResult", [text, text], "@c_cstr(0) @c_cstr(1)", "addToolResult(string id, string text) as bool")
    direct("AddTool", [text, text, text, "bool"], "@c_cstr(0) @c_cstr(1) @c_cstr(2)",
           "addTool(string name, string description, string parametersJson, bool strict) as bool")
    direct("AddTool", [text, text, text, "bool"], '@c_cstr(0) @c_cstr(1) @c_null(3,"const char*")',
           "addTool(string name, string description, bool strict) as bool")
    expected.append("end")


    def record_factory(symbol, tag, native, param):
        expected.extend([
            f'extern "xl6Xllm{tag}Rollback" @header("xlang_xllm_data.h") @no_raise @nonblocking '
            f'@c_result("local_drop") func _drop{tag}({owner} {param})',
            f'export extern "{native}*" class {owner} @header("xlang_xllm_data.h") @lifetime("owned") '
            f'@policy("xl6Xllm{tag}Policy")', "native point handle",
            f'static extern "{symbol}" @no_raise @c_result("owned_view") '
            f'@factory(0,_drop{tag}) @c_inplace("{native}") func open() as {owner}',
            'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
        ])
        remember(symbol, "void", [native + "*"], "open", f"open() as {owner}", "in-place init, no nested owner")
        remember(symbol, "void", [native + "*"], "reset", "reset()",
                 "release identity before init" if tag == "Profile" else "init alias")

    owner = "ModelError"
    record_factory("xllmErrorInit", "Error", "xllm_error", "issue")
    expected.extend(['extern "xl6XllmErrorReset" @no_raise func reset()',
                     'extern "xllmErrorRetryable" @no_raise @c_const(0) func retryable() as bool'])
    remember("xllmErrorRetryable", "bool", ["const xllm_error*"], "retryable", "retryable() as bool", "@c_const(0)")
    field("eCode", "code", "c_uint")
    field("iTransportStatus", "transportStatus", "c_int")
    field("iHttpStatus", "httpStatus", "c_int")
    scalar = {"char": "string", "uint32_t": "c_uint", "uint64_t": "uint64", "int32_t": "c_int", "bool": "bool",
              "xllm_error_domain": "c_uint", "xllm_error_stage": "c_uint"}
    for prefix, members in (("", fields["xllm_error"][3:8]), ("Cause", fields["xllm_error_cause"]),
                            ("Diagnostic", fields["xllm_diagnostics"])):
        for member in members:
            ctype, key = member.split(" ")
            suffix = prefix + re.sub(r"^[eibus](?=[A-Z])", "", key.split("[")[0])
            conversion = ' @c_result("cstring")' if ctype == "char" else ""
            expected.append(f'extern "xl6XllmError{suffix}" @no_raise @c_const(0){conversion} '
                            f'get {suffix[0].lower() + suffix[1:]}() as {scalar[ctype]}')
    expected.append("end")

    profile = "const xllm_model_profile*"
    for owner in ("BuiltinProfile", "ModelProfile"):
        fixed = owner == "BuiltinProfile"
        if fixed:
            declaration = "find(string idOrModel) as BuiltinProfile?"
            remember("xllmModelProfileBuiltin", profile, [text], "find", declaration, "static storage, @c_cstr(0)")
            expected.extend([f'export extern "{profile}" class {owner} @header("xlang_xllm_data.h") @lifetime("caller")',
                             "private native point handle",
                             f'static extern "xllmModelProfileBuiltin" @no_raise @c_cstr(0) func {declaration}'])
        else:
            record_factory("xllmModelProfileInit", "Profile", "xllm_model_profile", "item")
            expected.extend(['extern "xl6XllmProfileCopyIdentity" @no_raise @c_text_view(0) @c_text_view(1) '
                             '@c_result("bool_status") func setIdentityCopy(string id, string model)',
                             'extern "xl6XllmProfileReset" @no_raise func reset()'])
        for key in ("Id", "Model"):
            expected.append(f'extern "s{key}" @c_field @c_result("cstring") get {key.lower()}() as string'
                            + ("" if fixed else "?"))
        for member in fields["xllm_model_profile"][2:]:
            ctype, key = member.split()
            prop = key[1].lower() + key[2:]
            kind = "uint64" if ctype in ("uint64_t", "xllm_capability_flags") else "c_uint"
            field(key, prop, kind)
            if not fixed:
                expected.append(f'extern "{key}" @c_field let {prop}({kind} value)')
        qualifiers = "" if fixed else " @c_const(0)"
        declaration = "supports(uint64 required) as bool"
        remember("xllmModelProfileSupports", "bool", [profile, "xllm_capability_flags"], "supports", declaration,
                 qualifiers.strip() or "direct")
        expected.append(f'extern "xllmModelProfileSupports" @no_raise{qualifiers} func {declaration}')
        for quiet in (True, False):
            for request in (False, True):
                args = ["Request request"] if request else []
                types = [profile, "const xllm_request*"] if request else [profile]
                target = "ModelProfileValidate" + ("Request" if request else "")
                method = "validateRequest" if request else "validate"
                symbol = "xl6Xllm" + target + "Quiet" if quiet else "xllm" + target
                specs = qualifiers + (" @c_const(1)" if request else "")
                if quiet:
                    specs += f' @c_null({len(types)},"xllm_error*")'
                else:
                    args.append("ModelError issue")
                declaration = f"{method}({', '.join(args)}) as bool"
                remember("xllm" + target, "bool", [*types, "xllm_error*"], method, declaration,
                         specs.strip() or "direct")
                expected.append(f'extern "{symbol}" @no_raise{specs} func {declaration}')
        expected.append("end")

    owner, ptr = "Call", "xllm_call*"
    remember("xllmCallFuture", "xfuture*", [ptr], "futureDone", "futureDone() as bool",
             "borrow for xrtFutureDone before first wait")
    remember("xllmCallFuture", "xfuture*", [ptr], "future", "future() as CallFuture",
             "xrtFutureRef within the borrow before the first wait, release with xrtFutureDestroy")
    remember("xllmCallWait", "xllm_result", [ptr, "xllm_response**", "xllm_error*"],
             "wait", "wait(ModelError issue) as Completion", "retain result, response and interruption diagnostics")
    remember("xllmCallCancel", "bool", [ptr], "cancel", "cancel() as bool", "direct on live call")
    remember("xllmCallDestroy", "void", [ptr], "close", "close()", "before releasing native client reference")
    expected.extend([
        'extern "xl6XllmReleaseFuture" @header("xlang_xllm_data.h") @no_raise @nonblocking @c_result("local_drop") func _dropCallFuture(CallFuture item)',
        'export extern "xfuture*" class CallFuture @header("xlang_xllm_data.h") @lifetime("owned") @policy("xl6XllmFuturePolicy")',
        'native point handle',
        'extern "xl6XllmFutureState" @no_raise @c_const(0) get state() as c_int',
        'extern "xrtFutureDone" @no_raise @c_const(0) get done() as bool',
        'extern "xl6XllmFutureWait" @no_raise func waitFor(int64 timeout=-1) as c_int',
        'extern "xl6XllmFutureWaitCancel" @no_raise @c_output(3,1) func waitFor(int64 timeout, CancellationToken token) as c_int',
        'extern "xl6XllmFutureRaiseCause" @no_raise @c_const(0) @c_result("bool_status") func raiseCause()',
        'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
        'end',
        'extern "xl6XllmReleaseCall" @header("xlang_xllm_data.h") @no_raise func _dropCall(Call item)',
        'export extern "XL6XllmCall*" class Call @header("xlang_xllm_data.h") @lifetime("owned") @policy("xl6XllmCallPolicy")',
        'native point handle',
        'extern "xl6XllmKeepFuture" @no_raise @c_const(0) @c_result("owned_view") @factory(1,0,_dropCallFuture) func future() as CallFuture',
        'extern "xl6XllmFutureDone" @no_raise @c_const(0) @c_output(1,1) func futureDone() as bool',
        'extern "xl6XllmWait" @no_raise @c_result("owned_view") @factory(1,0,_dropCompletion) func wait(ModelError issue) as Completion',
        'extern "xl6XllmCancel" @no_raise func cancel() as bool',
        'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
        'end',
    ])
    owner, ptr = "Client", "xllm_client*"
    remember("xllmClientSetHooks", "void", [ptr, "const xllm_hooks*"], "setHooks",
             "setHooks(RequestHook? onRequest=null, WireHook? onRequestBody=null, RetryHook? onRetry=null, WireHook? onResponseBody=null, ToolHook? onToolCall=null, ResponseHook? onResponse=null) as bool",
             "deprecated default, false on failed registration, prefer the owning Request.pHooks table")
    remember("xllmClientStart", "xllm_call*", [ptr, "const xllm_request*", "const xllm_stream_callbacks*",
             "xllm_error*"], "start", "start(Request request, ModelError issue) as Call?",
             "no stream callbacks, keep client alive through call destruction")
    remember("xllmClientComplete", "xllm_result", [ptr, "const xllm_request*", "const xllm_stream_callbacks*",
             "xllm_response**", "xllm_error*"], "complete", "complete(Request request, ModelError issue) as Completion",
             "synchronous collection, NULL callbacks, preserve result, response and diagnostic")
    remember("xllmClientStart", "xllm_call*", [ptr, "const xllm_request*", "const xllm_stream_callbacks*",
             "xllm_error*"], "start", "start(Request request, ModelError issue, EventHandler onEvent) as Call?",
             "hold event callback and client until native destroy drains transport callbacks")
    remember("xllmClientComplete", "xllm_result", [ptr, "const xllm_request*", "const xllm_stream_callbacks*",
             "xllm_response**", "xllm_error*"], "complete",
             "complete(Request request, ModelError issue, EventHandler onEvent) as Completion",
             "event handler spans native attempts, callback-scoped event, preserve result and diagnostic")
    expected.extend([
        'extern "xl6XllmReleaseClient" @header("xlang_xllm_data.h") @no_raise func _dropClient(Client item)',
        'extern "xllmFree" @header("xlang_xllm_data.h") @no_raise func _freeJson(point data)',
        'export extern "XL6XllmClient*" class Client @header("xlang_xllm_data.h") @lifetime("owned") '
        '@policy("xl6XllmClientPolicy")', "native point handle",
        'extern "xl6XllmClientSetHooks" @no_raise @c_pack(1,"xllm_hooks",0,6) @c_pack_callback_group(1,"pUserData",2,"optional") @c_pack_field(1,"pOnRequest",0,"owned_callback") @c_pack_field(1,"pOnRequestBody",1,"owned_callback") @c_pack_field(1,"pOnRetry",2,"owned_callback") @c_pack_field(1,"pOnResponseBody",3,"owned_callback") @c_pack_field(1,"pOnToolCall",4,"owned_callback") @c_pack_field(1,"pOnResponse",5,"owned_callback") @c_owned_callback(0,-1,"XL6XllmCallbackOwner",0) @c_owned_callback(1,-1,"XL6XllmCallbackOwner",0) @c_owned_callback(2,-1,"XL6XllmCallbackOwner",0) @c_owned_callback(3,-1,"XL6XllmCallbackOwner",0) @c_owned_callback(4,-1,"XL6XllmCallbackOwner",0) @c_owned_callback(5,-1,"XL6XllmCallbackOwner",0) func setHooks(RequestHook? onRequest=null, WireHook? onRequestBody=null, RetryHook? onRetry=null, WireHook? onResponseBody=null, ToolHook? onToolCall=null, ResponseHook? onResponse=null) as bool',
        'extern "xl6XllmStart" @no_raise @c_const(1) @c_null(2,"const xllm_stream_callbacks*") @c_result("owned_view") @factory(3,0,_dropCall) func start(Request request, ModelError issue) as Call?',
        'extern "xl6XllmComplete" @no_raise @c_const(1) @c_null(2,"const xllm_stream_callbacks*") '
        '@c_result("owned_view") @factory(3,0,_dropCompletion) func complete(Request request, ModelError issue) as Completion',
        'extern "xl6XllmStartEvents" @no_raise @c_const(1) @c_owned_callback(2,-1,"XL6XllmCallbackOwner",0,"first") @c_result("owned_view") @factory(6,0,_dropCall) func start(Request request, ModelError issue, EventHandler onEvent) as Call?',
        'extern "xl6XllmCompleteEvents" @no_raise @c_const(1) @c_owned_callback(2,-1,"XL6XllmCallbackOwner",0,"first") @c_result("owned_view") @factory(6,0,_dropCompletion) func complete(Request request, ModelError issue, EventHandler onEvent) as Completion',
        'extern "xl6XllmClientCopyProfile" @no_raise @c_const(0) @c_output(2,1) '
        'func copyModelProfile(ModelProfile output) as bool',
    ])
    remember("xllmClientGetModelProfile", "bool", ["const xllm_client*", "xllm_model_profile*"],
             "copyModelProfile", "copyModelProfile(ModelProfile output) as bool", "checked independent identity")
    for native, kind, const in (("xl6XllmClientSetProfile", "ModelProfile", " @c_const(1)"),
                                ("xl6XllmClientSetBuiltin", "BuiltinProfile", "")):
        declaration = f"setModelProfile({kind} profile, ModelError issue) as bool"
        remember("xllmClientSetModelProfile", "bool", [ptr, profile, "xllm_error*"],
                 "setModelProfile", declaration, "deprecated upstream, before first use")
        expected.append(f'extern "{native}" @no_raise{const} func {declaration}')
    close = 'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()'
    expected.extend([close, "end"])
    remember("xllmClientDestroy", "void", [ptr], "close", "close()", "rollback or policy destroy")
    owner = "Llm"
    expected.append('extern "xl6XllmClientJson" @header("xlang_xllm_data.h") @no_raise @c_const(1) '
                    'func _json(Client client, Request request, ModelError issue) as point')
    json_method = "buildRequestJson(Client client, Request request, ModelError issue) as cstring?"
    remember("xllmClientBuildRequestJson", "char*", [ptr, "const xllm_request*", "xllm_error*"],
             "buildRequestJson", json_method, "char* to void*, optional cstring.take")
    remember("xllmFree", "void", ["void*"], "buildRequestJson", json_method, "exact cstring.take releaser")

    owner = "ClientConfig"
    remember("xllmClientConfigInit", "void", ["xllm_client_config*"], "open", "open() as ClientConfig",
             "in-place, native defaults")
    expected.extend([
        'extern "xl6XllmClientConfigRollback" @header("xlang_xllm_data.h") @no_raise @nonblocking '
        '@c_result("local_drop") func _dropConfig(ClientConfig config)',
        'export extern "xllm_client_config*" class ClientConfig @header("xlang_xllm_data.h") @lifetime("owned") '
        '@policy("xl6XllmClientConfigPolicy")', "native point handle",
        'static extern "xllmClientConfigInit" @no_raise @c_result("owned_view") @factory(0,_dropConfig) '
        '@c_inplace("xllm_client_config") func open() as ClientConfig', close,
    ])
    for member in fields["xllm_client_config"]:
        ctype, key = member.rsplit(" ", 1)
        if ctype.endswith("*"):
            continue
        prop = key[1].lower() + key[2:]
        kind = {"bool": "bool", "uint16_t": "c_ushort"}.get(ctype, "c_uint")
        field(key, prop, kind)
        expected.append(f'extern "{key}" @c_field let {prop}({kind} value)')
    texts = ("sBaseUrl", "sModel", "sApiKey", "sReasoningEffort", "sUserAgent", "sCaPem", "sProxyHost",
             "sProxyUser", "sProxyPass", "sProxyBypass")
    for trusted, shared, fixed in ((t, s, b) for t in (False, True)
                                   for s in (False, True) for b in (False, True)):
        method = "openBuiltin" if fixed else "openClient"
        native = "xl6XllmClientOpen" + ("Builtin" if fixed else "")
        if trusted:
            method = method.replace("open", "openTrusted")
            native = native.replace("Open", "OpenTrusted")
        if shared:
            native += "On"
            method += "On"
        offset = int(shared) + int(trusted)
        first = (2 if fixed else 1) + offset
        const = "" if fixed else f" @c_const({12 + offset})"
        pack = f'@c_pack({2 + offset},"XL6XllmClientText",{first},10) ' + " ".join(
            f'@c_pack_field({2 + offset},"{key}",{index},"c_string")' for index, key in enumerate(texts, first))
        before = "BuiltinProfile profile, " if fixed else ""
        after = "" if fixed else ", ModelProfile? profile=null"
        engine = "NetEngine engine, " if shared else ""
        trust = "TrustStoreSnapshot trust, " if trusted else ""
        lines = [
            f'{engine}ModelError issue, {trust}{before}string baseUrl, string? model=null, string? apiKey=null, '
            'string? reasoningEffort="max",',
            'string? userAgent="xllm/3.0", string? caPem=null, string? proxyHost=null,',
            f'string? proxyUser=null, string? proxyPass=null, string? proxyBypass=null{after}) as Client?',
        ]
        expected.append(f'extern "{native}" @no_raise @c_const(0){const} @c_result("owned_view") '
                        f'@factory({4 + offset},0,_dropClient) {pack} func {method}(')
        expected.extend(lines)
        remember("xllmClientCreate", ptr, ["const xllm_client_config*", "xllm_error*"],
                 method, method + "(" + " ".join(lines),
                 "temporary text pack, borrowed profile, " + ("retained trust snapshot, " if trusted else "") +
                 ("pinned engine per client reference" if shared else "private engine"))
    expected.append("end")

    for record, logical in (("xllm_usage", "Usage"), ("xllm_stats", "Stats")):
        expected.append(f'export extern "{record}" struct {logical} @header("xlang_xllm_data.h")')
        for decl in fields[record]:
            native, key = decl.split()
            ctype = {"xllm_usage": "Usage", "double": "c_double"}.get(native, scalar.get(native))
            expected.append(f"{ctype} {key}")
        expected.append("end")
    owner = "Completion"
    expected.extend([
        'extern "xl6XllmReleaseCompletion" @header("xlang_xllm_data.h") @no_raise func _dropCompletion(Completion value)',
        'export extern "XL6XllmCompletion*" class Completion @header("xlang_xllm_data.h") @lifetime("owned") '
        '@policy("xl6XllmCompletionPolicy") @scope("XL6XllmCompletionCall")', "native point handle",
        'extern "result" @c_field get result() as c_int',
        'extern "xl6XllmTransportMessage" @no_raise @c_const(0) @c_result("cstring") func transportMessage() as string?',
        'extern "xl6XllmTransportDomain" @no_raise @c_const(0) @c_result("cstring") func transportDomain() as string?',
        'extern "xl6XllmTransportCode" @no_raise @c_const(0) func transportCode() as c_int',
        'extern "xl6XllmTransportKind" @no_raise @c_const(0) func transportKind() as c_int',
        'extern "response" @c_field @c_result("owner_view",0) get response() as Response?', close, "end",
    ])
    remember("xllmResponseDestroy", "void", ["xllm_response*"], "close", "close()", "release on close or rollback")
    owner = "Response"
    expected.extend([
        'export extern "xllm_response*" class Response @header("xlang_xllm_data.h") @lifetime("owner") '
        '@owner(Completion) @policy("xl6XllmResponsePolicy") @watch("XL6XllmResponseWatch")', "native point handle",
    ])
    for member in fields["xllm_response"]:
        ctype, key = member.split(" ")
        if key in ("pBlocks", "pToolCalls", "tDiagnostics"):
            continue
        name = "toolCallCapacity" if key == "iToolCallCap" else key[1].lower() + key[2:]
        kind = {"char*": "string?", "uint32_t": "c_uint", "xllm_finish": "c_uint", "size_t": "c_size",
                "xllm_usage": "Usage", "xllm_stats": "Stats"}[ctype]
        field(key, name, kind)
    for member in fields["xllm_diagnostics"]:
        ctype, key = member.split()
        suffix = key.split("[")[0][1:]
        conversion = ' @c_result("cstring")' if ctype == "char" else ""
        expected.append(f'extern "xl6XllmResponseDiagnostic{suffix}" @no_raise @c_const(0){conversion} '
                        f'get diagnostic{suffix}() as {scalar[ctype]}')
    for key in ("BlockKind", "BlockText", "BlockToolIndex", "BlockNative", "ToolId", "ToolName", "ToolArguments"):
        kind = {"BlockKind": "c_uint", "BlockToolIndex": "c_size"}.get(key, "string?")
        conversion = ' @c_output_view(2,"cstring")' if kind == "string?" else ""
        expected.append(f'extern "xl6XllmResponse{key}At" @no_raise @c_const(0) @c_output(2,1){conversion} '
                        f'func {key[0].lower() + key[1:]}At(c_size index) as {kind}')
    remember("xllmMessageFromResponse", "bool", ["const xllm_response*", "xllm_message*"], "copyTo",
             "copyTo(Message output) as bool", "reject nonempty storage before initialization")
    expected.extend(['extern "xl6XllmResponseCopyTo" @no_raise @c_const(0) func copyTo(Message output) as bool', "end"])

    owner, ptr = "History", "xllm_history*"
    source = "const xllm_history*"
    note = "deprecated by upstream, use xllm-session"
    remember("xllmHistoryCreate", ptr, ["void"], "open", "open() as History?", note + ", preserve NULL")
    remember("xllmHistoryDestroy", "void", [ptr], "close", "close()", note + ", close and rollback")
    expected.extend([
        'extern "xllmHistoryDestroy" @header("xlang_xllm_data.h") @no_raise func _dropHistory(History item)',
        'export extern "xllm_history*" class History @header("xlang_xllm_data.h") @lifetime("owned") '
        '@policy("xl6XllmHistoryPolicy")', "native point handle",
        'static extern "xl6XllmHistoryOpen" @no_raise @c_result("owned_view") @factory(0,0,_dropHistory) '
        'func open() as History?',
        'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
    ])
    for suffix, result, types, conversion, declaration in (
        ("Count", "size_t", [source], " @c_const(0)", "count() as c_size"),
        ("Add", "bool", [ptr, "const xllm_message*"], " @c_const(1)", "add(Message message) as bool"),
        ("AddText", "bool", [ptr, "xllm_role", "const char*"], " @c_cstr(1)",
         'addText(c_uint role, string text="") as bool'),
        ("AddFromResponse", "bool", [ptr, "const xllm_response*"], " @c_const(1)",
         "addFromResponse(Response response) as bool"),
        ("AddToolResult", "bool", [ptr, "const char*", "const char*"], " @c_cstr(0) @c_cstr(1)",
         'addToolResult(string id="", string text="") as bool'),
        ("Remove", "bool", [ptr, "size_t", "size_t"], "", "remove(c_size index, c_size count) as bool"),
        ("AppendInto", "bool", [source, "xllm_request*"], " @c_const(0)", "appendInto(Request request) as bool"),
    ):
        symbol = "xllmHistory" + suffix
        remember(symbol, result, types, declaration.split("(")[0], declaration, note + conversion)
        expected.append(f'extern "{symbol}" @no_raise{conversion} func {declaration}')
    fields = ("Role", "Content", "Reasoning", "ToolCallId", "NativeJson",
              "PartCount", "ToolCallCount", "PartCapacity", "ToolCallCapacity")
    children = ("PartKind", "PartData", "PartText", "PartNativeType", "PartMediaType", "PartSourceUrl",
                "PartDetail", "ToolId", "ToolName", "ToolArguments")
    for name in ("Has", *fields, *children):
        at = name if name == "Has" else name + "At"
        method = at[0].lower() + at[1:]
        parameters, result, conversion = "c_size index", "bool", ""
        if name != "Has":
            position = 2
            if name in children:
                position = 3
                parameters += ", c_size part" if name.startswith("Part") else ", c_size tool"
            conversion = f" @c_output({position},1)"
            if name.endswith(("Count", "Capacity")):
                result = "c_size"
            elif name in ("PartKind", "Role"):
                result = "c_uint"
            else:
                result, mode = ("bytes", "bytes") if name == "PartData" else ("string?", "cstring")
                conversion += f' @c_output_view({position},"{mode}")'
        declaration = f"{method}({parameters}) as {result}"
        remember("xllmHistoryAt", "const xllm_message*", [source, "size_t"], method, declaration,
                 note + ", checked projection within a single call" + conversion)
        expected.append(f'extern "xl6XllmHistory{at}" @no_raise @c_const(0){conversion} func {declaration}')
    expected.append("end")


def session_records(table, expected):
    fields = {
        "xllm_compaction_ops": [
            "xllm_compact_decision (*pShouldCompact)(xllm_session*,\n        const xllm_session_stats* pStats, void* pUserData)",
            "bool (*pPlan)(xllm_session*, uint64_t uPrevThrough,\n        xllm_compaction_plan* pPlan, void* pUserData)",
            "bool (*pSerialize)(xllm_session*, uint64_t uFrom, uint64_t uTo,\n        char** psText, void* pUserData)",
            "bool (*pBuildPrompt)(xllm_session*, const char* sPrevSummary,\n        const char* sCandidates, char** psPrompt, void* pUserData)",
            "bool (*pSummarize)(xllm_session*, const char* sPrompt,\n        char** psSummary, xllm_usage* pUsageOut, void* pUserData)",
            "bool (*pEvaluate)(xllm_session*, const char* sSummary,\n        xllm_compaction_quality* pQuality, void* pUserData)",
            "void (*pOnCommitted)(xllm_session*, const xllm_session_summary*, void* pUserData)",
            "void* pUserData",
            "uint32_t uReserved[4]",
        ],
        "xllm_compaction_plan": [
            "uint64_t uThroughSequence",
            "uint64_t uPrefixThroughSequence",
            "uint32_t uReserved[3]",
        ],
        "xllm_session_event": [
            "xllm_session_event_type eType", "uint64_t uTurn", "uint64_t uSeqFrom", "uint64_t uSeqTo",
            "const xllm_session_stats* pStats", "const char* sText",
        ],
        "xllm_session_hooks": [
            "xllm_render_action (*pRenderMessage)(xllm_session*, uint64_t uSequence,\n"
            "        uint64_t uTurn, uint32_t uEntryFlags, xllm_message* pWork, void* pUserData)",
            "bool (*pRenderSummary)(xllm_session*, const xllm_session_summary*,\n"
            "        xllm_message* pWork, void* pUserData)",
            "bool (*pRenderComplete)(xllm_session*, xllm_request* pRequest, void* pUserData)",
            "void (*pOnEvent)(xllm_session*, const xllm_session_event* pEvent, void* pUserData)",
            "void* pUserData", "uint32_t uReserved[4]",
        ],
        "xllm_session_restore_options": [
            "uint32_t uSize, uAbiVersion", "size_t iMaxSnapshotBytes, iMaxJournalBytes, iMaxValues, iMaxRecords",
            "uint32_t uMaxDepth, uReserved0", "uint64_t uDeadline",
            "const xcancel* pCancel", "const xllm_session_config* pConfigIfNew",
        ],
        "xllm_compaction_quality": [
            "uint32_t uRequiredSections", "uint32_t uPresentSections", "uint32_t uMissingSections",
            "uint32_t uMinimumSummaryTokens", "uint32_t uMaximumSummaryTokens", "uint64_t uSourceTokens",
            "uint64_t uSummaryTokens", "bool bAccepted", "size_t uSummaryBytes", "size_t uMaximumSummaryBytes",
        ],
        "xllm_file_ledger": ["const char* const* psReadFiles", "size_t iReadFileCount", "const char* const* psModifiedFiles", "size_t iModifiedFileCount"],
        "xllm_pending_tool_call": ["uint64_t uTurn", "const char* sId", "const char* sName", "const char* sArgumentsJson"],
        "xllm_session_entry_view": ["size_t iSize", "uint64_t uSequence", "uint64_t uTurn", "uint32_t uFlags", "const xllm_message* pMessage"],
        "xllm_session_summary": ["const char* sText", "uint64_t uThroughSequence", "uint32_t uGeneration", "uint64_t uPromptTokensAtBirth", "uint64_t uOutputTokensAtBirth"],
        "xllm_session_tail": ["uint64_t uTurn", "xllm_role eRole", "bool bHasMessage"],
        "xllm_run_policy": [
            "uint32_t uMaxRounds", "const char* sModel", "xcancel* pCancel", "uint64_t uDeadline",
            "bool (*pOnRound)(xllm_session* pSession, uint32_t uRound,\n"
            "        const xllm_response* pResponse, size_t iPendingToolCalls, void* pUserData)",
            "void* pUserData", "uint32_t uReserved[4]",
        ],
        "xllm_run_summary": [
            "uint32_t uRounds", "uint32_t uToolCalls", "bool bStoppedByPolicy", "char* sFinalText",
            "xllm_usage tLastUsage", "uint32_t uReserved[4]",
        ],
        "xllm_session_budget": [
            "uint32_t uSize",
            "uint32_t uAbiVersion",
            "xllm_window_mode eWindowMode",
            "uint32_t uReserved0",
            "uint64_t uContextWindowTokens",
            "uint64_t uMaxInputTokens",
            "uint64_t uInputBudgetTokens",
            "uint32_t uMaxOutputTokens",
            "uint32_t uOutputReserveTokens",
            "uint32_t uSafetyReserveTokens",
            "uint32_t uSummaryMaxTokens",
            "uint32_t uReserved[4]",
        ],
        "xllm_session_config": [
            "uint64_t uContextWindowTokens",
            "uint32_t uMaxOutputTokens",
            "uint32_t uOutputReserveTokens",
            "uint32_t uSafetyReserveTokens",
            "uint32_t uRecentTurnsToKeep",
            "uint32_t uToolPruneBytes",
            "uint32_t uSummaryMaxTokens",
            "uint32_t uSummaryMinTokens",
            "uint32_t uCompactionRequiredSections",
            "double fPruneTrigger",
            "double fCompactTrigger",
            "uint32_t uKeepRecentTokens",
            "uint32_t uSummaryMaxBytes",
            "uint32_t uUserMessageCapBytes",
            "uint32_t uToolResultCapBytes",
            "uint32_t uToolResultTotalCapBytes",
            "uint64_t uJournalMaxBytes",
            "const char* sSummaryStyle",
            "const char* sSnapshotPath",
            "xllm_window_mode eWindowMode",
            "uint64_t uMaxInputTokens",
            "xllm_session_durability eJournalDurability",
        ],
        "xllm_session_stats": [
            "uint64_t uContextWindowTokens",
            "uint64_t uInputBudgetTokens",
            "uint64_t uOutputReserveTokens",
            "uint64_t uRawActiveTokens",
            "uint64_t uRenderedActiveTokens",
            "uint64_t uPruneThresholdTokens",
            "uint64_t uCompactThresholdTokens",
            "uint64_t uCompactedThroughSequence",
            "uint64_t uCurrentTurn",
            "uint64_t uEntryCount",
            "uint64_t uCompactionCount",
            "uint64_t uJournalSequence",
            "uint32_t uNextMaxOutputTokens",
            "uint32_t uPendingToolCalls",
            "bool bJournalEnabled",
            "xllm_session_pressure ePressure",
            "uint64_t uFillExact",
            "uint64_t uIncrementMax",
            "uint64_t uCachedInputTokens",
            "uint64_t uSummaryTokensExact",
            "uint32_t uSummaryGeneration",
            "uint32_t uAutoCompactStreak",
            "bool bFillExactValid",
            "xllm_window_mode eWindowMode",
            "uint64_t uMaxInputTokens",
            "uint32_t uMaxOutputTokens",
            "uint32_t uSafetyReserveTokens",
        ],
    }
    for name, declarations in fields.items():
        record, = table["records"][name]
        if record["fieldDeclarations"] != declarations:
            raise ValueError(f"unexpected {name} fields")
    header = '@header("xlang_xllm_session_data.h")'
    close = 'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()'
    for key in ("config", "budget", "stats"):
        record = "xllm_session_" + key
        declarations = fields[record]
        owner = "Session" + key.title()
        init = ("xl6" if key == "stats" else "xllm") + owner + "Init"
        expected.extend([
            f'extern "xl6{owner}Rollback" {header} @no_raise @nonblocking @c_result("local_drop") func _drop{owner}({owner} value)',
            f'export extern "{record}*" class {owner} {header} @lifetime("owned") @policy("xl6{owner}Policy")',
            'native point handle',
            f'static extern "{init}" @no_raise @c_result("owned_view") @factory(0,_drop{owner}) @c_inplace("{record}") func open() as {owner}',
            close,
        ])
        if key == "config":
            expected.extend([
                'extern "xl6SessionStyleCopy" @no_raise @c_text_view(0) @c_result("bool_status") func setSummaryStyleCopy(string text)',
                'extern "xl6SessionPathCopy" @no_raise @c_text_view(0) @c_result("bool_status") func setSnapshotPathCopy(string text)',
                'extern "xl6SessionClearStyle" @no_raise func clearSummaryStyle()',
                'extern "xl6SessionClearPath" @no_raise func clearSnapshotPath()',
                'extern "xl6SessionConfigFromProfile" @no_raise @c_const(1) func initFromProfile(xllm.ModelProfile profile, xllm.ModelError issue) as bool',
                'extern "xl6SessionConfigFromBuiltin" @no_raise func initFromProfile(xllm.BuiltinProfile profile, xllm.ModelError issue) as bool',
            ])
        for declaration in declarations:
            c_type, field = declaration.rsplit(" ", 1)
            if field.startswith("uReserved"):
                continue
            member = field[1].lower() + field[2:]
            kind = {"uint64_t": "uint64", "bool": "bool", "double": "c_double", "const char*": "string?"}.get(c_type, "c_uint")
            convert = ' @c_result("cstring")' if kind == "string?" else ""
            expected.append(f'extern "{field}" @c_field{convert} get {member}() as {kind}')
            if key == "config" and not convert:
                expected.append(f'extern "{field}" @c_field let {member}({kind} value)')
        expected.append("end")
    expected.extend([
        'extern "xl6SessionRestoreOptionsRollback" @header("xlang_xllm_session_data.h") @no_raise @nonblocking @c_result("local_drop") func _dropSessionRestoreOptions(SessionRestoreOptions value)',
        'export extern "xllm_session_restore_options*" class SessionRestoreOptions @header("xlang_xllm_session_data.h") @lifetime("owned") @policy("xl6SessionRestoreOptionsPolicy")',
        'native point handle',
        'static extern "xllmSessionRestoreOptionsInit" @no_raise @c_result("owned_view") @factory(0,_dropSessionRestoreOptions) @c_inplace("xllm_session_restore_options") func open() as SessionRestoreOptions',
        'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
        'extern "uSize" @c_field get size() as c_uint',
        'extern "uAbiVersion" @c_field get abiVersion() as c_uint',
        'extern "iMaxSnapshotBytes" @c_field get maxSnapshotBytes() as c_size',
        'extern "iMaxSnapshotBytes" @c_field let maxSnapshotBytes(c_size value)',
        'extern "iMaxJournalBytes" @c_field get maxJournalBytes() as c_size',
        'extern "iMaxJournalBytes" @c_field let maxJournalBytes(c_size value)',
        'extern "iMaxValues" @c_field get maxValues() as c_size',
        'extern "iMaxValues" @c_field let maxValues(c_size value)',
        'extern "iMaxRecords" @c_field get maxRecords() as c_size',
        'extern "iMaxRecords" @c_field let maxRecords(c_size value)',
        'extern "uMaxDepth" @c_field get maxDepth() as c_uint',
        'extern "uMaxDepth" @c_field let maxDepth(c_uint value)',
        'extern "uDeadline" @c_field get deadline() as uint64',
        'extern "uDeadline" @c_field let deadline(uint64 value)',
        'end',
        'export extern "XL6SessionCompactionResult" struct CompactionResult @header("xlang_xllm_session_data.h")',
        'bool ok',
        'bool compacted',
        'end',
        'extern "xl6CompactionQualityRollback" @header("xlang_xllm_session_data.h") @no_raise @nonblocking @c_result("local_drop") func _dropCompactionQuality(CompactionQuality value)',
        'export extern "xllm_compaction_quality*" class CompactionQuality @header("xlang_xllm_session_data.h") @lifetime("owned") @policy("xl6CompactionQualityPolicy")',
        'native point handle',
        'static extern "xl6CompactionQualityInit" @no_raise @c_result("owned_view") @factory(0,_dropCompactionQuality) @c_inplace("xllm_compaction_quality") func open() as CompactionQuality',
        'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
        'extern "uRequiredSections" @c_field get requiredSections() as c_uint',
        'extern "uPresentSections" @c_field get presentSections() as c_uint',
        'extern "uMissingSections" @c_field get missingSections() as c_uint',
        'extern "uMinimumSummaryTokens" @c_field get minimumSummaryTokens() as c_uint',
        'extern "uMaximumSummaryTokens" @c_field get maximumSummaryTokens() as c_uint',
        'extern "uSourceTokens" @c_field get sourceTokens() as uint64',
        'extern "uSummaryTokens" @c_field get summaryTokens() as uint64',
        'extern "bAccepted" @c_field get accepted() as bool',
        'extern "uSummaryBytes" @c_field get summaryBytes() as c_size',
        'extern "uMaximumSummaryBytes" @c_field get maximumSummaryBytes() as c_size',
        'end',
        'extern "xl6SessionFreeSummary" @header("xlang_xllm_session_data.h") @no_raise func _dropNormalizedSummary(NormalizedSummary value)',
        'export extern "char*" class NormalizedSummary @header("xlang_xllm_session_data.h") @lifetime("owned") @policy("xl6NormalizedSummaryPolicy")',
        'native point handle',
        'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
        'extern "xl6NormalizedText" @no_raise @c_const(0) @c_result("cstring") get text() as string',
        'end',
        'extern "xl6SessionDestroyCompaction" @header("xlang_xllm_session_data.h") @no_raise func _dropCompaction(Compaction value)',
        'export extern "xllm_compaction*" class Compaction @header("xlang_xllm_session_data.h") @lifetime("owned") @policy("xl6CompactionPolicy") @scope("uint8_t")',
        'native point handle',
        'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
        'extern "xllmCompactionBegin" @no_raise func begin(xllm.ModelError issue) as bool',
        'extern "xllmCompactionAbort" @no_raise func abort(xllm.ModelError issue) as bool',
        'extern "xllmCompactionPrompt" @no_raise @c_const(0) @c_result("cstring") get prompt() as string?',
        'extern "xllmCompactionThroughSequence" @no_raise @c_const(0) get throughSequence() as uint64',
        'extern "xllmCompactionEstimatedTokens" @no_raise @c_const(0) get estimatedTokens() as uint64',
        'extern "xllmCompactionSetUsage" @no_raise @c_ref(0) func setUsage(xllm.Usage usage) as bool',
        'extern "xllmCompactionEvaluateSummary" @no_raise @c_const(0) @c_cstr(0) func evaluateSummary(string summary, CompactionQuality output, xllm.ModelError issue) as bool',
        'extern "xl6EvaluateNormalized" @no_raise @c_const(0) @c_const(1) func evaluateSummary(NormalizedSummary summary, CompactionQuality output, xllm.ModelError issue) as bool',
        'extern "xl6NormalizeSummary" @no_raise @c_const(0) @c_cstr(0) @c_result("owned_view") @factory(3,0,_dropNormalizedSummary) func normalizeSummary(string candidate, xllm.ModelError issue) as NormalizedSummary?',
        'end',
        'export extern "xllm_session_tail" struct SessionTail @header("xlang_xllm_session_data.h")',
        'uint64 uTurn',
        'c_uint eRole',
        'bool bHasMessage',
        'end',
        'extern "xl6XllmReleaseCompletion" @header("xlang_xllm_data.h") @no_raise func _dropSessionCompletion(xllm.Completion value)',
        f'extern "xl6SessionRelease" {header} @no_raise func _dropSession(Session value)',
        'export extern "xllm_message*" class RenderMessage @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "eRole" @c_field get role() as c_uint',
        'extern "sContent" @c_field @c_result("cstring") get content() as string?',
        'extern "sReasoningContent" @c_field @c_result("cstring") get reasoningContent() as string?',
        'extern "sToolCallId" @c_field @c_result("cstring") get toolCallId() as string?',
        'extern "sNative" @c_field @c_result("cstring") get nativeJson() as string?',
        'extern "iPartCount" @c_field get partCount() as c_size',
        'extern "iToolCallCount" @c_field get toolCallCount() as c_size',
        'extern "xl6XllmPartKindAt" @no_raise @c_const(0) @c_output(2,1) func partKindAt(c_size index) as c_uint',
        'extern "xl6XllmPartDataAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"bytes") func partDataAt(c_size index) as bytes',
        'extern "xl6XllmPartTextAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func partTextAt(c_size index) as string?',
        'extern "xl6XllmPartNativeTypeAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func partNativeTypeAt(c_size index) as string?',
        'extern "xl6XllmPartMediaTypeAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func partMediaTypeAt(c_size index) as string?',
        'extern "xl6XllmPartSourceUrlAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func partSourceUrlAt(c_size index) as string?',
        'extern "xl6XllmPartDetailAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func partDetailAt(c_size index) as string?',
        'extern "xl6XllmToolIdAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func toolIdAt(c_size index) as string?',
        'extern "xl6XllmToolNameAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func toolNameAt(c_size index) as string?',
        'extern "xl6XllmToolArgumentsAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func toolArgumentsAt(c_size index) as string?',
        'extern "xllmMessageSetContent" @no_raise @c_cstr(0) func setContent(string text) as bool',
        'extern "xllmMessageSetReasoning" @no_raise @c_cstr(0) func setReasoning(string text) as bool',
        'extern "xllmMessageSetReasoning" @no_raise @c_null(1,"const char*") func clearReasoning() as bool',
        'extern "xllmMessageSetToolCallId" @no_raise @c_cstr(0) func setToolCallId(string id) as bool',
        'extern "xllmMessageSetToolCallId" @no_raise @c_null(1,"const char*") func clearToolCallId() as bool',
        'extern "xllmMessageAddToolCall" @no_raise @c_cstr(0) @c_cstr(1) @c_cstr(2) func addToolCall(string id, string name, string argumentsJson) as bool',
        'extern "xllmMessageAddToolCall" @no_raise @c_cstr(0) @c_cstr(1) @c_null(3,"const char*") func addToolCall(string id, string name) as bool',
        'extern "xllmMessageAddPart" @no_raise @c_const(1) func addPart(xllm.Part part) as bool',
        'extern "xllmMessageSetNative" @no_raise @c_cstr(0) func setNative(string json) as bool',
        'extern "xllmMessageHasReplay" @no_raise @c_const(0) func hasReplay() as bool',
        'extern "xllmEstimateMessageTokens" @no_raise @c_const(0) func estimateTokens() as uint64',
        'end',
        'export extern "const xllm_session_summary*" class SummaryView @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "sText" @c_field @c_result("cstring") get text() as string?',
        'extern "uThroughSequence" @c_field get throughSequence() as uint64',
        'extern "uGeneration" @c_field get generation() as c_uint',
        'extern "uPromptTokensAtBirth" @c_field get promptTokensAtBirth() as uint64',
        'extern "uOutputTokensAtBirth" @c_field get outputTokensAtBirth() as uint64',
        'end',
        'export extern "xllm_request*" class RenderRequest @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "iMessageCount" @c_field get messageCount() as c_size',
        'extern "iToolCount" @c_field get toolCount() as c_size',
        'extern "xllmRequestAddTextMessage" @no_raise @c_cstr(1) func addTextMessage(c_uint role, string text) as bool',
        'extern "xllmRequestAddToolResult" @no_raise @c_cstr(0) @c_cstr(1) func addToolResult(string id, string text) as bool',
        'extern "xllmRequestAddTool" @no_raise @c_cstr(0) @c_cstr(1) @c_cstr(2) func addTool(string name, string description, string parametersJson, bool strict) as bool',
        'end',
        'export extern "const xllm_session_event*" class SessionEvent @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "eType" @c_field get kind() as c_uint',
        'extern "uTurn" @c_field get turn() as uint64',
        'extern "uSeqFrom" @c_field get fromSequence() as uint64',
        'extern "uSeqTo" @c_field get toSequence() as uint64',
        'extern "sText" @c_field @c_result("cstring") get text() as string?',
        'extern "xl6SessionEventStats" @no_raise func getStats(SessionStats output) as bool',
        'end',
        'export extern "const xllm_request*" class TestRequest @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "iMessageCount" @c_field get messageCount() as c_size',
        'extern "iToolCount" @c_field get toolCount() as c_size',
        'extern "sModel" @c_field @c_result("cstring") get model() as string?',
        'extern "sReasoningEffort" @c_field @c_result("cstring") get reasoningEffort() as string?',
        'extern "sNamedTool" @c_field @c_result("cstring") get namedTool() as string?',
        'extern "uReasoningBudgetTokens" @c_field get reasoningBudgetTokens() as c_uint',
        'extern "uMaxOutputTokens" @c_field get maxOutputTokens() as c_uint',
        'extern "fTemperature" @c_field get temperature() as c_double',
        'extern "bHasTemperature" @c_field get hasTemperature() as bool',
        'extern "fTopP" @c_field get topP() as c_double',
        'extern "bHasTopP" @c_field get hasTopP() as bool',
        'extern "sStop" @c_field @c_result("cstring") get stop() as string?',
        'extern "bParallelToolCalls" @c_field get parallelToolCalls() as bool',
        'extern "eToolChoice" @c_field get toolChoice() as c_uint',
        'extern "eJsonMode" @c_field get jsonMode() as c_uint',
        'extern "bStream" @c_field get stream() as bool',
        'extern "sExtraBodyJson" @c_field @c_result("cstring") get extraBodyJson() as string?',
        'extern "uDeadline" @c_field get deadline() as uint64',
        'extern "iTimeout" @c_field get timeout() as int64',
        'extern "xl6XllmRequestMessageRoleAt" @no_raise @c_output(2,1) func messageRoleAt(c_size index) as c_uint',
        'extern "xl6XllmRequestMessageContentAt" @no_raise @c_output(2,1) @c_output_view(2,"cstring") func messageContentAt(c_size index) as string?',
        'extern "xl6XllmRequestMessageReasoningAt" @no_raise @c_output(2,1) @c_output_view(2,"cstring") func messageReasoningAt(c_size index) as string?',
        'extern "xl6XllmRequestMessageToolCallIdAt" @no_raise @c_output(2,1) @c_output_view(2,"cstring") func messageToolCallIdAt(c_size index) as string?',
        'extern "xl6XllmRequestMessageNativeAt" @no_raise @c_output(2,1) @c_output_view(2,"cstring") func messageNativeAt(c_size index) as string?',
        'extern "xl6XllmRequestMessagePartCountAt" @no_raise @c_output(2,1) func messagePartCountAt(c_size index) as c_size',
        'extern "xl6XllmRequestMessageToolCallCountAt" @no_raise @c_output(2,1) func messageToolCallCountAt(c_size index) as c_size',
        'extern "xl6XllmRequestToolNameAt" @no_raise @c_output(2,1) @c_output_view(2,"cstring") func toolNameAt(c_size index) as string?',
        'extern "xl6XllmRequestToolDescriptionAt" @no_raise @c_output(2,1) @c_output_view(2,"cstring") func toolDescriptionAt(c_size index) as string?',
        'extern "xl6XllmRequestToolParametersAt" @no_raise @c_output(2,1) @c_output_view(2,"cstring") func toolParametersAt(c_size index) as string?',
        'extern "xl6XllmRequestToolStrictAt" @no_raise @c_output(2,1) func toolStrictAt(c_size index) as bool',
        'extern "xl6XllmCopyInput" @no_raise func copyMessageAt(c_size index, xllm.Message output) as bool',
        'extern "xl6SessionTestCancelled" @no_raise func cancelled() as bool',
        'end',
        'export extern "const xllm_stream_callbacks*" class TestStream @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "xl6SessionTestStreamReady" @no_raise get hasEvent() as bool',
        'end',
        'export extern "xllm_error*" class TestError @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "eCode" @c_field get code() as c_uint',
        'extern "eCode" @c_field let code(c_uint value)',
        'extern "iTransportStatus" @c_field get transportStatus() as c_int',
        'extern "iTransportStatus" @c_field let transportStatus(c_int value)',
        'extern "iHttpStatus" @c_field get httpStatus() as c_int',
        'extern "iHttpStatus" @c_field let httpStatus(c_int value)',
        'extern "xl6SessionTestMessage" @no_raise @c_text_view(0) func setMessageCopy(string message) as bool',
        'end',
        'export extern "XL6TestResponse*" class TestReply @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "xl6SessionTestHasReply" @no_raise get ready() as bool',
        'extern "xl6XllmReplyCopy" @no_raise @c_const(1) @c_ref(1) func setMessageCopy(xllm.Message assistant, xllm.Usage usage, c_uint finish=0) as bool',
        'extern "xl6SessionTestText" @no_raise @c_cstr(0) @c_ref(1) func setTextCopy(string text, xllm.Usage usage, c_uint finish=0) as bool',
        'extern "xl6SessionTestForward" @no_raise func forward(xllm.Client client, TestRequest request, TestStream? stream, TestError? issue) as c_int',
        'extern "xl6SessionTestClear" @no_raise func clear()',
        'end',
        'export typedef TestCall = func(TestRequest, TestStream?, TestReply, TestError?) as c_int',
        'export extern "const xllm_session_stats*" class StatsView @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "uContextWindowTokens" @c_field get contextWindowTokens() as uint64',
        'extern "uInputBudgetTokens" @c_field get inputBudgetTokens() as uint64',
        'extern "uOutputReserveTokens" @c_field get outputReserveTokens() as uint64',
        'extern "uRawActiveTokens" @c_field get rawActiveTokens() as uint64',
        'extern "uRenderedActiveTokens" @c_field get renderedActiveTokens() as uint64',
        'extern "uPruneThresholdTokens" @c_field get pruneThresholdTokens() as uint64',
        'extern "uCompactThresholdTokens" @c_field get compactThresholdTokens() as uint64',
        'extern "uCompactedThroughSequence" @c_field get compactedThroughSequence() as uint64',
        'extern "uCurrentTurn" @c_field get currentTurn() as uint64',
        'extern "uEntryCount" @c_field get entryCount() as uint64',
        'extern "uCompactionCount" @c_field get compactionCount() as uint64',
        'extern "uJournalSequence" @c_field get journalSequence() as uint64',
        'extern "uNextMaxOutputTokens" @c_field get nextMaxOutputTokens() as c_uint',
        'extern "uPendingToolCalls" @c_field get pendingToolCalls() as c_uint',
        'extern "bJournalEnabled" @c_field get journalEnabled() as bool',
        'extern "ePressure" @c_field get pressure() as c_uint',
        'extern "uFillExact" @c_field get fillExact() as uint64',
        'extern "uIncrementMax" @c_field get incrementMax() as uint64',
        'extern "uCachedInputTokens" @c_field get cachedInputTokens() as uint64',
        'extern "uSummaryTokensExact" @c_field get summaryTokensExact() as uint64',
        'extern "uSummaryGeneration" @c_field get summaryGeneration() as c_uint',
        'extern "uAutoCompactStreak" @c_field get autoCompactStreak() as c_uint',
        'extern "bFillExactValid" @c_field get fillExactValid() as bool',
        'extern "eWindowMode" @c_field get windowMode() as c_uint',
        'extern "uMaxInputTokens" @c_field get maxInputTokens() as uint64',
        'extern "uMaxOutputTokens" @c_field get maxOutputTokens() as c_uint',
        'extern "uSafetyReserveTokens" @c_field get safetyReserveTokens() as c_uint',
        'end',
        'export extern "xllm_compaction_plan*" class CompactionPlan @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "uThroughSequence" @c_field get throughSequence() as uint64',
        'extern "uThroughSequence" @c_field let throughSequence(uint64 value)',
        'extern "uPrefixThroughSequence" @c_field get prefixThroughSequence() as uint64',
        'extern "uPrefixThroughSequence" @c_field let prefixThroughSequence(uint64 value)',
        'end',
        'export extern "xllm_compaction_quality*" class QualityReport @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "uRequiredSections" @c_field get requiredSections() as c_uint',
        'extern "uRequiredSections" @c_field let requiredSections(c_uint value)',
        'extern "uPresentSections" @c_field get presentSections() as c_uint',
        'extern "uPresentSections" @c_field let presentSections(c_uint value)',
        'extern "uMissingSections" @c_field get missingSections() as c_uint',
        'extern "uMissingSections" @c_field let missingSections(c_uint value)',
        'extern "uMinimumSummaryTokens" @c_field get minimumSummaryTokens() as c_uint',
        'extern "uMinimumSummaryTokens" @c_field let minimumSummaryTokens(c_uint value)',
        'extern "uMaximumSummaryTokens" @c_field get maximumSummaryTokens() as c_uint',
        'extern "uMaximumSummaryTokens" @c_field let maximumSummaryTokens(c_uint value)',
        'extern "uSourceTokens" @c_field get sourceTokens() as uint64',
        'extern "uSourceTokens" @c_field let sourceTokens(uint64 value)',
        'extern "uSummaryTokens" @c_field get summaryTokens() as uint64',
        'extern "uSummaryTokens" @c_field let summaryTokens(uint64 value)',
        'extern "bAccepted" @c_field get accepted() as bool',
        'extern "bAccepted" @c_field let accepted(bool value)',
        'extern "uSummaryBytes" @c_field get summaryBytes() as c_size',
        'extern "uSummaryBytes" @c_field let summaryBytes(c_size value)',
        'extern "uMaximumSummaryBytes" @c_field get maximumSummaryBytes() as c_size',
        'extern "uMaximumSummaryBytes" @c_field let maximumSummaryBytes(c_size value)',
        'end',
        'export extern "xllm_usage*" class SummaryUsage @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "uInputTokens" @c_field get inputTokens() as uint64',
        'extern "uInputTokens" @c_field let inputTokens(uint64 value)',
        'extern "uOutputTokens" @c_field get outputTokens() as uint64',
        'extern "uOutputTokens" @c_field let outputTokens(uint64 value)',
        'extern "uTotalTokens" @c_field get totalTokens() as uint64',
        'extern "uTotalTokens" @c_field let totalTokens(uint64 value)',
        'extern "uCachedInputTokens" @c_field get cachedInputTokens() as uint64',
        'extern "uCachedInputTokens" @c_field let cachedInputTokens(uint64 value)',
        'extern "uCacheWriteTokens" @c_field get cacheWriteTokens() as uint64',
        'extern "uCacheWriteTokens" @c_field let cacheWriteTokens(uint64 value)',
        'extern "uReasoningTokens" @c_field get reasoningTokens() as uint64',
        'extern "uReasoningTokens" @c_field let reasoningTokens(uint64 value)',
        'end',
        'export extern "const char*" class CompactionText @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "strlen" @no_raise get length() as c_size',
        'extern "xrtStrDup" @owned func copy() as string',
        'end',
        'export extern "XL6SessionText*" class CompactionOutput @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "xl6SessionOutputText" @no_raise @c_result("cstring") get text() as string?',
        'extern "xl6SessionOutputCopy" @no_raise @c_text_view(0) func setTextCopy(string text) as bool',
        'end',
        'export extern "const xllm_compaction_ops*" class CompactionDefaults @header("xlang_xllm_session_data.h") @lifetime("caller")',
        'native point handle',
        'static extern "xllmSessionDefaultCompactionOps" @no_raise func get() as CompactionDefaults',
        'extern "xl6DefaultShould" @no_raise func shouldCompact(RoundSession writer, StatsView stats) as c_uint',
        'extern "xl6DefaultPlan" @no_raise func plan(RoundSession writer, uint64 previous, CompactionPlan output) as bool',
        'extern "xl6DefaultSerialize" @no_raise func serialize(RoundSession writer, uint64 start, uint64 last, CompactionOutput output) as bool',
        'extern "xl6DefaultBuildPrompt" @no_raise func buildPrompt(RoundSession writer, CompactionText? previous, CompactionText? candidates, CompactionOutput output) as bool',
        'extern "xl6DefaultEvaluate" @no_raise func evaluate(RoundSession writer, CompactionText text, QualityReport output) as bool',
        'extern "xl6DefaultHasSummarize" @no_raise get hasSummarizer() as bool',
        'extern "xl6DefaultHasCommitted" @no_raise get hasCommitObserver() as bool',
        'end',
        'export typedef ShouldCompact = func(RoundSession, StatsView) as c_uint',
        'export typedef PlanCompaction = func(RoundSession, uint64, CompactionPlan) as bool',
        'export typedef SerializeCandidates = func(RoundSession, uint64, uint64, CompactionOutput) as bool',
        'export typedef BuildPrompt = func(RoundSession, CompactionText?, CompactionText?, CompactionOutput) as bool',
        'export typedef Summarize = func(RoundSession, CompactionText, CompactionOutput, SummaryUsage) as bool',
        'export typedef EvaluateSummary = func(RoundSession, CompactionText, QualityReport) as bool',
        'export typedef OnCommitted = func(RoundSession, SummaryView)',
        'export typedef MessageHook = func(RoundSession, uint64, uint64, c_uint, RenderMessage) as c_uint',
        'export typedef SummaryHook = func(RoundSession, SummaryView, RenderMessage) as bool',
        'export typedef RequestHook = func(RoundSession, RenderRequest) as bool',
        'export typedef EventHook = func(RoundSession, SessionEvent)',
        'export extern "xllm_request*" class ToolList @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "iMessageCount" @c_field get messageCount() as c_size',
        'extern "iToolCount" @c_field get toolCount() as c_size',
        'extern "xllmRequestAddTool" @no_raise @c_cstr(0) @c_cstr(1) @c_cstr(2) func addTool(string name, string description, string parametersJson, bool strict) as bool',
        'end',
        'export extern "const xllm_tool_call*" class ToolCall @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "sId" @c_field @c_result("cstring") get id() as string?',
        'extern "sName" @c_field @c_result("cstring") get name() as string?',
        'extern "sArgumentsJson" @c_field @c_result("cstring") get argumentsJson() as string?',
        'end',
        'export extern "const xllm_executor_ctx*" class ToolContext @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "uTurn" @c_field get turn() as uint64',
        'extern "uRound" @c_field get round() as uint64',
        'extern "uDeadline" @c_field get deadline() as uint64',
        'extern "xl6ToolCancelled" @no_raise func cancelled() as bool',
        'end',
        'export extern "xllm_executor_result*" class ToolResult @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "bSuccess" @c_field get success() as bool',
        'extern "bSuccess" @c_field let success(bool value)',
        'extern "uFlags" @c_field get flags() as c_uint',
        'extern "uFlags" @c_field let flags(c_uint value)',
        'extern "xl6ToolSetText" @no_raise @c_text_view(0) @c_result("bool_status") func setTextCopy(string text)',
        'extern "xl6ToolSetImage" @no_raise @c_span(0,"const uint8_t*","size_t") @c_text_view(1) @c_result("bool_status") func setImageCopy(bytes data, string mediaType)',
        'extern "xl6ToolClearImage" @no_raise func clearImage()',
        'end',
        'export extern "xllm_session*" class RoundSession @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "xllmSessionGetState" @no_raise @c_const(0) get state() as c_uint',
        'extern "xllmSessionCurrentTurn" @no_raise @c_const(0) get currentTurn() as uint64',
        'extern "xllmSessionEntryCount" @no_raise @c_const(0) get entryCount() as c_size',
        'extern "xllmSessionPendingToolCallCount" @no_raise @c_const(0) get pendingToolCallCount() as c_size',
        'extern "xllmSessionGetBudget" @no_raise @c_const(0) func getBudget(SessionBudget output) as bool',
        'extern "xllmSessionGetStats" @no_raise @c_const(0) func getStats(SessionStats output) as bool',
        'extern "xllmSessionLastSequence" @no_raise @c_const(0) get lastSequence() as uint64',
        'extern "xl6SessionReadFileCount" @no_raise @c_const(0) get readFileCount() as c_size',
        'extern "xl6SessionModifiedFileCount" @no_raise @c_const(0) get modifiedFileCount() as c_size',
        'extern "xl6SessionReadFileAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func readFileAt(c_size index) as string',
        'extern "xl6SessionModifiedFileAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func modifiedFileAt(c_size index) as string',
        'extern "xl6SessionHasPending" @no_raise @c_const(0) func hasPendingToolCall(c_size index) as bool',
        'extern "xl6SessionPendingTurnAt" @no_raise @c_const(0) @c_output(2,1) func pendingToolTurnAt(c_size index) as uint64',
        'extern "xl6SessionPendingIdAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func pendingToolIdAt(c_size index) as string?',
        'extern "xl6SessionPendingNameAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func pendingToolNameAt(c_size index) as string?',
        'extern "xl6SessionPendingArgumentsAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func pendingToolArgumentsAt(c_size index) as string?',
        'extern "xl6SessionSummaryText" @no_raise @c_const(0) @c_result("cstring") get summaryText() as string?',
        'extern "xl6SessionSummaryThrough" @no_raise @c_const(0) get summaryThroughSequence() as uint64',
        'extern "xl6SessionSummaryGeneration" @no_raise @c_const(0) get summaryGeneration() as c_uint',
        'extern "xl6SessionSummaryPrompt" @no_raise @c_const(0) get summaryPromptTokensAtBirth() as uint64',
        'extern "xl6SessionSummaryOutput" @no_raise @c_const(0) get summaryOutputTokensAtBirth() as uint64',
        'end',
        'export extern "const xllm_response*" class RoundResponse @header("xlang_xllm_session_data.h") @lifetime("callback")',
        'native point handle',
        'extern "sId" @c_field @c_result("cstring") get id() as string?',
        'extern "sModel" @c_field @c_result("cstring") get model() as string?',
        'extern "sContent" @c_field @c_result("cstring") get content() as string?',
        'extern "sReasoningContent" @c_field @c_result("cstring") get reasoningContent() as string?',
        'extern "sRefusal" @c_field @c_result("cstring") get refusal() as string?',
        'extern "sFinishReason" @c_field @c_result("cstring") get finishReason() as string?',
        'extern "eFinish" @c_field get finish() as c_uint',
        'extern "sRequestId" @c_field @c_result("cstring") get requestId() as string?',
        'extern "sResponsesReplay" @c_field @c_result("cstring") get responsesReplay() as string?',
        'extern "iBlockCount" @c_field get blockCount() as c_size',
        'extern "iToolCallCount" @c_field get toolCallCount() as c_size',
        'extern "iToolCallCap" @c_field get toolCallCapacity() as c_size',
        'extern "tUsage" @c_field get usage() as xllm.Usage',
        'extern "uHttpStatus" @c_field get httpStatus() as c_uint',
        'extern "tStats" @c_field get stats() as xllm.Stats',
        'extern "xl6XllmResponseBlockKindAt" @no_raise @c_output(2,1) func blockKindAt(c_size index) as c_uint',
        'extern "xl6XllmResponseBlockTextAt" @no_raise @c_output(2,1) @c_output_view(2,"cstring") func blockTextAt(c_size index) as string?',
        'extern "xl6XllmResponseBlockToolIndexAt" @no_raise @c_output(2,1) func blockToolIndexAt(c_size index) as c_size',
        'extern "xl6XllmResponseBlockNativeAt" @no_raise @c_output(2,1) @c_output_view(2,"cstring") func blockNativeAt(c_size index) as string?',
        'extern "xl6XllmResponseToolIdAt" @no_raise @c_output(2,1) @c_output_view(2,"cstring") func toolIdAt(c_size index) as string?',
        'extern "xl6XllmResponseToolNameAt" @no_raise @c_output(2,1) @c_output_view(2,"cstring") func toolNameAt(c_size index) as string?',
        'extern "xl6XllmResponseToolArgumentsAt" @no_raise @c_output(2,1) @c_output_view(2,"cstring") func toolArgumentsAt(c_size index) as string?',
        'end',
        'export typedef ListTools = func(ToolList) as bool',
        'export typedef ExecuteTool = func(ToolCall, ToolContext, ToolResult) as bool',
        'export typedef RoundGuard = func(RoundSession, c_uint, RoundResponse, c_size) as bool',
        'extern "xl6RunPolicyRollback" @header("xlang_xllm_session_data.h") @no_raise @nonblocking @c_result("local_drop") func _dropRunPolicy(RunPolicy value)',
        'extern "xl6RunSummaryRelease" @header("xlang_xllm_session_data.h") @no_raise func _dropRunSummary(RunSummary value)',
        'export extern "xllm_run_policy*" class RunPolicy @header("xlang_xllm_session_data.h") @lifetime("owned") @policy("xl6RunOptionsPolicy")',
        'native point handle',
        'static extern "xllmRunPolicyInit" @no_raise @c_result("owned_view") @factory(0,_dropRunPolicy) @c_inplace("xllm_run_policy") func open() as RunPolicy',
        'extern "uMaxRounds" @c_field get maxRounds() as c_uint',
        'extern "uMaxRounds" @c_field let maxRounds(c_uint value)',
        'extern "uDeadline" @c_field get deadline() as uint64',
        'extern "uDeadline" @c_field let deadline(uint64 value)',
        'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
        'end',
        'export extern "xllm_run_summary*" class RunSummary @header("xlang_xllm_session_data.h") @lifetime("owned") @policy("xl6RunSummaryPolicy")',
        'native point handle',
        'extern "xl6RunStatus" @no_raise @c_const(0) func result() as c_int',
        'extern "xl6RunTransportMessage" @no_raise @c_const(0) @c_result("cstring") func transportMessage() as string?',
        'extern "xl6RunTransportDomain" @no_raise @c_const(0) @c_result("cstring") func transportDomain() as string?',
        'extern "xl6RunTransportCode" @no_raise @c_const(0) func transportCode() as c_int',
        'extern "xl6RunTransportKind" @no_raise @c_const(0) func transportKind() as c_int',
        'extern "uRounds" @c_field get rounds() as c_uint',
        'extern "uToolCalls" @c_field get toolCalls() as c_uint',
        'extern "bStoppedByPolicy" @c_field get stoppedByPolicy() as bool',
        'extern "sFinalText" @c_field @c_result("cstring") get finalText() as string?',
        'extern "tLastUsage" @c_field get lastUsage() as xllm.Usage',
        'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
        'end',
        f'export extern "xllm_session*" class Session {header} @lifetime("owned") @policy("xl6SessionPolicy") @scope("uint8_t")',
        'native point handle',
    ])


def session_methods(table, expected, functions):
    proc = table["callbacks"].get("xllm_test_call_proc", [])
    if len(proc) != 1 or " ".join(proc[0]["declaration"].split()) != (
            "typedef xllm_result (*xllm_test_call_proc)(void* pUserData, const xllm_request* pRequest, "
            "const xllm_stream_callbacks* pCallbacks, xllm_response** ppResponse, xllm_error* pError);"):
        raise ValueError("review test call input, stream, response and diagnostic ABI")
    expected.extend([
        'static extern "xl6SessionOpen" @no_raise @c_const(1) @c_result("owned_view") @factory(2,0,_dropSession) func open(xllm.ModelError issue, SessionConfig? config=null) as Session?',
        'static extern "xl6SessionOpenForProfile" @no_raise @c_const(0) @c_const(2) @c_result("owned_view") @factory(3,0,_dropSession) func openForProfile(xllm.ModelProfile profile, xllm.ModelError issue, SessionConfig? overrides=null) as Session?',
        'static extern "xl6SessionOpenForBuiltin" @no_raise @c_const(2) @c_result("owned_view") @factory(3,0,_dropSession) func openForProfile(xllm.BuiltinProfile profile, xllm.ModelError issue, SessionConfig? overrides=null) as Session?',
        'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
        'extern "xl6SessionApplyProfile" @no_raise @c_const(1) @c_const(3) func applyProfile(xllm.ModelProfile profile, xllm.ModelError issue, SessionConfig? overrides=null) as bool',
        'extern "xl6SessionApplyBuiltin" @no_raise @c_const(3) func applyProfile(xllm.BuiltinProfile profile, xllm.ModelError issue, SessionConfig? overrides=null) as bool',
        'extern "xl6SessionCopyConfig" @no_raise @c_const(0) @c_output(2,1) func copyConfig(SessionConfig output) as bool',
        'extern "xllmSessionGetBudget" @no_raise @c_const(0) func getBudget(SessionBudget output) as bool',
        'extern "xllmSessionGetStats" @no_raise @c_const(0) func getStats(SessionStats output) as bool',
        'extern "xllmSessionGetState" @no_raise @c_const(0) get state() as c_uint',
        'extern "xl6SessionBeginTurn" @no_raise func beginTurn() as uint64',
        'extern "xllmSessionCurrentTurn" @no_raise @c_const(0) get currentTurn() as uint64',
        'extern "xllmSessionLastSequence" @no_raise @c_const(0) get lastSequence() as uint64',
        'extern "xllmSessionEntryCount" @no_raise @c_const(0) get entryCount() as c_size',
        'extern "xl6SessionClear" @no_raise func clear(xllm.ModelError issue) as bool',
        'extern "xllmSessionBeginModelCall" @no_raise func beginModelCall(xllm.ModelError issue) as bool',
        'extern "xllmSessionAbortModelCall" @no_raise func abortModelCall(xllm.ModelError issue) as bool',
        'extern "xl6SessionAddMessage" @no_raise @c_const(2) func addMessage(uint64 turn, xllm.Message message, c_uint flags=0) as bool',
        'extern "xl6SessionAddText" @no_raise @c_cstr(2) func addText(uint64 turn, c_uint role, string text, c_uint flags=0) as bool',
        'extern "xl6SessionBuildRequestView" @no_raise @c_control(0) @c_output(3,1) func buildRequestView(xllm.Request output, xllm.ModelError issue) as bool',
        'static extern "xl6SessionOpenTest" @no_raise @c_owned_callback(0,-1,"XL6SessionCallbackOwner",-1,"first") @c_const(2) @c_result("owned_view") @factory(5,0,_dropSession) func openForTest(TestCall callback, xllm.ModelError issue, SessionConfig? config=null) as Session?',
        'static extern "xl6SessionOpenBound" @no_raise @c_const(2) @c_result("owned_view") @factory(3,0,_dropSession) func openBound(xllm.Client client, xllm.ModelError issue, SessionConfig? config=null) as Session?',
        'extern "xl6SessionSetTest" @no_raise @c_owned_callback(0,-1,"XL6SessionCallbackOwner",-1,"first") func setTestCall(TestCall? callback=null) as bool',
        'extern "xl6SessionBindClient" @no_raise func bindClient(xllm.Client client) as bool',
        'extern "xl6SessionForwardDriver" @no_raise @c_const(1) func forwardDriver(Session source) as bool',
        'extern "xl6SessionDispatchRequest" @no_raise @c_const(1) @c_null(2,"const xllm_stream_callbacks*") @c_result("owned_view") @factory(3,0,_dropSessionCompletion) func dispatchRequest(xllm.Request request, xllm.ModelError issue) as xllm.Completion',
        'extern "xl6SessionDispatchRequestEvents" @no_raise @c_const(1) @c_owned_callback(2,-1,"XL6XllmCallbackOwner",0,"first") @c_result("owned_view") @factory(6,0,_dropSessionCompletion) func dispatchRequest(xllm.Request request, xllm.ModelError issue, xllm.EventHandler onEvent) as xllm.Completion',
        'extern "xl6SessionComplete" @no_raise @c_null(1,"const xllm_stream_callbacks*") @c_result("owned_view") @factory(2,0,_dropSessionCompletion) func complete(xllm.ModelError issue) as xllm.Completion',
        'extern "xl6SessionCompleteEvents" @no_raise @c_owned_callback(1,-1,"XL6XllmCallbackOwner",0,"first") @c_result("owned_view") @factory(5,0,_dropSessionCompletion) func complete(xllm.ModelError issue, xllm.EventHandler onEvent) as xllm.Completion',
        'extern "xl6SessionSetStrategy" @no_raise @c_pack(1,"xllm_compaction_ops",0,7) @c_pack_callback_group(1,"pUserData",2,"optional") @c_pack_field(1,"pShouldCompact",0,"owned_callback") @c_pack_field(1,"pPlan",1,"owned_callback") @c_pack_field(1,"pSerialize",2,"owned_callback") @c_pack_field(1,"pBuildPrompt",3,"owned_callback") @c_pack_field(1,"pSummarize",4,"owned_callback") @c_pack_field(1,"pEvaluate",5,"owned_callback") @c_pack_field(1,"pOnCommitted",6,"owned_callback") @c_owned_callback(0,-1,"XL6SessionCallbackOwner",0) @c_owned_callback(1,-1,"XL6SessionCallbackOwner",0) @c_owned_callback(2,-1,"XL6SessionCallbackOwner",0) @c_owned_callback(3,-1,"XL6SessionCallbackOwner",0) @c_owned_callback(4,-1,"XL6SessionCallbackOwner",0) @c_owned_callback(5,-1,"XL6SessionCallbackOwner",0) @c_owned_callback(6,-1,"XL6SessionCallbackOwner",0) func setCompactionOps(ShouldCompact? shouldCompact=null, PlanCompaction? plan=null, SerializeCandidates? serialize=null, BuildPrompt? buildPrompt=null, Summarize? summarize=null, EvaluateSummary? evaluate=null, OnCommitted? onCommitted=null) as bool',
        'extern "xl6SessionSetHooks" @no_raise @c_pack(1,"xllm_session_hooks",0,4) @c_pack_callback_group(1,"pUserData",2,"optional") @c_pack_field(1,"pRenderMessage",0,"owned_callback") @c_pack_field(1,"pRenderSummary",1,"owned_callback") @c_pack_field(1,"pRenderComplete",2,"owned_callback") @c_pack_field(1,"pOnEvent",3,"owned_callback") @c_owned_callback(0,-1,"XL6SessionCallbackOwner",0) @c_owned_callback(1,-1,"XL6SessionCallbackOwner",0) @c_owned_callback(2,-1,"XL6SessionCallbackOwner",0) @c_owned_callback(3,-1,"XL6SessionCallbackOwner",0) func setHooks(MessageHook? renderMessage=null, SummaryHook? renderSummary=null, RequestHook? renderComplete=null, EventHook? onEvent=null) as bool',
        'extern "xl6SessionRunDefault" @no_raise @c_null(2,"xvalue*") @c_const(7) @c_result("owned_view") @factory(5,0,_dropRunSummary) @c_sync_callback(2,-1,0,"first","xlang_xllm_session_data.h") @c_sync_callback(3,-1,0,"first","xlang_xllm_session_data.h") @c_sync_callback(4,-1,0,"first","xlang_xllm_session_data.h") @c_pack(3,"XL6SessionRunInput",1,5) @c_pack_field(3,"prompt",1,"c_string") @c_pack_field(3,"list",2,"callback") @c_pack_field(3,"listData",2,"callback_user") @c_pack_field(3,"execute",3,"callback") @c_pack_field(3,"executeData",3,"callback_user") @c_pack_field(3,"guard",4,"callback") @c_pack_field(3,"guardData",4,"callback_user") @c_pack_field(3,"model",5,"c_string") func runWithTools(xllm.ModelError issue, string? prompt, ListTools listTools, ExecuteTool execute, RoundGuard? onRound=null, string? model=null, RunPolicy? policy=null) as RunSummary',
        'extern "xl6SessionRunEventsDefault" @no_raise @c_owned_callback(1,-1,"XL6XllmCallbackOwner",0,"first") @c_null(2,"xvalue*") @c_const(8) @c_result("owned_view") @factory(8,0,_dropRunSummary) @c_sync_callback(3,-1,0,"first","xlang_xllm_session_data.h") @c_sync_callback(4,-1,0,"first","xlang_xllm_session_data.h") @c_sync_callback(5,-1,0,"first","xlang_xllm_session_data.h") @c_pack(6,"XL6SessionRunInput",2,5) @c_pack_field(6,"prompt",2,"c_string") @c_pack_field(6,"list",3,"callback") @c_pack_field(6,"listData",3,"callback_user") @c_pack_field(6,"execute",4,"callback") @c_pack_field(6,"executeData",4,"callback_user") @c_pack_field(6,"guard",5,"callback") @c_pack_field(6,"guardData",5,"callback_user") @c_pack_field(6,"model",6,"c_string") func runWithTools(xllm.ModelError issue, xllm.EventHandler onEvent, string? prompt, ListTools listTools, ExecuteTool execute, RoundGuard? onRound=null, string? model=null, RunPolicy? policy=null) as RunSummary',
        'extern "xl6SessionRun" @no_raise @c_const(8) @c_result("owned_view") @factory(5,0,_dropRunSummary) @c_sync_callback(3,-1,0,"first","xlang_xllm_session_data.h") @c_sync_callback(4,-1,0,"first","xlang_xllm_session_data.h") @c_sync_callback(5,-1,0,"first","xlang_xllm_session_data.h") @c_pack(3,"XL6SessionRunInput",2,5) @c_pack_field(3,"prompt",2,"c_string") @c_pack_field(3,"list",3,"callback") @c_pack_field(3,"listData",3,"callback_user") @c_pack_field(3,"execute",4,"callback") @c_pack_field(3,"executeData",4,"callback_user") @c_pack_field(3,"guard",5,"callback") @c_pack_field(3,"guardData",5,"callback_user") @c_pack_field(3,"model",6,"c_string") func runWithTools(xllm.ModelError issue, CancellationToken token, string? prompt, ListTools listTools, ExecuteTool execute, RoundGuard? onRound=null, string? model=null, RunPolicy? policy=null) as RunSummary',
        'extern "xl6SessionRunEvents" @no_raise @c_owned_callback(2,-1,"XL6XllmCallbackOwner",0,"first") @c_const(9) @c_result("owned_view") @factory(8,0,_dropRunSummary) @c_sync_callback(4,-1,0,"first","xlang_xllm_session_data.h") @c_sync_callback(5,-1,0,"first","xlang_xllm_session_data.h") @c_sync_callback(6,-1,0,"first","xlang_xllm_session_data.h") @c_pack(6,"XL6SessionRunInput",3,5) @c_pack_field(6,"prompt",3,"c_string") @c_pack_field(6,"list",4,"callback") @c_pack_field(6,"listData",4,"callback_user") @c_pack_field(6,"execute",5,"callback") @c_pack_field(6,"executeData",5,"callback_user") @c_pack_field(6,"guard",6,"callback") @c_pack_field(6,"guardData",6,"callback_user") @c_pack_field(6,"model",7,"c_string") func runWithTools(xllm.ModelError issue, CancellationToken token, xllm.EventHandler onEvent, string? prompt, ListTools listTools, ExecuteTool execute, RoundGuard? onRound=null, string? model=null, RunPolicy? policy=null) as RunSummary',
        'extern "xl6SessionSend" @no_raise @c_cstr(0) @c_null(2,"const xllm_stream_callbacks*") @c_result("owned_view") @factory(3,0,_dropSessionCompletion) func send(string text, xllm.ModelError issue) as xllm.Completion',
        'extern "xl6SessionSendEvents" @no_raise @c_cstr(0) @c_owned_callback(2,-1,"XL6XllmCallbackOwner",0,"first") @c_result("owned_view") @factory(6,0,_dropSessionCompletion) func send(string text, xllm.ModelError issue, xllm.EventHandler onEvent) as xllm.Completion',
        'extern "xllmSessionHasDriver" @no_raise @c_const(0) func hasDriver() as bool',
        'extern "xl6SessionFork" @no_raise @c_const(0) @c_result("owned_view") @factory(2,0,_dropSession) func fork(xllm.ModelError issue) as Session?',
        'extern "xl6SessionForkAt" @no_raise @c_const(0) @c_result("owned_view") @factory(3,0,_dropSession) func forkAt(uint64 throughSequence, xllm.ModelError issue) as Session?',
        'extern "xl6SessionTruncateAfter" @no_raise func truncateAfter(uint64 throughSequence, xllm.ModelError issue) as bool',
        'extern "xllmSessionGetSystemPrompt" @no_raise @c_const(0) @c_result("cstring") get systemPrompt() as string?',
        'extern "xl6SessionSetSystemPrompt" @no_raise @c_cstr(0) func setSystemPrompt(string text, xllm.ModelError issue) as bool',
        'extern "xl6SessionAddAssistantResponse" @no_raise @c_const(2) func addAssistantResponse(uint64 turn, xllm.Response response) as bool',
        'extern "xl6SessionAddToolResult" @no_raise @c_cstr(1) @c_cstr(2) func addToolResult(uint64 turn, string id, string text) as bool',
        'extern "xl6SessionAddToolResultWithImage" @no_raise @c_cstr(1) @c_cstr(2) @c_span(3,"const uint8_t*","size_t") @c_cstr(4) func addToolResultWithImage(uint64 turn, string id, string text, bytes image, string mediaType) as bool',
        'extern "xl6SessionAddReference" @no_raise @c_cstr(1) @c_cstr(2) func addReference(uint64 turn, string source, string text) as bool',
        'extern "xl6SessionAddReference" @no_raise @c_cstr(1) @c_null(2,"const char*") func addReference(uint64 turn, string text) as bool',
        'extern "xl6SessionRecordUsage" @no_raise @c_ref(0) func recordUsage(xllm.Usage usage) as bool',
        'extern "xl6SessionTail" @no_raise @c_const(0) @c_output(1,1) func tail() as SessionTail',
        'extern "xllmSessionPendingToolCallCount" @no_raise @c_const(0) get pendingToolCallCount() as c_size',
        'extern "xllmSessionBuildRequest" @no_raise @c_const(0) func buildRequest(xllm.Request output, xllm.ModelError issue) as bool',
        'extern "xl6SessionNoteFileRead" @no_raise @c_cstr(0) func noteFileRead(string path) as bool',
        'extern "xl6SessionNoteFileModified" @no_raise @c_cstr(0) func noteFileModified(string path) as bool',
        'extern "xl6SessionHasEntry" @no_raise @c_const(0) func hasEntry(c_size index) as bool',
        'extern "xl6SessionSequenceAt" @no_raise @c_const(0) @c_output(2,1) func entrySequenceAt(c_size index) as uint64',
        'extern "xl6SessionTurnAt" @no_raise @c_const(0) @c_output(2,1) func entryTurnAt(c_size index) as uint64',
        'extern "xl6SessionFlagsAt" @no_raise @c_const(0) @c_output(2,1) func entryFlagsAt(c_size index) as c_uint',
        'extern "xl6SessionEntryRoleAt" @no_raise @c_const(0) @c_output(2,1) func entryRoleAt(c_size index) as c_uint',
        'extern "xl6SessionEntryContentAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func entryContentAt(c_size index) as string?',
        'extern "xl6SessionEntryReasoningAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func entryReasoningAt(c_size index) as string?',
        'extern "xl6SessionEntryToolCallIdAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func entryToolCallIdAt(c_size index) as string?',
        'extern "xl6SessionEntryNativeJsonAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func entryNativeJsonAt(c_size index) as string?',
        'extern "xl6SessionEntryPartCountAt" @no_raise @c_const(0) @c_output(2,1) func entryPartCountAt(c_size index) as c_size',
        'extern "xl6SessionEntryToolCallCountAt" @no_raise @c_const(0) @c_output(2,1) func entryToolCallCountAt(c_size index) as c_size',
        'extern "xl6SessionEntryPartCapacityAt" @no_raise @c_const(0) @c_output(2,1) func entryPartCapacityAt(c_size index) as c_size',
        'extern "xl6SessionEntryToolCallCapacityAt" @no_raise @c_const(0) @c_output(2,1) func entryToolCallCapacityAt(c_size index) as c_size',
        'extern "xl6SessionEntryPartKindAt" @no_raise @c_const(0) @c_output(3,1) func entryPartKindAt(c_size index, c_size part) as c_uint',
        'extern "xl6SessionEntryPartDataAt" @no_raise @c_const(0) @c_output(3,1) @c_output_view(3,"bytes") func entryPartDataAt(c_size index, c_size part) as bytes',
        'extern "xl6SessionEntryPartTextAt" @no_raise @c_const(0) @c_output(3,1) @c_output_view(3,"cstring") func entryPartTextAt(c_size index, c_size part) as string?',
        'extern "xl6SessionEntryPartNativeTypeAt" @no_raise @c_const(0) @c_output(3,1) @c_output_view(3,"cstring") func entryPartNativeTypeAt(c_size index, c_size part) as string?',
        'extern "xl6SessionEntryPartMediaTypeAt" @no_raise @c_const(0) @c_output(3,1) @c_output_view(3,"cstring") func entryPartMediaTypeAt(c_size index, c_size part) as string?',
        'extern "xl6SessionEntryPartSourceUrlAt" @no_raise @c_const(0) @c_output(3,1) @c_output_view(3,"cstring") func entryPartSourceUrlAt(c_size index, c_size part) as string?',
        'extern "xl6SessionEntryPartDetailAt" @no_raise @c_const(0) @c_output(3,1) @c_output_view(3,"cstring") func entryPartDetailAt(c_size index, c_size part) as string?',
        'extern "xl6SessionEntryToolIdAt" @no_raise @c_const(0) @c_output(3,1) @c_output_view(3,"cstring") func entryToolIdAt(c_size index, c_size tool) as string?',
        'extern "xl6SessionEntryToolNameAt" @no_raise @c_const(0) @c_output(3,1) @c_output_view(3,"cstring") func entryToolNameAt(c_size index, c_size tool) as string?',
        'extern "xl6SessionEntryToolArgumentsAt" @no_raise @c_const(0) @c_output(3,1) @c_output_view(3,"cstring") func entryToolArgumentsAt(c_size index, c_size tool) as string?',
        'extern "xl6SessionReadFileCount" @no_raise @c_const(0) get readFileCount() as c_size',
        'extern "xl6SessionModifiedFileCount" @no_raise @c_const(0) get modifiedFileCount() as c_size',
        'extern "xl6SessionReadFileAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func readFileAt(c_size index) as string',
        'extern "xl6SessionModifiedFileAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func modifiedFileAt(c_size index) as string',
        'extern "xl6SessionHasPending" @no_raise @c_const(0) func hasPendingToolCall(c_size index) as bool',
        'extern "xl6SessionPendingTurnAt" @no_raise @c_const(0) @c_output(2,1) func pendingToolTurnAt(c_size index) as uint64',
        'extern "xl6SessionPendingIdAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func pendingToolIdAt(c_size index) as string?',
        'extern "xl6SessionPendingNameAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func pendingToolNameAt(c_size index) as string?',
        'extern "xl6SessionPendingArgumentsAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func pendingToolArgumentsAt(c_size index) as string?',
        'extern "xl6SessionSummaryText" @no_raise @c_const(0) @c_result("cstring") get summaryText() as string?',
        'extern "xl6SessionSummaryThrough" @no_raise @c_const(0) get summaryThroughSequence() as uint64',
        'extern "xl6SessionSummaryGeneration" @no_raise @c_const(0) get summaryGeneration() as c_uint',
        'extern "xl6SessionSummaryPrompt" @no_raise @c_const(0) get summaryPromptTokensAtBirth() as uint64',
        'extern "xl6SessionSummaryOutput" @no_raise @c_const(0) get summaryOutputTokensAtBirth() as uint64',
        'extern "xl6SessionSave" @no_raise @c_const(0) @c_cstr(0) func save(string filename, xllm.ModelError issue) as bool',
        'static extern "xl6SessionLoad" @no_raise @c_cstr(0) @c_result("owned_view") @factory(2,0,_dropSession) func load(string filename, xllm.ModelError issue) as Session?',
        'extern "xl6SessionEnableJournal" @no_raise @c_cstr(0) func enableJournal(string filename, xllm.ModelError issue) as bool',
        'extern "xl6SessionFlushJournal" @no_raise func flushJournal(xllm.ModelError issue) as bool',
        'extern "xllmSessionDisableJournal" @no_raise func disableJournal()',
        'extern "xllmSessionJournalPath" @no_raise @c_const(0) @c_result("cstring") get journalPath() as string?',
        'extern "xllmSessionGetLastPersistenceError" @no_raise @c_const(0) func getLastPersistenceError(xllm.ModelError issue) as bool',
        'extern "xl6SessionCheckpoint" @no_raise @c_cstr(0) func checkpoint(string filename, xllm.ModelError issue) as bool',
        'extern "xllmSessionCanDeferCheckpoint" @no_raise @c_const(0) @c_cstr(0) func canDeferCheckpoint(string snapshotPath) as bool',
        'static extern "xl6SessionRecover" @no_raise @c_cstr(0) @c_cstr(1) @c_const(3) @c_result("owned_view") @factory(4,0,_dropSession) func recover(string snapshotPath, string journalPath, xllm.ModelError issue, SessionConfig? configIfNew=null) as Session?',
        'static extern "xl6SessionRestoreDefault" @no_raise @c_span(0,"const void*","size_t") @c_span(1,"const void*","size_t") @c_null(5,"xvalue*") @c_const(3) @c_const(4) @c_result("owned_view") @factory(8,0,_dropSession) func restore(bytes snapshot, bytes journal, xllm.ModelError issue, SessionRestoreOptions? options=null, SessionConfig? configIfNew=null) as Session?',
        'static extern "xl6SessionRestore" @no_raise @c_span(0,"const void*","size_t") @c_span(1,"const void*","size_t") @c_const(4) @c_const(5) @c_result("owned_view") @factory(8,0,_dropSession) func restore(bytes snapshot, bytes journal, xllm.ModelError issue, CancellationToken token, SessionRestoreOptions? options=null, SessionConfig? configIfNew=null) as Session?',
        'extern "xl6PrepareCompaction" @no_raise @c_result("owned_view") @factory(3,0,_dropCompaction) func prepareCompaction(bool force, xllm.ModelError issue) as Compaction?',
        'extern "xl6PrepareCompactionWithBudget" @no_raise @c_result("owned_view") @factory(4,0,_dropCompaction) func prepareCompactionWithBudget(bool force, uint64 promptBudgetTokens, xllm.ModelError issue) as Compaction?',
        'extern "xl6CommitCompaction" @no_raise @c_cstr(1) func commitCompaction(Compaction txn, string summary, xllm.ModelError issue) as bool',
        'extern "xl6CommitNormalized" @no_raise @c_const(2) func commitCompaction(Compaction txn, NormalizedSummary summary, xllm.ModelError issue) as bool',
        'extern "xl6MaybeCompact" @no_raise @c_output(2) func maybeCompact(xllm.ModelError issue) as CompactionResult',
        'extern "xl6OverflowLadder" @no_raise func overflowLadder(xllm.ModelError issue) as bool',
        'extern "xl6SnapshotCreate" @no_raise @c_const(0) @c_result("owned_view") @factory(2,0,_dropSessionSnapshot) func snapshot(xllm.ModelError issue) as SessionSnapshot?',
        'end',
        'extern "xllmSessionSnapshotRelease" @header("xlang_xllm_session_data.h") @no_raise func _dropSessionSnapshot(SessionSnapshot value)',
        'export extern "xllm_session_snapshot*" class SessionSnapshot @header("xlang_xllm_session_data.h") @lifetime("owned") @policy("xl6SnapshotPolicy")',
        'native point handle',
        'extern "xl6SnapshotRetain" @no_raise @c_result("owned_view") @factory(1,0,_dropSessionSnapshot) func retain() as SessionSnapshot?',
        'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
        'extern "xl6SnapshotCopyConfig" @no_raise @c_const(0) @c_output(2,1) func copyConfig(SessionConfig output) as bool',
        'extern "xllmSessionSnapshotGetBudget" @no_raise @c_const(0) func getBudget(SessionBudget output) as bool',
        'extern "xllmSessionSnapshotGetStats" @no_raise @c_const(0) func getStats(SessionStats output) as bool',
        'extern "xllmSessionSnapshotGetState" @no_raise @c_const(0) get state() as c_uint',
        'extern "xllmSessionSnapshotCurrentTurn" @no_raise @c_const(0) get currentTurn() as uint64',
        'extern "xl6SnapshotTail" @no_raise @c_const(0) @c_output(1,1) func tail() as SessionTail',
        'extern "xllmSessionSnapshotPendingToolCallCount" @no_raise @c_const(0) get pendingToolCallCount() as c_size',
        'extern "xl6SnapshotReadFileCount" @no_raise @c_const(0) get readFileCount() as c_size',
        'extern "xl6SnapshotModifiedFileCount" @no_raise @c_const(0) get modifiedFileCount() as c_size',
        'extern "xl6SnapshotReadFileAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func readFileAt(c_size index) as string',
        'extern "xl6SnapshotModifiedFileAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func modifiedFileAt(c_size index) as string',
        'extern "xl6SnapshotHasPending" @no_raise @c_const(0) func hasPendingToolCall(c_size index) as bool',
        'extern "xl6SnapshotPendingTurnAt" @no_raise @c_const(0) @c_output(2,1) func pendingToolTurnAt(c_size index) as uint64',
        'extern "xl6SnapshotPendingIdAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func pendingToolIdAt(c_size index) as string?',
        'extern "xl6SnapshotPendingNameAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func pendingToolNameAt(c_size index) as string?',
        'extern "xl6SnapshotPendingArgumentsAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func pendingToolArgumentsAt(c_size index) as string?',
        'extern "xl6SnapshotSummaryText" @no_raise @c_const(0) @c_result("cstring") get summaryText() as string?',
        'extern "xl6SnapshotSummaryThrough" @no_raise @c_const(0) get summaryThroughSequence() as uint64',
        'extern "xl6SnapshotSummaryGeneration" @no_raise @c_const(0) get summaryGeneration() as c_uint',
        'extern "xl6SnapshotSummaryPrompt" @no_raise @c_const(0) get summaryPromptTokensAtBirth() as uint64',
        'extern "xl6SnapshotSummaryOutput" @no_raise @c_const(0) get summaryOutputTokensAtBirth() as uint64',
        'extern "xl6SnapshotBuildRequest" @no_raise @c_const(0) @c_output(3,1) func buildRequest(xllm.Request output, xllm.ModelError issue) as bool',
    ])
    reviewed = [
        ('XRT_API void xllmRunPolicyInit(xllm_run_policy* pPolicy);',
         "RunPolicy.open", "native zero defaults, model, cancellation and guard borrowed during the call"),
        ('XRT_API void xllmRunSummaryUnit(xllm_run_summary* pSummary);',
         "RunSummary.close", "release final text in its allocating provider"),
        ('XRT_API xllm_result xllmSessionRunWithTools(xllm_session* pSession, const char* sPrompt, const xllm_executor* pExecutor, const xllm_stream_callbacks* pCallbacks, const xllm_run_policy* pPolicy , xllm_run_summary* pSummary , xllm_error* pError);',
         "Session.runWithTools", "synchronous serial executor, scoped guard and result, optional model events, no batch executor"),
        ('XRT_API xllm_session* xllmSessionCreateForTest(const xllm_session_config* pConfig, xllm_test_call_proc pCall, void* pUserData, xllm_error* pError);',
         "Session.openForTest", "optional config, retained typed model callback, caller owns reply, optional stream for forwarding"),
        ('XRT_API bool xllmSessionSetTestCall(xllm_session* pSession, xllm_test_call_proc pCall, void* pUserData);',
         "Session.setTestCall", "test driver precedes the bound client, null restores fallback, independent of fork and forwarding"),
        ('XRT_API xllm_session* xllmSessionCreateBound(const xllm_session_config* pConfig, xllm_client* pClient , xllm_error* pError);',
         "Session.openBound", "borrow native client, retain creator-thread client owner, optional config"),
        ('XRT_API bool xllmSessionBindClient(xllm_session* pSession, xllm_client* pClient );',
         "Session.bindClient", "replace owner only on success"),
        ('XRT_API bool xllmSessionForwardDriver(xllm_session* pDst, const xllm_session* pSrc);',
         "Session.forwardDriver", "retain source client and test driver independently, preserve failed destination"),
        ('XRT_API xllm_result xllmSessionDispatchRequest(xllm_session* pSession, const xllm_request* pRequest, const xllm_stream_callbacks* pCallbacks , xllm_response** ppResponse, xllm_error* pError);',
         "Session.dispatchRequest", "borrow request, optional model events, transfer status and response to Completion"),
        ('XRT_API xllm_result xllmSessionComplete(xllm_session* pSession, const xllm_stream_callbacks* pCallbacks , xllm_response** ppResponse, xllm_error* pError);',
         "Session.complete", "optional model events, transfer status and response to Completion"),
        ('XRT_API xllm_result xllmSessionSend(xllm_session* pSession, const char* sUserText, const xllm_stream_callbacks* pCallbacks , xllm_response** ppResponse, xllm_error* pError);',
         "Session.send", "checked text, optional model events, preserve partial turns and primary response with diagnostic"),
        ('XRT_API bool xllmCompactionAbort(xllm_compaction* pCompaction, xllm_error* pError);',
         "Compaction.abort", "direct"),
        ('XRT_API bool xllmCompactionBegin(xllm_compaction* pCompaction, xllm_error* pError);',
         "Compaction.begin", "direct"),
        ('XRT_API void xllmCompactionDestroy(xllm_compaction* pCompaction);',
         "Compaction.close", "owned, abort when possible, detach in recovery"),
        ('XRT_API uint64_t xllmCompactionEstimatedTokens(const xllm_compaction* pCompaction);',
         "Compaction.estimatedTokens", "direct"),
        ('XRT_API bool xllmCompactionEvaluateSummary(const xllm_compaction* pCompaction, const char* sSummary, xllm_compaction_quality* pQuality, xllm_error* pError);',
         "Compaction.evaluateSummary", "checked string or borrow normalized buffer, caller-owned quality"),
        ('XRT_API bool xllmCompactionNormalizeSummary(const xllm_compaction* pCompaction, const char* sCandidate, char** psSummary, xllm_error* pError);',
         "Compaction.normalizeSummary", "checked candidate, nullable owned buffer, free in provider"),
        ('XRT_API const char* xllmCompactionPrompt(const xllm_compaction* pCompaction);',
         "Compaction.prompt", "copy nullable borrowed prompt"),
        ('XRT_API bool xllmCompactionSetUsage(xllm_compaction* pCompaction, const xllm_usage* pUsage);',
         "Compaction.setUsage", "call-scoped usage, copied upstream"),
        ('XRT_API uint64_t xllmCompactionThroughSequence(const xllm_compaction* pCompaction);',
         "Compaction.throughSequence", "direct"),
        ('XRT_API bool xllmSessionCommitCompaction(xllm_session* pSession, xllm_compaction* pCompaction, const char* sSummary, xllm_error* pError);',
         "Session.commitCompaction", "checked string or borrow normalized buffer, retain both owners, preserve journal errors"),
        ('XRT_API bool xllmSessionMaybeCompact(xllm_session* pSession, bool* pbCompact, xllm_error* pError);',
         "Session.maybeCompact", "preserve status and compacted flag, no bound driver"),
        ('XRT_API bool xllmSessionOverflowLadder(xllm_session* pSession, xllm_error* pError);',
         "Session.overflowLadder", "preserve journal errors"),
        ('XRT_API xllm_compaction* xllmSessionPrepareCompaction(xllm_session* pSession, bool bForce, xllm_error* pError);',
         "Session.prepareCompaction", "nullable owned transaction"),
        ('XRT_API xllm_compaction* xllmSessionPrepareCompactionWithBudget(xllm_session* pSession, bool bForce, uint64_t uPromptBudgetTokens, xllm_error* pError);',
         "Session.prepareCompactionWithBudget", "nullable owned transaction with prompt budget"),
        ('XRT_API bool xllmSessionSave(const xllm_session* pSession, const char* sPath, xllm_error* pError);',
         "Session.save", "checked snapshot path and native diagnostic"),
        ('XRT_API xllm_session* xllmSessionLoad(const char* sPath, xllm_error* pError);',
         "Session.load", "owned session from a checked path"),
        ('XRT_API bool xllmSessionEnableJournal(xllm_session* pSession, const char* sJournalPath, xllm_error* pError);',
         "Session.enableJournal", "checked journal path and native diagnostic"),
        ('XRT_API void xllmSessionDisableJournal(xllm_session* pSession);',
         "Session.disableJournal", "direct"),
        ('XRT_API bool xllmSessionFlushJournal(xllm_session* pSession, xllm_error* pError);',
         "Session.flushJournal", "preserve native false and diagnostic for I/O errors"),
        ('XRT_API const char* xllmSessionJournalPath(const xllm_session* pSession);',
         "Session.journalPath", "copied nullable borrowed string"),
        ('XRT_API bool xllmSessionGetLastPersistenceError(const xllm_session* pSession, xllm_error* pError);',
         "Session.getLastPersistenceError", "copy into caller diagnostic"),
        ('XRT_API bool xllmSessionCheckpoint(xllm_session* pSession, const char* sSnapshotPath, xllm_error* pError);',
         "Session.checkpoint", "checked snapshot path and native diagnostic"),
        ('XRT_API bool xllmSessionCanDeferCheckpoint(const xllm_session* pSession, const char* sSnapshotPath);',
         "Session.canDeferCheckpoint", "checked snapshot path for an exclusive writer"),
        ('XRT_API xllm_session* xllmSessionRecover(const char* sSnapshotPath, const char* sJournalPath, const xllm_session_config* pConfigIfNew, xllm_error* pError);',
         "Session.recover", "owned session with reattached journal and optional initial config"),
        ('XRT_API void xllmSessionRestoreOptionsInit(xllm_session_restore_options* pOptions);',
         "SessionRestoreOptions.open", "in-place record with immutable size and ABI and call-only borrows"),
        ('XRT_API xllm_session* xllmSessionRestore(const void* pSnapshot, size_t iSnapshotBytes, const void* pJournal, size_t iJournalBytes, const xllm_session_restore_options* pOptions, xllm_error* pError);',
         "Session.restore", "counted buffers and optional limits with call-scoped config and cancellation token"),
        ('XRT_API xllm_session_snapshot* xllmSessionSnapshotCreate( const xllm_session* pSession, xllm_error* pError);',
         "Session.snapshot", "independent snapshot of a stable writer"),
        ('XRT_API xllm_session_snapshot* xllmSessionSnapshotRetain(xllm_session_snapshot* pSnapshot);',
         "SessionSnapshot.retain", "new reference to a live snapshot, nullable on saturation"),
        ('XRT_API void xllmSessionSnapshotRelease(xllm_session_snapshot* pSnapshot);',
         "SessionSnapshot.close", "release exactly one reference"),
        ('XRT_API bool xllmSessionSnapshotGetConfig(const xllm_session_snapshot* pSnapshot, xllm_session_config* pConfig);',
         "SessionSnapshot.copyConfig", "atomic independent copies of both borrowed strings"),
        ('XRT_API bool xllmSessionSnapshotGetBudget(const xllm_session_snapshot* pSnapshot, xllm_session_budget* pBudget);',
         "SessionSnapshot.getBudget", "direct"),
        ('XRT_API xllm_session_state xllmSessionSnapshotGetState(const xllm_session_snapshot* pSnapshot);',
         "SessionSnapshot.state", "direct"),
        ('XRT_API uint64_t xllmSessionSnapshotCurrentTurn(const xllm_session_snapshot* pSnapshot);',
         "SessionSnapshot.currentTurn", "direct"),
        ('XRT_API bool xllmSessionSnapshotGetTail(const xllm_session_snapshot* pSnapshot, xllm_session_tail* pTail);',
         "SessionSnapshot.tail", "tail value from checked output"),
        ('XRT_API size_t xllmSessionSnapshotPendingToolCallCount(const xllm_session_snapshot* pSnapshot);',
         "SessionSnapshot.pendingToolCallCount", "direct"),
        ('XRT_API bool xllmSessionSnapshotPendingToolCallAt(const xllm_session_snapshot* pSnapshot, size_t iIndex, xllm_pending_tool_call* pCall);',
         "SessionSnapshot.hasPendingToolCall", "check index and copy one result at a time"),
        ('XRT_API bool xllmSessionSnapshotGetStats(const xllm_session_snapshot* pSnapshot, xllm_session_stats* pStats);',
         "SessionSnapshot.getStats", "direct"),
        ('XRT_API bool xllmSessionSnapshotGetSummary(const xllm_session_snapshot* pSnapshot, xllm_session_summary* pSummary);',
         "SessionSnapshot.summaryText", "scalar fields and optional copied text"),
        ('XRT_API bool xllmSessionSnapshotGetFileLedger(const xllm_session_snapshot* pSnapshot, xllm_file_ledger* pLedger);',
         "SessionSnapshot.readFileCount", "current sizes and indexed copies of path names"),
        ('XRT_API bool xllmSessionSnapshotBuildRequest(const xllm_session_snapshot* pSnapshot, xllm_request* pRequest, xllm_error* pError);',
         "SessionSnapshot.buildRequest", "replace initialized request and release displaced borrows only on success"),
        ('XRT_API xllm_session* xllmSessionFork(const xllm_session* pSession, xllm_error* pError);',
         "Session.fork", "owned independent branch retaining client"),
        ('XRT_API xllm_session* xllmSessionForkAt(const xllm_session* pSession, uint64_t uThroughSequence, xllm_error* pError);',
         "Session.forkAt", "owned branch at retained sequence retaining client"),
        ('XRT_API bool xllmSessionTruncateAfter(xllm_session* pSession, uint64_t uThroughSequence, xllm_error* pError);',
         "Session.truncateAfter", "direct"),
        ('XRT_API const char* xllmSessionGetSystemPrompt(const xllm_session* pSession);',
         "Session.systemPrompt", "copied optional C string"),
        ('XRT_API bool xllmSessionSetSystemPrompt(xllm_session* pSession, const char* sText, xllm_error* pError);',
         "Session.setSystemPrompt", "checked C string"),
        ('XRT_API bool xllmSessionAddAssistantResponse(xllm_session* pSession, uint64_t uTurn, const xllm_response* pResponse);',
         "Session.addAssistantResponse", "borrow response for the duration of the call"),
        ('XRT_API bool xllmSessionAddToolResult(xllm_session* pSession, uint64_t uTurn, const char* sToolCallId, const char* sContent);',
         "Session.addToolResult", "checked C strings"),
        ('XRT_API bool xllmSessionAddToolResultWithImage(xllm_session* pSession, uint64_t uTurn, const char* sToolCallId, const char* sContent, const unsigned char* pImageBytes, size_t iImageSize, const char* sImageMime);',
         "Session.addToolResultWithImage", "checked C strings and counted bytes"),
        ('XRT_API bool xllmSessionAddReference(xllm_session* pSession, uint64_t uTurn, const char* sSource, const char* sContent);',
         "Session.addReference", "checked C strings and optional NULL source"),
        ('XRT_API bool xllmSessionRecordUsage(xllm_session* pSession, const xllm_usage* pUsage);',
         "Session.recordUsage", "const reference to model usage"),
        ('XRT_API bool xllmSessionGetTail(const xllm_session* pSession, xllm_session_tail* pTail);',
         "Session.tail", "caller-owned value from checked output"),
        ('XRT_API size_t xllmSessionPendingToolCallCount(const xllm_session* pSession);',
         "Session.pendingToolCallCount", "direct"),
        ('XRT_API bool xllmSessionBuildRequestView(const xllm_session* pSession, xllm_request* pRequest, xllm_error* pError);',
         "Session.buildRequestView", "append messages to caller request, check lender generation, turn and entry count on use, discard mixed prefix stamps"),
        ('XRT_API bool xllmSessionBuildRequest(const xllm_session* pSession, xllm_request* pRequest, xllm_error* pError);',
         "Session.buildRequest", "append rendered copies to existing request"),
        ('XRT_API bool xllmSessionNoteFileRead(xllm_session* pSession, const char* sPath);',
         "Session.noteFileRead", "checked path"),
        ('XRT_API bool xllmSessionNoteFileModified(xllm_session* pSession, const char* sPath);',
         "Session.noteFileModified", "checked path"),
        ('XRT_API bool xllmSessionEntryAt(const xllm_session* pSession, size_t iIndex, xllm_session_entry_view* pEntry);',
         "Session.hasEntry", "stable-state and range check, initialize size and read one field per call"),
        ('XRT_API bool xllmSessionGetSummary(const xllm_session* pSession, xllm_session_summary* pSummary);',
         "Session.summaryText", "scalar fields and optional copied text"),
        ('XRT_API bool xllmSessionGetFileLedger(const xllm_session* pSession, xllm_file_ledger* pLedger);',
         "Session.readFileCount", "current sizes and indexed copies of path names"),
        ('XRT_API bool xllmSessionPendingToolCallAt(const xllm_session* pSession, size_t iIndex, xllm_pending_tool_call* pCall);',
         "Session.hasPendingToolCall", "check index and copy one result at a time"),
        ('XRT_API void xllmSessionConfigInit(xllm_session_config*);',
         "SessionConfig.open", "in-place defaults"),
        ('XRT_API bool xllmSessionConfigInitFromProfile(xllm_session_config*, const xllm_model_profile* pProfile, xllm_error* pError);',
         "SessionConfig.initFromProfile", "mutable or built-in profile, clear owned text only on success"),
        ('XRT_API void xllmSessionBudgetInit(xllm_session_budget* pBudget);',
         "SessionBudget.open", "in-place size and ABI"),
        ('XRT_API xllm_session* xllmSessionCreate(const xllm_session_config* pConfig, xllm_error* pError);',
         "Session.open", "optional config, nullable owner"),
        ('XRT_API xllm_session* xllmSessionCreateForProfile(const xllm_session_config* pOverrides, const xllm_model_profile* pProfile, xllm_error* pError);',
         "Session.openForProfile", "mutable or built-in profile and optional overrides, nullable owner"),
        ('XRT_API void xllmSessionDestroy(xllm_session* pSession);',
         "Session.close", "creator thread, invalidate aliases and release client"),
        ('XRT_API bool xllmSessionApplyProfile(xllm_session* pSession, const xllm_session_config* pOverrides, const xllm_model_profile* pProfile, xllm_error* pError);',
         "Session.applyProfile", "mutable or built-in profile and optional overrides"),
        ('XRT_API bool xllmSessionGetConfig(const xllm_session* pSession, xllm_session_config* pConfig);',
         "Session.copyConfig", "atomic independent copies of both borrowed strings"),
        ('XRT_API bool xllmSessionGetBudget(const xllm_session* pSession, xllm_session_budget* pBudget);',
         "Session.getBudget", "direct"),
        ('XRT_API bool xllmSessionGetStats(const xllm_session* pSession, xllm_session_stats* pStats);',
         "Session.getStats", "direct"),
        ('XRT_API xllm_session_state xllmSessionGetState(const xllm_session* pSession);',
         "Session.state", "direct"),
        ('XRT_API uint64_t xllmSessionBeginTurn(xllm_session* pSession);',
         "Session.beginTurn", "direct"),
        ('XRT_API uint64_t xllmSessionCurrentTurn(const xllm_session* pSession);',
         "Session.currentTurn", "direct"),
        ('XRT_API uint64_t xllmSessionLastSequence(const xllm_session* pSession);',
         "Session.lastSequence", "direct"),
        ('XRT_API size_t xllmSessionEntryCount(const xllm_session* pSession);',
         "Session.entryCount", "direct"),
        ('XRT_API bool xllmSessionClear(xllm_session* pSession, xllm_error* pError);',
         "Session.clear", "direct"),
        ('XRT_API bool xllmSessionBeginModelCall(xllm_session* pSession, xllm_error* pError);',
         "Session.beginModelCall", "direct"),
        ('XRT_API bool xllmSessionAbortModelCall(xllm_session* pSession, xllm_error* pError);',
         "Session.abortModelCall", "direct"),
        ('XRT_API bool xllmSessionAddMessage(xllm_session* pSession, uint64_t uTurn, const xllm_message* pMessage, uint32_t uFlags);',
         "Session.addMessage", "borrow message for native copy, zero default flags"),
        ('XRT_API bool xllmSessionAddText(xllm_session* pSession, uint64_t uTurn, xllm_role eRole, const char* sContent, uint32_t uFlags);',
         "Session.addText", "checked NUL-terminated text and zero default flags"),
        ('XRT_API bool xllmSessionSetCompactionOps(xllm_session*, const xllm_compaction_ops* pOps );',
         "Session.setCompactionOps", "seven retained typed callbacks inherited on fork, omitted stages use provider defaults, outputs copied into provider storage"),
        ('XRT_API const xllm_compaction_ops* xllmSessionDefaultCompactionOps(void);',
         "CompactionDefaults.get", "static const table, typed calls on callback-scoped views, null summarizer and commit observer"),
        ('XRT_API bool xllmSessionSetHooks(xllm_session*, const xllm_session_hooks* pHooks );',
         "Session.setHooks", "retained typed callback group, fork inherits, all null removes, views expire on return"),
        ('XRT_API bool xllmSessionHasDriver(const xllm_session* pSession);',
         "Session.hasDriver", "direct"),
    ]
    for signature, method, conversion in reviewed:
        symbol = signature.split("(", 1)[0].split()[-1]
        actual = single(table["functions"][symbol])
        if " ".join(actual.split()) != signature:
            raise ValueError(f"unexpected source signature {actual}")
        owner, label = method.split(".")
        projections = {
            "xllmSessionEntryAt": "hasEntry|entry[A-Z][a-zA-Z]*At",
            "xllmSessionGetSummary": "summary[A-Z][a-zA-Z]+",
            "xllmSessionGetFileLedger": "(?:read|modified)File(?:Count|At)",
            "xllmSessionPendingToolCallAt": "hasPendingToolCall|pendingTool[A-Z][a-zA-Z]*At",
        }
        if symbol in {
            "xllmSessionBeginTurn", "xllmSessionAddText", "xllmSessionAddMessage", "xllmSessionAddReference",
            "xllmSessionAddAssistantResponse", "xllmSessionAddToolResult", "xllmSessionAddToolResultWithImage",
            "xllmSessionRecordUsage", "xllmSessionNoteFileRead", "xllmSessionNoteFileModified",
            "xllmSessionSetSystemPrompt", "xllmSessionTruncateAfter", "xllmSessionClear",
        }:
            conversion = ("" if conversion == "direct" else conversion + ", ") + "preserve matching journal failure status"
        pattern = projections.get(symbol.replace("xllmSessionSnapshot", "xllmSession"), label)
        members = []
        for row in expected[expected.index(next(line for line in expected if f"class {owner} " in line)):]:
            if row == "end":
                break
            if match := re.search(r" (?:func|get) ((?:" + pattern + r")\(.*)$", row):
                members.append(match[1])
        if not members:
            raise ValueError(f"missing declaration for {method}")
        functions[symbol] = dict(c=actual, method=method, language=" | ".join(members), conversion=conversion)


def language_mapping(name, table, source):
    session = name == "xllm-session"
    stem = name.replace("-", "_")
    owner = "Session" if session else "Llm"
    functions, assertions = {}, []
    lines = [s.strip() for s in source.splitlines() if s.strip()]
    expected = ["import xllm", "import concurrent"] if session else ["import concurrent"]
    types = {k: "c_int" for k in table["macros"] if re.fullmatch(stem.upper() + "_VERSION_(MAJOR|MINOR|PATCH)", k)}
    pattern = ("XLLM_SESSION_STATE_", "XLLM_SESSION_DURABILITY_", "XLLM_SESSION_PRESSURE_",
               "XLLM_SESSION_EVENT_", "XLLM_RENDER_", "XLLM_COMPACT_") if session else ("XLLM_ERROR_", "XLLM_FINISH_", "XLLM_ROLE_", "XLLM_PART_", "XLLM_TOOL_CHOICE_", "XLLM_JSON_",
                                               "XLLM_PROVIDER_", "XLLM_WINDOW_", "XLLM_PROXY_", "XLLM_BLOCK_", "XLLM_EVENT_")
    types.update({k: "c_uint" for k in table["enumerators"] if k.startswith(pattern)})
    if session:
        types.update(XLLM_SESSION_ABI_VERSION="c_uint", XLLM_SESSION_DEFAULT_CONTEXT_WINDOW_TOKENS="uint64",
                     XLLM_SESSION_DEFAULT_MAX_OUTPUT_TOKENS="c_uint", XLLM_SESSION_BUDGET_ABI_VERSION="c_uint",
                     XLLM_SESSION_ENTRY_PINNED="c_uint", XLLM_SESSION_ENTRY_SYNTHETIC="c_uint",
                     XLLM_SESSION_PERSISTENCE_SCHEMA_VERSION="c_uint", XLLM_SESSION_RESTORE_ABI_VERSION="c_uint")
        types.update({k: "c_uint" for k in table["macros"] if k.startswith("XLLM_COMPACTION_SECTION_")})
    else:
        types.update({k: "uint64" for k in table["macros"] if k.startswith("XLLM_CAP_")})
        types.update({k: "c_int" for k in table["enumerators"] if k.startswith("XLLM_RESULT_")})
        types["XLLM_ERROR_CAUSE_VERSION"] = "c_uint"
        types.update({k: "c_int" for k in (
            "XFUTURE_PENDING", "XFUTURE_RESOLVED", "XFUTURE_FAILED", "XFUTURE_CANCELLED", "XFUTURE_CLOSED",
            "XWAIT_ERROR", "XWAIT_OK", "XWAIT_TIMEOUT", "XWAIT_CANCELLED", "XWAIT_CLOSED")})
        types.update(XLLM_EXECUTOR_ABI_VERSION="c_uint", XLLM_EXECUTOR_RESULT_EFFECT_APPLIED="c_uint")
    constants = {}
    for line in lines:
        if match := re.fullmatch(r"export const (\w+) (\w+) = (-?\d+)", line):
            kind, key, value = match.groups()
            if key in constants or types.get(key) != kind:
                raise ValueError(f"unexpected {name} constant {line}")
            constants[key] = int(value)
            expected.append(line)
    if types.keys() != constants.keys():
        raise ValueError(f"missing constants: {sorted(types.keys() - constants.keys())}")
    if session:
        for key, marker in (("XLLM_SESSION_VERSION_PRERELEASE", "dev"),
                            ("XLLM_SESSION_VERSION_STRING", "3.0.0-dev"),
                            ("XLLM_SESSION_COMPACTION_NO_PREFIX", "compaction.no_safe_prefix")):
            if single(table["macros"][key]) != f'define {key} "{marker}"':
                raise ValueError(f"unexpected session macro {key}")
            constants[key] = marker
            expected.append(f'export const string {key} = "{marker}"')
            assertions.append(f'_Static_assert(__builtin_strcmp({key}, "{marker}") == 0, "{key}");')
        session_records(table, expected)
    else:
        for dialect in ("RESPONSES", "ANTHROPIC", "COMPLETIONS"):
            key = f"XLLM_{dialect}_REPLAY_PREFIX"
            marker = '{"xllm_' + dialect.lower() + '_v1":"'
            literal = json.dumps(marker)
            if single(table["macros"][key]) != f"define {key} {literal}":
                raise ValueError(f"unexpected replay prefix {key}")
            constants[key] = marker
            expected.append(f"export const string {key} = {literal}")
            assertions.append(f'_Static_assert(__builtin_strcmp({key}, {literal}) == 0, "{key}");')
        expected.append("export class " + owner)

    def bind(symbol, result, args, declaration, conversion=""):
        actual = single(table["functions"][symbol])
        signature = re.fullmatch(r"XRT_API (.+?) " + symbol + r"\((.*)\);", actual)
        if not signature or signature[1] != result or args != [
            arg.strip().rsplit(" ", 1)[0] for arg in signature[2].split(",")
        ]:
            raise ValueError(f"unexpected source signature {actual}")
        label = declaration.split("(")[0]
        functions[symbol] = dict(c=actual, method=owner + "." + label, language=declaration,
                                 conversion=conversion.strip() or "direct")
        expected.append(f'static extern "{symbol}" @header("xlang_{stem}.h") @no_raise{conversion} func {declaration}')

    if not session:
        expected.extend([
            "static func buildRequestJson(Client client, Request request, ModelError issue) as cstring?",
            "point body = _json(client, request, issue)", "if body == null then return null end",
            "return cstring.take(body, _freeJson)", "end",
        ])
        bind("xllmEstimateTextTokens", "uint64_t", ["const char*"], "estimateTextTokens(string text) as uint64",
             " @c_cstr(0)")
    for suffix, (ctype, arg) in NAMES[name].items():
        key = suffix.removeprefix("Session")
        method = key[0].lower() + key[1:] + "Name"
        bind("xllm" + suffix + "Name", "const char*", [ctype], f"{method}(c_uint {arg}) as string",
             ' @c_result("cstring")')
        assertions.append(f'TYPE({ctype}, unsigned int);')
    if session:
        bind("xllmSessionComputeSafetyReserve", "uint64_t", ["uint64_t"],
             "computeSafetyReserve(uint64 contextWindowTokens) as uint64")
        bind("xllmSessionComputeOutputReserve", "uint32_t", ["uint64_t", "uint32_t"],
             "computeOutputReserve(uint64 contextWindowTokens, c_uint maxOutputTokens) as c_uint")
        session_methods(table, expected, functions)
        assertions.extend(["TYPE(uint32_t, unsigned int);", "TYPE(xllm_session_durability, unsigned int);",
                           "TYPE(xllm_session_pressure, unsigned int);", "TYPE(xllm_window_mode, unsigned int);",
                           "TYPE(xllm_role, unsigned int);"])
    expected.append("end")
    if not session:
        data_mapping(table, expected, functions)
        assertions.extend(['TYPE(xllm_result, int);', 'TYPE(xllm_block_kind, unsigned int);',
                           'TYPE(xllm_event_kind, unsigned int);'])
        assertions.extend(["TYPE(xllm_proxy_kind, unsigned int);", "TYPE(uint16_t, unsigned short);"])
        assertions.extend(["TYPE(xllm_provider, unsigned int);", "TYPE(xllm_window_mode, unsigned int);",
                           "TYPE(xllm_capability_flags, uint64_t);", "TYPE(int32_t, int);"])
        assertions.extend(["TYPE(xllm_tool_choice, unsigned int);", "TYPE(xllm_json_mode, unsigned int);",
                           "TYPE(uint32_t, unsigned int);"])
        assertions.extend(["TYPE(xllm_role, unsigned int);", "TYPE(xllm_part_kind, unsigned int);"])
    if lines != expected:
        raise ValueError(f"unexpected {name} direct extern or package surface")
    return functions, constants, assertions


def locked_inputs(xrt, out, names):
    lock = json.loads(BASELINE.read_bytes())
    index = json.loads(DEFAULT_OUT.read_bytes())
    revision = lock["revision"]
    if revision != index["revision"]:
        raise ValueError("stale XRT inventory")
    specs = [lock["rootLicense"], *(lock["products"][k][kind] for k in names
                                     for kind in ("implementationHeader", "declarationHeader", "manifest"))]
    blobs = read_blobs(xrt, revision, [CLOCK, *(row["path"] for row in specs)])
    for spec in specs:
        if hashlib.sha256(blobs[spec["path"]]).hexdigest() != spec["sha256"]:
            raise ValueError(f"stale XRT input {spec['path']}")
    modules, tables = {}, {}
    for k in names:
        pkg, product = BINDINGS / k, lock["products"][k]
        manifest = json.loads((pkg / "xlang.package.json").read_bytes())
        header = product["declarationHeader"]
        body = blobs[product["implementationHeader"]["path"]]
        if (body != (pkg / f"vendor/{k}.h").read_bytes() or
                blobs[lock["rootLicense"]["path"]] != (pkg / "vendor/LICENSE").read_bytes()):
            raise ValueError(f"wrong {k} vendor bytes")
        if k == "xllm" and (blobs[CLOCK] != (pkg / "include/xllm_time.h").read_bytes()
                            or blobs[CLOCK].strip() not in body):
            raise ValueError("clock helpers differ from xllm")
        table = dict(product=k, revision=revision, header=header, **inventory(blobs[header["path"]].decode("utf8")))
        (out / (k + ".json")).write_bytes(render(table))
        if sha256(out / (k + ".json")) != index["products"][k]["inventorySha256"]:
            raise ValueError(f"stale inventory for {k}")
        tables[k] = table
        spec, live = json.loads(blobs[product["manifest"]["path"]])["modules"]
        key = k.replace("-", "_")
        if spec["name"] != key or live["name"] != key + "_live" or live["depends"] != [key]:
            raise ValueError(f"unexpected module split for {k}")
        modules[k] = ["XRT_MODULE_" + m.upper() for m in spec["depends"] if m != "xllm"]
        if k == "xllm":
            # The SDK store snapshot header also declares the host CRL view.
            modules[k].append("XRT_MODULE_X509_CRL")
        deps = [dict(name=m, version=VERSION[m][0], abiVersion=VERSION[m][1]) for m in spec["depends"] if m == "xllm"]
        symbols = ["xl6ForeignViewCallBeginV1", "xl6ForeignViewCallEndV1",
                   "xl6ForeignViewNativePinV1", "xl6ForeignViewNativeUnpinV1", "xl6ForeignViewOwnershipV1",
                   "xl6NativeHandleAccessBeginV1", "xl6NativeHandleAccessEndV1",
                   "xl6CancellationTokenHandlePolicyV1Get", "xl6ForeignNetClientVisitV1",
                   "xl6X509StoreSnapshotHandlePolicyV1Get"] if k == "xllm" else []
        if manifest["artifact"].get("runtimeSymbols", []) != symbols:
            raise ValueError(f"wrong {k} runtime symbols")
        if (manifest["name"] != k or (manifest["version"], manifest["abiVersion"]) != VERSION[k]
                or manifest["artifact"]["xrtModules"] != modules[k] or manifest["dependencies"] != deps):
            raise ValueError(f"wrong {k} version or module closure")
    return revision, modules, tables


def deprecation(table, flags, out, env):
    # This is an annotation with four preprocessor branches, not a value macro.
    variants = sorted(row["declaration"] for row in table["macros"].pop("XLLM_DEPRECATED"))
    key = "define XLLM_DEPRECATED(sMessage)"
    if variants != sorted([key, key, key + " __declspec(deprecated(sMessage))",
                           key + " __attribute__((deprecated(sMessage)))"]):
        raise ValueError("unexpected deprecation branches")
    source = out / "deprecated.c"
    write_text(source, '#include "xlang_xllm.h"\nvoid clear(xllm_client* p) { xllmClientSetHooks(p, NULL); }\n'
                       'size_t count(xllm_history* p) { return xllmHistoryCount(p); }\n')
    command = [*flags, "-Werror=deprecated-declarations", "-fsyntax-only", source]
    run(command, out, env)
    result = subprocess.run([*command, "-DXLLM_ENABLE_DEPRECATED_WARNINGS"], cwd=out, env=dict(env, LC_ALL="C"),
                            capture_output=True, timeout=60)
    if not result.returncode or b"xllmHistoryCount" not in result.stderr or b"use xllm-session" not in result.stderr:
        raise ValueError("deprecated history still needs the opt-in diagnostic")
    if b"xllmClientSetHooks" not in result.stderr or b"set xllm_request.pHooks" not in result.stderr:
        raise ValueError("deprecated client hooks still need the opt-in diagnostic")
    return dict(branches=variants, probeSha256=sha256(source), defaultAccepted=True, enabledRejected=True)


def audit(xrt, sdk, out, *, name):
    out.mkdir(parents=True)
    session = name == "xllm-session"
    names = PRODUCTS if session else ("xllm",)
    revision, modules, tables = locked_inputs(xrt, out, names)
    table, pkg, stem = tables[name], BINDINGS / name, name.replace("-", "_")
    source = pkg / f"src/{stem}.xl"
    mapping, constants, checks = language_mapping(name, table, source.read_text(encoding="utf8"))
    flags = ["gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-ffunction-sections", "-fdata-sections",
             "-I", sdk, *("-D" + m for m in dict.fromkeys(m for group in modules.values() for m in group))]
    if os.name != "nt":
        flags.append("-fPIC")
    for k in names:
        flags.extend(["-I", BINDINGS / k / "include"])
    env = dict(os.environ)
    counts = {k: len(table[k]) for k in ("functions", "records", "aliases", "macros", "enumerators",
                                        "callbacks", "callbackFields")}
    extra = {}
    if session:
        # This driver alignment is an implementation dependency in addition to the public ABI.
        implementation = (pkg / "vendor/xllm-session.h").read_text(encoding="utf8")
        uses = [line.strip() for line in implementation.splitlines() if "pTestCallData" in line]
        if uses != [
            "void *pTestCallData;",
            "pFork->pTestCallData = pSession->pTestCallData;",
            "pSession->pTestCall(pSession->pTestCallData, pRequest, pCallbacks, ppResponse, pError);",
            "pSession->pTestCallData = pUserData;",
            "pSession->pTestCallData = pCall ? pUserData : NULL;",
            "pDst->pTestCallData = pSrc->pTestCall ? pSrc->pTestCallData : NULL;",
        ] or not {"xllmSessionSetTestCall", "xllmSessionCreateForTest"}.issubset(mapping):
            raise ValueError("review session driver storage and test callback ownership")
        base = tables["xllm"]["functions"]
        if base.keys() & table["functions"].keys() != SHARED or any(
                single(base[k]) != single(table["functions"][k]) for k in SHARED):
            raise ValueError("the common estimate signatures must match xllm")
    else:
        extra["deprecation"] = deprecation(table, flags, out, env)
        checks.append("TYPE(__typeof__(&xllmExecutorInit), void (*)(xllm_executor*));")
    abi = out / "abi.c"
    code = declaration_probe(table, {k: v for k, v in constants.items() if isinstance(v, int)},
                             include=f'#include "xlang_{stem}.h"', api="XRT_API")
    write_text(abi, code + "\n" + "\n".join(checks) + "\n")
    run([*flags, "-fsyntax-only", abi], out, env)
    obj = out / (name + ".o")
    run([*flags, "-c", pkg / f"native/{stem}.c", "-o", obj], out, env)
    defined = set(re.findall(r"^\w+\s+T\s+(\S+)$", run(["nm", "-g", "--defined-only", obj], out, env), re.M))
    symbols = table["functions"].keys() - (SHARED if session else set())
    cleanup = {"xl6SessionFreeSummary", "xl6SessionDestroyCompaction", "xl6SessionGetDriver",
               "xl6SessionSetDriverData", "xl6SessionNativeOpenTest", "xl6SessionNativeSetTest",
                "xl6SessionNativeCompact", "xl6SessionNativeLadder", "xl6SessionNativeSend",
               "xl6SessionRenderGeneration", "xl6SessionNativeRunEvents", "xl6SessionNativeHooks",
               "xl6SessionNativeOps", "xl6SessionNativeSetOps", "xl6SessionOutputCopy",
               "xl6SessionCanClose", "xl6CompactionCanCall"}
    exports = symbols | (cleanup if session else {"xl6XllmCopyInput", "xl6XllmReplyCopy",
        "xl6XllmInstallHooks", "xl6XllmHookModel", "xl6XllmHookProvider",
        "xl6XllmWireCopy", "xl6XllmToolIdCopy", "xl6XllmToolNameCopy", "xl6XllmToolArgsCopy",
        "xl6XllmContentCopy", "xl6XllmReasoningCopy", "xl6XllmRefusalCopy"})
    internal = defined - exports
    if not exports.issubset(defined) or any(not s.startswith(stem + "__") for s in internal):
        raise ValueError(f"unexpected {name} definitions: {sorted(defined ^ exports)}")
    host = set(re.findall(r"^XL6_HOST_XRT_SYMBOL\((\w+)\)$", HOST.read_text(encoding="utf8"), re.M))
    resident = xrt_imports(obj, out, env)
    if not session:
        provider = (pkg / "vendor/xllm.h").read_text(encoding="utf8")
        if (provider.count("xrtNetEngineTryDestroy(") != 1
                or "if (pClient->bEngineOwned && pClient->pNetEngine)" not in provider
                or not {"xrtNetEngineTryDestroy", "xrtNetEngineState", "xrtNetEngineDestroy",
                        "xrtTrySwapErrorTake"}.issubset(resident)):
            raise ValueError("review XLLM private engine retirement")
    if missing := set(resident) - host:
        raise ValueError(f"missing {name} host symbols: {sorted(missing)}")
    imports = undefined_symbols(run(["nm", "-u", obj], out, env))
    peers = {k for k in imports if k.startswith("xllm")}
    if session:
        if not SHARED.issubset(peers) or peers - base.keys():
            raise ValueError("session requires unknown xllm exports or lacks estimates")
        files = ("vendor/xllm.h", "include/xlang_xllm.h", "include/xllm_time.h", "include/xlang_xllm_data.h")
        extra["headers"] = {"xllm": dict(modules=modules["xllm"], files={f: sha256(BINDINGS / "xllm" / f) for f in files})}
        extra["linkDependencies"] = {"xllm": sorted(peers)}
    elif peers:
        raise ValueError("unexpected xllm peer references")
    fields = {key: [] if record["kind"] == "enum" else [path for path, _ in field_layout(record["fieldDeclarations"])]
              for key, (record,) in table["records"].items()}
    report = dict(revision=revision, product=name, compiler=run(["gcc", "--version"], out, env).splitlines()[0],
                  sdkSha256=sha256(sdk / "xrt.h"), implementationSha256=sha256(pkg / f"vendor/{name}.h"),
                  hostSha256=sha256(HOST), probeSha256=sha256(abi), objectSha256=sha256(obj),
                  inventorySha256=sha256(out / (name + ".json")), counts=counts, constants=constants, mapping=mapping,
                  sourceSha256=sha256(source), unmapped=sorted(symbols - mapping.keys()), codecFields=fields,
                  codec=dict(exports=sorted(exports), internal=sorted(internal), resident=resident,
                             platform=sorted(imports - peers - set(resident)), mingwSnprintf="__mingw_snprintf" in imports),
                  **extra)
    write_text(out / "report.json", json.dumps(report, sort_keys=True, indent=2) + "\n")
    return report


model_audit = partial(audit, name="xllm")
session_audit = partial(audit, name="xllm-session")
