#include <string.h>
#include "xlang_xhttp_body_stream.h"

struct XL6XhttpBodyStreamPair {
    xhttpbody* body;
    xhttpbodystream* producer;
};

int xl6XhttpBodyStreamCreate(const xhttpbodystreamconfig* config, XL6XhttpBodyStreamPair** output)
{
    *output = NULL;
    xhttpbodystream* producer = NULL;
    xhttpbody* body = xrtHttpBodyStreamCreate(config, &producer);
    if (!body) return -1;
    XL6XhttpBodyStreamPair* pair = xrtMalloc(sizeof(*pair));
    if (!pair) {
        xerror* error = xrtTakeError();
        xrtHttpBodyDestroy(body);
        xrtHttpBodyStreamDestroy(producer);
        xrtSetErrorTake(error);
        return -1;
    }
    *pair = (XL6XhttpBodyStreamPair){body, producer};
    *output = pair;
    return 0;
}

void xl6XhttpBodyStreamPairDrop(XL6XhttpBodyStreamPair* pair)
{
    if (!pair) return;
    xrtHttpBodyDestroy(pair->body);
    xrtHttpBodyStreamDestroy(pair->producer);
    xrtFree(pair);
}

/* The private pair owns only the endpoints still waiting for publication. */
int xl6XhttpBodyStreamPairTakeBody(XL6XhttpBodyStreamPair* pair, xhttpbody** output)
{
    *output = pair->body;
    pair->body = NULL;
    return *output ? 0 : -1;
}

int xl6XhttpBodyStreamPairTakeProducer(XL6XhttpBodyStreamPair* pair, xhttpbodystream** output)
{
    *output = pair->producer;
    pair->producer = NULL;
    return *output ? 0 : -1;
}

int xl6XhttpBodyStreamWriteBytes(xhttpbodystream* stream, const xvalue* value)
{
    xbytesview data;
    if (!xrtValueGetBytes(value, &data)) return XHTTP_BODY_STREAM_ERROR;
    xvalue* owner = xrtValueRetain(value);
    if (!owner) return XHTTP_BODY_STREAM_ERROR;
    xhttpbodystreamresult result = xrtHttpBodyStreamWriteRef(
        stream, data, xl6XhttpReleasePinnedBodyBytes, owner);
    if (result != XHTTP_BODY_STREAM_OK) {
        xerror* error = xrtTakeError();
        xrtValueRelease(owner);
        xrtSetErrorTake(error);
    }
    return result;
}

static bool destroyProducer(void* raw)
{
    xrtHttpBodyStreamDestroy(raw);
    return true;
}

static bool destroyPair(void* raw)
{
    xl6XhttpBodyStreamPairDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpBodyStreamPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.body.stream",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyProducer
};

const XL6_ForeignViewDescriptorV1 xl6XhttpBodyStreamPairPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.body.stream.pair",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyPair
};

int xl6XhttpStreamWriteTake(xhttpbodystream* stream, xbuffer* input)
{
    xhttpbodystreamresult result = xrtHttpBodyStreamWriteTake(stream, input->Data, input->Size);
    if (result == XHTTP_BODY_STREAM_OK) *input = (xbuffer){0};
    return result;
}

typedef struct XL6XhttpStreamParts {
    const xbytesview* items;
    size_t count;
} XL6XhttpStreamParts;

static bool fillStreamParts(void* output, size_t capacity, void* context)
{
    const XL6XhttpStreamParts* parts = context;
    uint8* cursor = output;
    for (size_t i = 0; i < parts->count; ++i) {
        xbytesview item = parts->items[i];
        if (item.Size > capacity) return false;
        if (item.Size) memcpy(cursor, item.Data, item.Size);
        cursor += item.Size;
        capacity -= item.Size;
    }
    return capacity == 0;
}

int xl6XhttpStreamWriteParts(xhttpbodystream* stream, const xbytesview* items, size_t count)
{
    size_t total = 0;
    for (size_t i = 0; i < count; ++i) {
        if (items[i].Size > SIZE_MAX - total) {
            xrtSetErrorKind(XERR_RANGE);
            return XHTTP_BODY_STREAM_ERROR;
        }
        total += items[i].Size;
    }
    XL6XhttpStreamParts parts = {items, count};
    return xrtHttpBridgeBodyStreamBuild(stream, total, fillStreamParts, &parts);
}

/* Only the synchronous call may borrow this cursor into the reserved node. */
struct XL6XhttpBodyOutput {
    uint8_t* next;
    size_t remaining;
    bool rejected;
};

size_t xl6XhttpBodyOutputRemaining(XL6XhttpBodyOutput* output)
{
    return output->remaining;
}

static bool outputOverflow(XL6XhttpBodyOutput* output)
{
    output->rejected = true;
    xrtSetErrorInfo(XERR_RANGE, "xhttp.body", 0, "HTTP body fill exceeded the reserved byte count");
    return false;
}

bool xl6XhttpBodyOutputAppend(XL6XhttpBodyOutput* output, xbytesview value)
{
    if (value.Size > output->remaining || output->rejected) return outputOverflow(output);
    if (value.Size) memcpy(output->next, value.Data, value.Size);
    output->next += value.Size;
    output->remaining -= value.Size;
    return true;
}

bool xl6XhttpBodyOutputText(XL6XhttpBodyOutput* output, xstrview value)
{
    return xl6XhttpBodyOutputAppend(output, (xbytesview){(const uint8_t*)value.Data, value.Size});
}

bool xl6XhttpBodyOutputByte(XL6XhttpBodyOutput* output, uint8_t value)
{
    if (!output->remaining || output->rejected) return outputOverflow(output);
    *output->next++ = value;
    --output->remaining;
    return true;
}

typedef struct XL6XhttpBodyWriter {
    XL6XhttpBodyFill fill;
    void* user;
} XL6XhttpBodyWriter;

static bool fillStreamNode(void* data, size_t size, void* context)
{
    const XL6XhttpBodyWriter* writer = context;
    XL6XhttpBodyOutput output = {data, size, false};
    if (!writer->fill(&output, writer->user)) {
        if (!xrtGetError()) xrtSetErrorInfo(XERR_VALUE, "xhttp.body", 0, "HTTP body fill declined");
        return false;
    }
    /* Catching an overflow inside the callback cannot publish a partial record. */
    if (output.rejected) return outputOverflow(&output);
    if (output.remaining) {
        xrtSetErrorInfo(XERR_VALUE, "xhttp.body", 0, "HTTP body fill wrote fewer bytes than reserved");
        return false;
    }
    return true;
}

int xl6XhttpStreamBuild(xhttpbodystream* stream, size_t size, XL6XhttpBodyFill fill, void* user)
{
    XL6XhttpBodyWriter writer = {fill, user};
    return xrtHttpBridgeBodyStreamBuild(stream, size, fill ? fillStreamNode : NULL, &writer);
}
