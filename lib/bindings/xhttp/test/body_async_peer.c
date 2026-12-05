#include "body_async_peer.h"

typedef struct {
    int mode;
    int step;
    xpromise* promise;
} Source;

static void releaseChunk(void* context, cbytes data, size_t size)
{
    (void)context;
    (void)data;
    (void)size;
}

static xhttpbodystatus next(void* context, size_t limit, xhttpbodychunk* chunk)
{
    Source* source = context;
    if (source->step == 0) return XHTTP_BODY_AGAIN;
    if (source->mode == 1) {
        xrtSetErrorInfo(XERR_IO, "test.body.source", 72, "source read failed");
        return XHTTP_BODY_ERROR;
    }
    if (source->step == 2) return XHTTP_BODY_EOF;
    (void)limit; /* A valid limit admits this one-byte chunk. */
    source->step = 2;
    *chunk = (xhttpbodychunk){(const uint8*)"a", 1, releaseChunk, NULL};
    return XHTTP_BODY_DATA;
}

static xfuture* waitForBody(void* context)
{
    Source* source = context;
    xfuture* future = NULL;
    source->promise = xrtPromiseCreate(&future, NULL);
    if (!source->promise) return NULL;
    source->step = 1;
    if (source->mode != 2) (void)xrtPromiseResolve(source->promise, NULL);
    return future;
}

static bool openSource(void* factory, xhttpbodyreaderops* operations, void** reader)
{
    *operations = (xhttpbodyreaderops){next, NULL, waitForBody};
    *reader = factory;
    return true;
}

static void destroySource(void* factory)
{
    Source* source = factory;
    if (source->promise) xrtPromiseDestroy(source->promise);
    xrtFree(source);
}

int xhttpTestBodySource(int mode, xhttpbody** output)
{
    const xhttpbodyops operations = {openSource, destroySource};
    *output = NULL;
    Source* source = xrtCalloc(1, sizeof(*source));
    if (!source) return -1;
    source->mode = mode;
    *output = xrtHttpBodyCreate(&operations, source, XHTTP_BODY_UNKNOWN, XHTTP_BODY_NONE);
    if (*output) return 0;
    xrtFree(source);
    return -1;
}

bool xhttpTestBodyCancellationRequested(const xfuture* future)
{
    xcancel* token = xrtFutureCancelToken(future);
    bool requested = xrtCancelRequested(token);
    xrtCancelDestroy(token);
    return requested;
}
