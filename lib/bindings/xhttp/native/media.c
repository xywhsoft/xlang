#include "xlang_xhttp_media.h"
#include <string.h>

typedef struct XL6XhttpMediaType {
    xmediatype native;
    char storage[];
} XL6XhttpMediaType;

typedef struct XL6XhttpMediaRange {
    xhttpmediarange native;
    char* storage;
    size_t capacity;
} XL6XhttpMediaRange;

void xl6XhttpFreeMediaType(xmediatype* type)
{
    xrtFree(type);
}

void xl6XhttpFreeMediaRange(xhttpmediarange* range)
{
    XL6XhttpMediaRange* owner = (XL6XhttpMediaRange*)range;
    if (!owner) return;
    xrtFree(owner->storage);
    xrtFree(owner);
}

static bool destroyMediaType(void* raw)
{
    xl6XhttpFreeMediaType(raw);
    return true;
}

static bool destroyMediaRange(void* raw)
{
    xl6XhttpFreeMediaRange(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpMediaTypePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.media_type", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyMediaType, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

const XL6_ForeignViewDescriptorV1 xl6XhttpMediaRangePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.media_range", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyMediaRange
};

static xstrview rebase(xstrview view, const char* from, const char* to)
{
    if (view.Data) view.Data = to + (view.Data - from);
    return view;
}

int xl6XhttpParseMediaType(xbytesview text, xmediatype** output)
{
    *output = NULL;
    xmediatype parsed;
    xstrview input = xl6XhttpBytesAsTextView(text);
    if (!xrtHttpMediaTypeParse(input, &parsed)) return -1;
    if (input.Size > SIZE_MAX - sizeof(XL6XhttpMediaType)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6XhttpMediaType* owner = xrtMalloc(sizeof(*owner) + input.Size);
    if (!owner) return -1;
    memcpy(owner->storage, input.Data, input.Size);
    owner->native = (xmediatype){
        rebase(parsed.Type, input.Data, owner->storage),
        rebase(parsed.Subtype, input.Data, owner->storage),
        rebase(parsed.Parameters, input.Data, owner->storage)
    };
    *output = &owner->native;
    return 0;
}

int xl6XhttpAllocMediaRange(xhttpmediarange** output)
{
    XL6XhttpMediaRange* owner = xrtCalloc(1, sizeof(*owner));
    *output = owner ? &owner->native : NULL;
    return owner ? 0 : -1;
}

static xstrview copyPart(char** cursor, xstrview view)
{
    if (!view.Data) return view;
    char* start = *cursor;
    if (view.Size) memcpy(start, view.Data, view.Size);
    *cursor += view.Size;
    return (xstrview){start, view.Size};
}

/* The upstream fields borrow response storage. Copy all three spans into
 * one owner before returning to language code that may close the response. */
int xl6XhttpResponseContentType(const xhttpresponse* response, xmediatype** output)
{
    xmediatype parsed;
    *output = NULL;
    xhttpnext result = xrtHttpResponseContentType(response, &parsed);
    if (result == XHTTP_NEXT_END) return 0;
    if (result != XHTTP_NEXT_ITEM) return -1;
    size_t capacity = SIZE_MAX - sizeof(XL6XhttpMediaType);
    if (parsed.Type.Size > capacity || parsed.Subtype.Size > capacity - parsed.Type.Size ||
        parsed.Parameters.Size > capacity - parsed.Type.Size - parsed.Subtype.Size) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    size_t size = parsed.Type.Size + parsed.Subtype.Size + parsed.Parameters.Size;
    XL6XhttpMediaType* owner = xrtMalloc(sizeof(*owner) + size);
    if (!owner) return -1;
    char* cursor = owner->storage;
    owner->native.Type = copyPart(&cursor, parsed.Type);
    owner->native.Subtype = copyPart(&cursor, parsed.Subtype);
    owner->native.Parameters = copyPart(&cursor, parsed.Parameters);
    *output = &owner->native;
    return 0;
}

static int publishRange(XL6XhttpMediaRange* owner, xhttpnext result, xhttpmediarange parsed)
{
    if (result != XHTTP_NEXT_ITEM) {
        owner->native = (xhttpmediarange){0};
        return result;
    }
    if (parsed.Type.Size > SIZE_MAX - parsed.Subtype.Size ||
        parsed.Type.Size + parsed.Subtype.Size > SIZE_MAX - parsed.Parameters.Size) {
        xrtSetErrorKind(XERR_RANGE);
        return XHTTP_NEXT_ERROR;
    }
    size_t bytes = parsed.Type.Size + parsed.Subtype.Size + parsed.Parameters.Size;
    if (bytes > owner->capacity) {
        char* grown = owner->storage ? xrtRealloc(owner->storage, bytes) : xrtMalloc(bytes);
        if (!grown) return XHTTP_NEXT_ERROR;
        owner->storage = grown;
        owner->capacity = bytes;
    }
    char* cursor = owner->storage;
    parsed.Type = copyPart(&cursor, parsed.Type);
    parsed.Subtype = copyPart(&cursor, parsed.Subtype);
    parsed.Parameters = copyPart(&cursor, parsed.Parameters);
    owner->native = parsed;
    return result;
}

int xl6XhttpReadMediaRange(xhttpmediarange* range, xbytesview list, size_t start, size_t* next)
{
    xhttpmediarange parsed = {0};
    size_t offset = start;
    xhttpnext result = xrtHttpMediaRangeNext(xl6XhttpBytesAsTextView(list), &offset, &parsed);
    int status = publishRange((XL6XhttpMediaRange*)range, result, parsed);
    *next = status == XHTTP_NEXT_ERROR ? start : offset;
    return status;
}

int xl6XhttpReadAcceptRange(xhttpmediarange* range, const xhttpheaders* headers, const xhttpacceptcursor* cursor,
    xhttpacceptcursor* next)
{
    xhttpmediarange parsed = {0};
    xhttpacceptcursor position = *cursor;
    xhttpnext result = xrtHttpAcceptNext(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), &position, &parsed);
    int status = publishRange((XL6XhttpMediaRange*)range, result, parsed);
    *next = status == XHTTP_NEXT_ERROR ? *cursor : position;
    return status;
}
