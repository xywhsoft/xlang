#include "xlang_xhttp_cache_store.h"
#include <__xl_runtime/xl_foreign_error.h>

static bool releaseRecord(void* value)
{
    xrtHttpCacheRecordRelease(value);
    return true;
}

static bool releaseCache(void* value)
{
    xrtHttpCacheRelease(value);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpCacheRecordPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF,
    .family = "xhttp-policy.cache-record", .watchAlignment = 1, .callAlignment = 1, .Destroy = releaseRecord
};

const XL6_ForeignViewDescriptorV1 xl6XhttpCachePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-policy.cache", .watchAlignment = 1, .callAlignment = 1, .Destroy = releaseCache
};

/* A read-only backend holds a real cache reference. All callbacks are native:
 * clients may call Get and Stats on their own network workers. */
static xhttpcachelookup readOnlyGet(ptr source, const xhttpcachekey* key, xhttpcacherecord** record)
{
    return xrtHttpCacheGet(source, key, record);
}

static bool readOnlyStats(ptr source, xhttpcachestats* output)
{
    return xrtHttpCacheStats(source, output);
}

static xhttpcacheput readOnlyPut(ptr source, xhttpcacherecord* record)
{
    (void)source;
    (void)record;
    return XHTTP_CACHE_PUT_REJECTED;
}

static xhttpcacheput readOnlyReplace(ptr source, const xhttpcacherecord* expected,
    xhttpcacherecord* replacement)
{
    (void)expected;
    return readOnlyPut(source, replacement);
}

static bool readOnlyClear(ptr source)
{
    (void)source;
    xrtSetErrorKind(XERR_STATE);
    return false;
}

static xhttpcachechange readOnlyRemoveRecord(ptr source, const xhttpcacherecord* expected)
{
    (void)expected;
    readOnlyClear(source);
    return XHTTP_CACHE_CHANGE_ERROR;
}

static bool readOnlyRemove(ptr source, const xhttpcachekey* key, size_t* removed)
{
    (void)key;
    if (removed) *removed = 0;
    return readOnlyClear(source);
}

static bool readOnlyRemoveURI(ptr source, xstrview uri, xstrview partition, size_t* removed)
{
    (void)uri;
    (void)partition;
    return readOnlyRemove(source, NULL, removed);
}

static void readOnlyClose(ptr source)
{
    xrtHttpCacheRelease(source);
}

int xl6XhttpCacheReadOnly(const xhttpcache* cache, xhttpcache** output)
{
    static const xhttpcacheops ops = {
        .Get = readOnlyGet, .Put = readOnlyPut, .Insert = readOnlyPut, .Replace = readOnlyReplace,
        .RemoveRecord = readOnlyRemoveRecord, .Remove = readOnlyRemove, .RemoveURI = readOnlyRemoveURI,
        .Clear = readOnlyClear, .Stats = readOnlyStats, .Close = readOnlyClose
    };
    *output = NULL;
    xhttpcache* source = xrtHttpCacheRetain(cache);
    if (!source) return -1;
    *output = xrtHttpCacheOpen(&ops, source);
    if (!*output) xrtHttpCacheRelease(source);
    return *output ? 0 : -1;
}

typedef struct CacheBackend {
    XL6XhttpCacheHandler Handle;
    void* Data;
    XL6XhttpCacheOwner Owner;
    xhttpcache* Storage;
    bool Open;
} CacheBackend;

static bool invalidReply(void)
{
    xrtSetErrorKind(XERR_STATE);
    return false;
}

/* Collect the answer on the caller's stack. Publish it to XRT only after the
 * language callback and its scope have both completed successfully. */
static bool cacheDispatch(CacheBackend* backend, XL6XhttpCacheOperation* op)
{
    xl6_error_scope scope = {0};
    op->Storage = backend->Storage;
    if (!xl6ErrorScopeBegin(&scope)) return false;
    backend->Handle(op, backend->Data);
    xl6_error_result result = xl6ErrorScopeEnd(&scope);
    if (!result.ok) {
        xrtHttpCacheRecordRelease(op->Hit);
        /* XRT cannot report a Close failure. Do not re-publish it to the
         * surrounding release scope or replace the caller's diagnostic. */
        if (op->Kind == XL6_CACHE_CLOSE) xrtErrorFree(result.error);
        else if (result.error) xrtSetErrorTake(result.error);
        else xrtSetErrorKind(XERR_STATE);
        return false;
    }
    if (!op->Answered && op->Kind != XL6_CACHE_CLOSE) return invalidReply();
    return true;
}

bool xl6XhttpCacheHit(XL6XhttpCacheOperation* op, const xhttpcacherecord* value)
{
    if (op->Answered || op->Kind != XL6_CACHE_GET) return invalidReply();
    op->Hit = xrtHttpCacheRecordRetain(value);
    if (!op->Hit) return false;
    op->Status = XHTTP_CACHE_LOOKUP_HIT;
    op->Answered = true;
    return true;
}

bool xl6XhttpCacheMiss(XL6XhttpCacheOperation* op)
{
    if (op->Answered || op->Kind != XL6_CACHE_GET) return invalidReply();
    op->Status = XHTTP_CACHE_LOOKUP_MISS;
    op->Answered = true;
    return true;
}

bool xl6XhttpCacheWritten(XL6XhttpCacheOperation* op, int status)
{
    if (op->Answered || op->Kind < XL6_CACHE_PUT || op->Kind > XL6_CACHE_REPLACE ||
        status < XHTTP_CACHE_PUT_CONFLICT || status > XHTTP_CACHE_PUT_REPLACED ||
        (op->Kind == XL6_CACHE_PUT && status == XHTTP_CACHE_PUT_CONFLICT) ||
        (op->Kind == XL6_CACHE_INSERT && status == XHTTP_CACHE_PUT_REPLACED) ||
        (op->Kind == XL6_CACHE_REPLACE && status == XHTTP_CACHE_PUT_STORED)) return invalidReply();
    op->Status = status;
    op->Answered = true;
    return true;
}

bool xl6XhttpCacheChanged(XL6XhttpCacheOperation* op, int status)
{
    if (op->Answered || op->Kind != XL6_CACHE_REMOVE_RECORD ||
        (status != XHTTP_CACHE_CHANGE_CONFLICT && status != XHTTP_CACHE_CHANGE_APPLIED)) return invalidReply();
    op->Status = status;
    op->Answered = true;
    return true;
}

bool xl6XhttpCacheRemoved(XL6XhttpCacheOperation* op, size_t count)
{
    if (op->Answered || (op->Kind != XL6_CACHE_REMOVE && op->Kind != XL6_CACHE_REMOVE_URI)) return invalidReply();
    op->Removed = count;
    op->Answered = true;
    return true;
}

bool xl6XhttpCacheCleared(XL6XhttpCacheOperation* op)
{
    if (op->Answered || op->Kind != XL6_CACHE_CLEAR) return invalidReply();
    op->Answered = true;
    return true;
}

bool xl6XhttpCacheReported(XL6XhttpCacheOperation* op, const xhttpcachestats* stats)
{
    if (op->Answered || op->Kind != XL6_CACHE_STATS) return invalidReply();
    op->Stats = *stats;
    op->Answered = true;
    return true;
}

/* Keep conditional operations atomic. In particular, never emulate a
 * Replace or RemoveRecord with a separate lookup and mutation. */
bool xl6XhttpCacheForward(XL6XhttpCacheOperation* op)
{
    xhttpcache* target = op->Storage;
    if (op->Answered || !target) return invalidReply();
    switch (op->Kind) {
    case XL6_CACHE_GET:
        op->Status = xrtHttpCacheGet(target, op->Key, &op->Hit);
        if (op->Status == XHTTP_CACHE_LOOKUP_ERROR) return false;
        break;
    case XL6_CACHE_PUT:
        op->Status = xrtHttpCachePut(target, op->Record);
        if (op->Status == XHTTP_CACHE_PUT_ERROR) return false;
        break;
    case XL6_CACHE_INSERT:
        op->Status = xrtHttpCacheInsert(target, op->Record);
        if (op->Status == XHTTP_CACHE_PUT_ERROR) return false;
        break;
    case XL6_CACHE_REPLACE:
        op->Status = xrtHttpCacheReplace(target, op->Expected, op->Record);
        if (op->Status == XHTTP_CACHE_PUT_ERROR) return false;
        break;
    case XL6_CACHE_REMOVE_RECORD:
        op->Status = xrtHttpCacheRemoveRecord(target, op->Expected);
        if (op->Status == XHTTP_CACHE_CHANGE_ERROR) return false;
        break;
    case XL6_CACHE_REMOVE:
        if (!xrtHttpCacheRemove(target, op->Key, &op->Removed)) return false;
        break;
    case XL6_CACHE_REMOVE_URI:
        if (!xrtHttpCacheRemoveURI(target, op->Key->URI, op->Key->Partition, &op->Removed)) return false;
        break;
    case XL6_CACHE_CLEAR:
        if (!xrtHttpCacheClear(target)) return false;
        break;
    case XL6_CACHE_STATS:
        if (!xrtHttpCacheStats(target, &op->Stats)) return false;
        break;
    default: return invalidReply();
    }
    op->Answered = true;
    return true;
}

static xhttpcachelookup customGet(ptr backend, const xhttpcachekey* key, xhttpcacherecord** output)
{
    XL6XhttpCacheOperation op = {.Kind = XL6_CACHE_GET, .Key = key};
    *output = NULL;
    if (!cacheDispatch(backend, &op)) return XHTTP_CACHE_LOOKUP_ERROR;
    *output = op.Hit;
    return op.Status;
}

static xhttpcacheput customWrite(ptr backend, int kind, const xhttpcacherecord* expected, xhttpcacherecord* record)
{
    XL6XhttpCacheOperation op = {.Kind = kind, .Key = xrtHttpCacheRecordKey(record),
        .Expected = expected, .Record = record};
    return cacheDispatch(backend, &op) ? op.Status : XHTTP_CACHE_PUT_ERROR;
}

static xhttpcacheput customPut(ptr backend, xhttpcacherecord* record)
{
    return customWrite(backend, XL6_CACHE_PUT, NULL, record);
}

static xhttpcacheput customInsert(ptr backend, xhttpcacherecord* record)
{
    return customWrite(backend, XL6_CACHE_INSERT, NULL, record);
}

static xhttpcacheput customReplace(ptr backend, const xhttpcacherecord* expected, xhttpcacherecord* record)
{
    return customWrite(backend, XL6_CACHE_REPLACE, expected, record);
}

static xhttpcachechange customRemoveRecord(ptr backend, const xhttpcacherecord* expected)
{
    XL6XhttpCacheOperation op = {.Kind = XL6_CACHE_REMOVE_RECORD,
        .Key = xrtHttpCacheRecordKey(expected), .Expected = expected};
    return cacheDispatch(backend, &op) ? op.Status : XHTTP_CACHE_CHANGE_ERROR;
}

static bool customRemoveKey(ptr backend, int kind, const xhttpcachekey* key, size_t* removed)
{
    XL6XhttpCacheOperation op = {.Kind = kind, .Key = key};
    if (!cacheDispatch(backend, &op)) return false;
    if (removed) *removed = op.Removed;
    return true;
}

static bool customRemove(ptr backend, const xhttpcachekey* key, size_t* removed)
{
    return customRemoveKey(backend, XL6_CACHE_REMOVE, key, removed);
}

static bool customRemoveURI(ptr backend, xstrview uri, xstrview partition, size_t* removed)
{
    const xhttpcachekey key = {.URI = uri, .Partition = partition};
    return customRemoveKey(backend, XL6_CACHE_REMOVE_URI, &key, removed);
}

static bool customClear(ptr backend)
{
    XL6XhttpCacheOperation op = {.Kind = XL6_CACHE_CLEAR};
    return cacheDispatch(backend, &op);
}

static bool customStats(ptr backend, xhttpcachestats* stats)
{
    XL6XhttpCacheOperation op = {.Kind = XL6_CACHE_STATS};
    if (!cacheDispatch(backend, &op)) return false;
    *stats = op.Stats;
    return true;
}

static void customClose(ptr data)
{
    CacheBackend* backend = data;
    xerror* error = xrtTakeError();
    if (backend->Open) {
        XL6XhttpCacheOperation op = {.Kind = XL6_CACHE_CLOSE};
        (void)cacheDispatch(backend, &op);
    }
    xrtHttpCacheRelease(backend->Storage);
    (void)backend->Owner.Drop(backend->Owner.reference.Data);
    xrtFree(backend);
    xrtErrorFree(xrtTakeError());
    if (error) xrtSetErrorTake(error);
}

int xl6XhttpCacheWrap(const xhttpcache* storage, XL6XhttpCacheHandler handle, void* data,
    const XL6XhttpCacheOwner* owner, xhttpcache** output)
{
    static const xhttpcacheops ops = {
        .Get = customGet, .Put = customPut, .Insert = customInsert, .Replace = customReplace,
        .RemoveRecord = customRemoveRecord, .Remove = customRemove, .RemoveURI = customRemoveURI,
        .Clear = customClear, .Stats = customStats, .Close = customClose
    };
    *output = NULL;
    if (!handle || !owner) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    CacheBackend* backend = xrtMalloc(sizeof(*backend));
    if (!backend) return -1;
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(backend);
        return -1;
    }
    *backend = (CacheBackend){.Handle = handle, .Data = data, .Owner = *owner};
    /* Acquire the backing cache once on its creation thread. XRT may
     * subsequently dispatch operations from any client worker. */
    if (storage && !(backend->Storage = xrtHttpCacheRetain(storage))) {
        customClose(backend);
        return -1;
    }
    *output = xrtHttpCacheOpen(&ops, backend);
    if (!*output) {
        customClose(backend);
        return -1;
    }
    backend->Open = true;
    return 0;
}

int xl6XhttpCacheCustom(XL6XhttpCacheHandler handle, void* data, const XL6XhttpCacheOwner* owner, xhttpcache** output)
{
    return xl6XhttpCacheWrap(NULL, handle, data, owner, output);
}
