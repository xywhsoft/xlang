#include "xlang_xhttp_body.h"
#include <string.h>

void xl6XhttpReleasePinnedBodyBytes(void* owner, cbytes data, size_t size)
{
    (void)data;
    (void)size;
    xrtValueRelease(owner);
}

int xl6XhttpBodyBorrowBytes(const xvalue* value, xhttpbody** output)
{
    xbytesview data;
    *output = NULL;
    if (!xrtValueGetBytes(value, &data)) return -1;
    xvalue* owner = xrtValueRetain(value);
    if (!owner) return -1;
    *output = xrtHttpBodyReference(data, xl6XhttpReleasePinnedBodyBytes, owner);
    if (*output) return 0;
    xerror* error = xrtTakeError();
    xrtValueRelease(owner);
    xrtSetErrorTake(error);
    return -1;
}

xbytesview xl6XhttpBodyView(const xhttpbody* body)
{
    xbytesview data = {0};
    if (xrtHttpBodyView(body, &data) && !data.Data)
        data.Data = (const uint8*)"";
    return data;
}

int xl6XhttpBodyNext(xhttpbodyreader* reader, size_t limit, xhttpbodychunk* chunk)
{
    if (chunk->Release) {
        xrtSetErrorInfo(XERR_STATE, "xlang.xhttp.body", 1, "Release the current body chunk before reading another");
        return XHTTP_BODY_ERROR;
    }
    return xrtHttpBodyNext(reader, limit, chunk);
}

static bool raiseCause(const xerror* error)
{
    if (!error) return true;
    xrtSetError(error);
    return false;
}

bool xl6XhttpBodyReaderRaiseCause(const xhttpbodyreader* reader)
{
    return raiseCause(xrtHttpBodyReaderError(reader));
}

bool xl6XhttpBodyReadyRaiseCause(const xfuture* future)
{
    return raiseCause(xrtFutureError(future));
}

int xl6XhttpBodyChunkAllocate(xhttpbodychunk** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6XhttpBodyChunkDrop(xhttpbodychunk* chunk)
{
    xrtHttpBodyChunkRelease(chunk);
    xrtFree(chunk);
}

xbytesview xl6XhttpBodyChunkCopy(const xhttpbodychunk* chunk)
{
    return (xbytesview){chunk->Data, chunk->Size};
}

struct XL6XhttpBodyParts {
    size_t count;
    size_t capacity;
    xhttpbodypiece* pieces;
};

/* The pointers after the contiguous XRT records pin the language byte inputs. */
static xvalue** partsByteOwners(const XL6XhttpBodyParts* parts)
{
    return (xvalue**)(parts->pieces + parts->capacity);
}

static bool reservePart(XL6XhttpBodyParts* parts)
{
    if (parts->count < parts->capacity) return true;
    const size_t max = SIZE_MAX / (sizeof(xhttpbodypiece) + sizeof(xvalue*));
    if (parts->capacity == max) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    const size_t capacity = parts->capacity > max / 2 ? max :
        (parts->capacity ? parts->capacity * 2 : 4);
    xhttpbodypiece* pieces = xrtMalloc(capacity * (sizeof(*pieces) + sizeof(xvalue*)));
    if (!pieces) return false;
    if (parts->count) {
        memcpy(pieces, parts->pieces, parts->count * sizeof(*pieces));
        memcpy(pieces + capacity, partsByteOwners(parts), parts->count * sizeof(xvalue*));
    }
    xrtFree(parts->pieces);
    parts->pieces = pieces;
    parts->capacity = capacity;
    return true;
}

int xl6XhttpBodyPartsAllocate(XL6XhttpBodyParts** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6XhttpBodyPartsDrop(XL6XhttpBodyParts* parts)
{
    if (!parts) return;
    for (size_t i = 0; i < parts->count; ++i) {
        if (parts->pieces[i].Kind == XHTTP_BODY_PIECE_BYTES)
            xrtValueRelease(partsByteOwners(parts)[i]);
        else
            xrtHttpBodyDestroy(parts->pieces[i].Body);
    }
    xrtFree(parts->pieces);
    xrtFree(parts);
}

bool xl6XhttpBodyPartsAppendBytes(XL6XhttpBodyParts* parts, const xvalue* value)
{
    xbytesview data;
    if (!xrtValueGetBytes(value, &data) || !reservePart(parts)) return false;
    xvalue* owner = xrtValueRetain(value);
    if (!owner) return false;
    parts->pieces[parts->count] = xrtHttpBodyPieceBytes(data);
    partsByteOwners(parts)[parts->count++] = owner;
    return true;
}

bool xl6XhttpBodyPartsAppendBody(XL6XhttpBodyParts* parts, xhttpbody* body)
{
    if (!reservePart(parts)) return false;
    xhttpbody* owner = xrtHttpBodyRef(body);
    if (!owner) return false;
    parts->pieces[parts->count] = xrtHttpBodyPieceBody(owner);
    partsByteOwners(parts)[parts->count++] = NULL;
    return true;
}

int xl6XhttpBodyPartsBuild(const XL6XhttpBodyParts* parts, xhttpbody** output)
{
    *output = xrtHttpBodyCompose(parts->pieces, parts->count);
    return *output ? 0 : -1;
}

static bool destroyBody(void* raw) { xrtHttpBodyDestroy(raw); return true; }
static bool destroyReader(void* raw) { xrtHttpBodyReaderDestroy(raw); return true; }
static bool destroyChunk(void* raw) { xl6XhttpBodyChunkDrop(raw); return true; }
static bool destroyReady(void* raw) { xrtFutureDestroy(raw); return true; }
static bool destroyParts(void* raw) { xl6XhttpBodyPartsDrop(raw); return true; }

#define BODY_POLICY(name, label, destroy) \
    const XL6_ForeignViewDescriptorV1 name = { \
        .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG, \
        .family = "xhttp." label, .watchAlignment = 1, .callAlignment = 1, .Destroy = destroy \
    }

BODY_POLICY(xl6XhttpBodyPolicy, "body", destroyBody);
BODY_POLICY(xl6XhttpBodyReaderPolicy, "body.reader", destroyReader);
BODY_POLICY(xl6XhttpBodyChunkPolicy, "body.chunk", destroyChunk);
BODY_POLICY(xl6XhttpBodyReadyPolicy, "body.ready", destroyReady);
BODY_POLICY(xl6XhttpBodyPartsPolicy, "body.parts", destroyParts);
