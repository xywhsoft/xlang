#include "xlang_xrpc_decode.h"
#include <string.h>

struct XL6RpcDecoder {
    size_t Capacity, Count;
    xrpcresponses* Snapshot;
    xerror* Diagnostic;
    xrpcreceiveinfo Receipt;
    /* The allocation continues with Capacity naturally aligned slots. */
};

_Static_assert(sizeof(XL6RpcDecoder) % _Alignof(xrpcmessage) == 0, "RPC scratch alignment");
_Static_assert(sizeof(XL6RpcMessage) == sizeof(xrpcmessage), "RPC scratch stride");

static bool dropDecoder(void* raw)
{
    xl6RpcDecoderFree(raw);
    return true;
}

static bool dropResponses(void* raw)
{
    xrpcResponsesRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RpcDecoderPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrpc.decoder",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropDecoder
};

const XL6_ForeignViewDescriptorV1 xl6RpcResponsesPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrpc.responses",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropResponses,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

int xl6RpcDecoderAllocate(size_t capacity, XL6RpcDecoder** output)
{
    *output = NULL;
    if (!capacity || capacity > (SIZE_MAX - sizeof(XL6RpcDecoder)) / sizeof(xrpcmessage)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6RpcDecoder* decoder = xrtMalloc(sizeof(*decoder) + capacity * sizeof(xrpcmessage));
    if (!decoder) return -1;
    *decoder = (XL6RpcDecoder){.Capacity = capacity};
    *output = decoder;
    return 0;
}

void xl6RpcDecoderFree(XL6RpcDecoder* decoder)
{
    if (!decoder) return;
    xrpcResponsesRelease(decoder->Snapshot);
    if (decoder->Diagnostic) xrtErrorFree(decoder->Diagnostic);
    xrtFree(decoder);
}

/* Protocol failures have a status AND a diagnostic. Leaving the latter
 * in the host error slot would discard the status at the call boundary. */
static void beginDecode(XL6RpcDecoder* decoder)
{
    decoder->Count = 0;
    if (decoder->Diagnostic) {
        xrtErrorFree(decoder->Diagnostic);
        decoder->Diagnostic = NULL;
    }
}

bool xl6RpcDecoderRaiseDiagnostic(XL6RpcDecoder* decoder)
{
    if (!decoder->Diagnostic) return true;
    xrtSetError(decoder->Diagnostic);
    return false;
}

static XL6RpcTextRange rangeOf(xstrview input, xstrview span)
{
    return (XL6RpcTextRange){span.Data ? (size_t)(span.Data - input.Data) : 0, span.Size};
}

static XL6RpcValue valueOf(xstrview input, xrpcvalue value)
{
    return (XL6RpcValue){value.Kind, rangeOf(input, value.Raw)};
}

XL6RpcMessage xl6RpcProjectMessage(xstrview input, const xrpcmessage* m)
{
    return (XL6RpcMessage){
        m->Kind, m->Reason, m->Flags, rangeOf(input, m->Wire),
        valueOf(input, m->Id), valueOf(input, m->Method), valueOf(input, m->Params),
        valueOf(input, m->Result), valueOf(input, m->Error), valueOf(input, m->ErrorCode),
        valueOf(input, m->ErrorMessage), valueOf(input, m->ErrorData)
    };
}

int xl6RpcDecode(XL6RpcDecoder* decoder, xstrview input, const xrpcdecodeconfig* config,
                 int* status, xrpcdocument* document)
{
    beginDecode(decoder);
    xrpcmessage* messages = (xrpcmessage*)(decoder + 1);
    *status = xrpcDecode(input, config, messages, decoder->Capacity, document);
    if (*status == XRPC_DECODE_LOCAL_ERROR) return 0;
    if (*status == XRPC_DECODE_PARSE_ERROR) {
        decoder->Diagnostic = xrtTakeError();
        return 1;
    }
    /* Reuse the untyped tail allocation, without aliasing pointer fields as
     * integers. Finish all projections while the input is still borrowed. */
    for (size_t i = 0; i < document->Count; ++i) {
        XL6RpcMessage item = xl6RpcProjectMessage(input, messages + i);
        memcpy(messages + i, &item, sizeof(item));
    }
    decoder->Count = document->Count;
    return 1;
}

int xl6RpcDecoderGet(XL6RpcDecoder* decoder, size_t index, XL6RpcMessage* output)
{
    if (index >= decoder->Count) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    memcpy(output, (const unsigned char*)(decoder + 1) + index * sizeof(*output), sizeof(*output));
    return 1;
}

static bool boundary(xstrview input, size_t index)
{
    return index == input.Size || ((unsigned char)input.Data[index] & 0xc0u) != 0x80u;
}

int xl6RpcText(xstrview input, XL6RpcTextRange span, xstrview* output)
{
    if (span.Offset > input.Size || span.Size > input.Size - span.Offset ||
        !boundary(input, span.Offset) || !boundary(input, span.Offset + span.Size)) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    *output = (xstrview){span.Size ? input.Data + span.Offset : "", span.Size};
    return 1;
}

int xl6RpcResponsesRead(XL6RpcDecoder* decoder, xstrview input, const xrpcresponseconfig* config,
                        int* status)
{
    beginDecode(decoder);
    xrpcmessage* scratch = (xrpcmessage*)(decoder + 1);
    xrpcresponses* snapshot = NULL;
    *status = xrpcResponsesRead(input, config, scratch, decoder->Capacity, &snapshot);
    if (*status == XRPC_RESPONSE_LOCAL_ERROR) return 0;
    if (*status != XRPC_RESPONSE_DONE) {
        decoder->Diagnostic = xrtTakeError();
        return 1;
    }
    xrpcResponsesRelease(decoder->Snapshot);
    decoder->Snapshot = snapshot;
    decoder->Receipt = (xrpcreceiveinfo){0};
    return 1;
}

int xl6RpcReceive(xrpcpending* table, xstrview input, XL6RpcDecoder* decoder, XL6RpcResolutions* output,
                  const xrpcresponseconfig* config, int* status)
{
    beginDecode(decoder);
    output->Count = 0;
    xrpcmessage* scratch = (xrpcmessage*)(decoder + 1);
    xrpcresponses* snapshot = NULL;
    xrpcreceiveinfo receipt = {.Size = sizeof(receipt)};
    *status = xrpcReceive(table, input, config, scratch, decoder->Capacity, output->Items, output->Capacity,
                          &snapshot, &receipt);
    if (*status == XRPC_RESPONSE_LOCAL_ERROR) return 0;
    if (*status != XRPC_RESPONSE_DONE) {
        decoder->Diagnostic = xrtTakeError();
        return 1;
    }
    /* The calls are already removed. No view creation, retain or other
     * fallible work here. The caller may retry snapshot() independently. */
    xrpcResponsesRelease(decoder->Snapshot);
    decoder->Snapshot = snapshot;
    decoder->Receipt = receipt;
    output->Count = receipt.Count;
    return 1;
}

int xl6RpcReceiveInfo(XL6RpcDecoder* decoder, xrpcreceiveinfo* output)
{
    if (!decoder->Receipt.Size) {
        xrtSetErrorKind(XERR_STATE);
        return 0;
    }
    *output = decoder->Receipt;
    return 1;
}

int xl6RpcResponsesRetain(xrpcresponses* responses, xrpcresponses** output)
{
    *output = NULL;
    if (!xrpcResponsesRetain(responses)) return -1;
    *output = responses;
    return 0;
}

int xl6RpcDecoderSnapshot(XL6RpcDecoder* decoder, xrpcresponses** output)
{
    return xl6RpcResponsesRetain(decoder->Snapshot, output);
}

static int responseInfo(xrpcresponses* responses, xrpcresponseinfo* info)
{
    info->Size = sizeof(*info);
    return xrpcResponsesInfo(responses, info);
}

int xl6RpcResponsesInfo(xrpcresponses* responses, XL6RpcResponseInfo* output)
{
    xrpcresponseinfo info;
    if (!responseInfo(responses, &info)) return 0;
    *output = (XL6RpcResponseInfo){info.Size, info.Count, info.OwnedBytes, info.Batch};
    return 1;
}

int xl6RpcResponsesGet(xrpcresponses* responses, size_t index, XL6RpcMessage* output)
{
    xrpcresponseinfo info;
    if (!responseInfo(responses, &info)) return 0;
    if (index >= info.Count) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    *output = xl6RpcProjectMessage(info.Wire, &info.Messages[index]);
    return 1;
}

int xl6RpcResponsesId(xrpcresponses* responses, size_t index, xstrview* output)
{
    xrpcresponseinfo info;
    if (!responseInfo(responses, &info)) return 0;
    if (index >= info.Count) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    *output = info.Ids[index];
    return 1;
}

int xl6RpcResponsesWire(xrpcresponses* responses, xstrview* output)
{
    xrpcresponseinfo info;
    if (!responseInfo(responses, &info)) return 0;
    *output = info.Wire;
    return 1;
}

int xl6RpcResponsesText(xrpcresponses* responses, XL6RpcTextRange span, xstrview* output)
{
    xrpcresponseinfo info;
    if (!responseInfo(responses, &info)) return 0;
    return xl6RpcText(info.Wire, span, output);
}
