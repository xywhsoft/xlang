#include "pooled_reference.h"

void pooledSnapshot(PooledSample* sample)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *sample = (PooledSample){xrtTimer(), heap.AllocCount, heap.ReallocCount};
}

static bool one(xtaskpool* pool, xroot root, const xhttpserverrequest* request,
    const xhttpstaticserveconfig* config, bool page)
{
    xfuture* work = page ? xrtHttpReplyStaticFuture(pool, root, request, config)
                         : xrtHttpStaticFileFuture(pool, root, "index.html");
    if (!work) return false;
    xfutureresult result = {0};
    bool ok = xrtFutureWaitFor(work, 10000) == XWAIT_OK && xrtFutureResult(work, &result) &&
        result.State == XFUTURE_RESOLVED && result.Value;
    if (ok && page) {
        xhttpreply* reply = xrtHttpReplyClone(result.Value);
        ok = reply && xrtHttpReplyStatus(reply) == 206;
        if (reply) xrtHttpReplyDestroy(reply);
    } else if (ok) {
        xhttpstaticfile* file = xrtHttpStaticFileRef(result.Value);
        ok = file && xrtHttpStaticFileSize(file) == 5;
        if (file) xrtHttpStaticFileDestroy(file);
    }
    xrtFutureDestroy(work);
    return ok;
}

void pooledRead(const char* path, const xhttpserverrequest* request, bool page, int n,
    PooledSample* cold, PooledSample* warm)
{
    cold->Seconds = warm->Seconds = -1;
    xtaskpoolconfig options = {.Threads = 1, .QueueLimit = 32};
    xhttpstaticserveconfig config;
    xrtHttpStaticServeConfigInit(&config);
    config.Path.Mount = (xstrview){"/docs", 5};
    xroot root = xrtRootOpen(path);
    if (!root) return;
    xtaskpool* pool = xrtTaskPoolCreate(&options);
    if (pool) {
        for (int pass = 0; pass < 2; ++pass) {
            PooledSample before, after;
            pooledSnapshot(&before);
            for (int i = 0; i < (pass ? n : 1); ++i)
                if (!one(pool, root, request, &config, page)) goto cleanup;
            pooledSnapshot(&after);
            *(pass ? warm : cold) = (PooledSample){after.Seconds - before.Seconds,
                after.Allocations - before.Allocations, after.Reallocations - before.Reallocations};
        }
cleanup:
        if (!xrtTaskPoolClose(pool) || xrtTaskPoolWait(pool) != XWAIT_OK || !xrtTaskPoolDestroy(pool))
            warm->Seconds = -1;
    }
    if (!xrtRootClose(root)) warm->Seconds = -1;
}
