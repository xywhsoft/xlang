#include "body_source_reference.h"

void bodySourceSample(BodySourceSample* sample)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *sample = (BodySourceSample){xrtTimer(), heap.AllocCount, heap.ReallocCount};
}

typedef struct Factory {
    xbytesview bytes;
    xvalue* lease;
} Factory;

typedef struct Cursor {
    Factory* source;
    size_t offset;
} Cursor;

static void releaseChunk(void* value, cbytes data, size_t size)
{
    (void)data;
    (void)size;
    xrtValueRelease(value);
}

static xhttpbodystatus nextChunk(void* context, size_t limit, xhttpbodychunk* chunk)
{
    Cursor* cursor = context;
    Factory* source = cursor->source;
    if (limit < 5 || cursor->offset % 5) return XHTTP_BODY_ERROR;
    xvalue* lease = xrtValueRetain(source->lease);
    if (!lease) return XHTTP_BODY_ERROR;
    *chunk = (xhttpbodychunk){source->bytes.Data, 5, releaseChunk, lease};
    cursor->offset += 5;
    return XHTTP_BODY_DATA;
}

static void closeCursor(void* context)
{
    xrtFree(context);
}

static bool openCursor(void* factory, xhttpbodyreaderops* ops, void** context)
{
    Cursor* cursor = xrtMalloc(sizeof(*cursor));
    if (!cursor) return false;
    *cursor = (Cursor){factory, 0};
    *ops = (xhttpbodyreaderops){nextChunk, closeCursor, NULL};
    *context = cursor;
    return true;
}

static void dropFactory(void* context)
{
    Factory* source = context;
    xrtValueRelease(source->lease);
    xrtFree(source);
}

static xhttpbody* makeBody(const xvalue* value)
{
    static const xhttpbodyops ops = {openCursor, dropFactory};
    Factory* source = xrtMalloc(sizeof(*source));
    if (!source) return NULL;
    if (!xrtValueGetBytes(value, &source->bytes) || source->bytes.Size != 5 ||
        !(source->lease = xrtValueRetain(value))) {
        xrtFree(source);
        return NULL;
    }
    xhttpbody* body = xrtHttpBodyCreate(&ops, source, XHTTP_BODY_UNKNOWN, XHTTP_BODY_REPLAYABLE);
    if (!body) dropFactory(source);
    return body;
}

int bodySourceRun(const xvalue* value, int scenario, size_t count, BodySourceSample* result)
{
    int status = -1;
    xhttpbody* body = makeBody(value);
    if (!body) return -1;
    xhttpbodyreader* reader = xrtHttpBodyOpen(body);
    if (!reader) goto done;
    BodySourceSample start;
    bodySourceSample(&start);
    for (size_t i = 0; i < count; ++i) {
        if (!scenario) {
            xhttpbodychunk data = {0};
            if (xrtHttpBodyNext(reader, 5, &data) != XHTTP_BODY_DATA) goto done;
            xrtHttpBodyChunkRelease(&data);
        } else if (scenario == 1) {
            xhttpbodyreader* other = xrtHttpBodyOpen(body);
            if (!other) goto done;
            xrtHttpBodyReaderDestroy(other);
        } else {
            xhttpbody* generated = makeBody(value);
            if (!generated) goto done;
            xrtHttpBodyDestroy(generated);
        }
    }
    bodySourceSample(result);
    result->Seconds -= start.Seconds;
    result->Allocations -= start.Allocations;
    result->Reallocations -= start.Reallocations;
    status = (scenario || xrtHttpBodyReaderBytes(reader) == count * 5) ? 0 : -1;
done:
    xrtHttpBodyReaderDestroy(reader);
    xrtHttpBodyDestroy(body);
    return status;
}
