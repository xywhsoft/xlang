#include "xlang_http_mount.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_fs_resource.h>
#include <stdlib.h>
#include <string.h>

/* A Site is a shareable admission gate. Its borrowed target can only be
 * observed under the mutex. A live call reserves an entry before unlocking.
 * The gate alone keeps neither the pool nor the directory alive. */
struct XL6HttpSite {
    xmutex lock;
    size_t refs;
    size_t active;
    XL6HttpMount* target;
};

struct XL6HttpMount {
    XL6HttpSite* site;
    xroot root;
    xtaskpool* pool;
    bool stopped;
    xfuture** pending;
    size_t count;
    size_t capacity;
    xhttpstaticserveconfig config;
    xstrview* snapshot;
};

static void lockSite(XL6HttpSite* site)
{
    if (!xrtMutexLock(&site->lock)) abort();
}

static void unlockSite(XL6HttpSite* site)
{
    if (!xrtMutexUnlock(&site->lock)) abort();
}

int xl6HttpMountOpen(xvalue* directory, XL6HttpMount** output)
{
    XL6_NativeHandleAccessV1 access = {0};
    xvalue* handle = xrtValueObjectGet(directory, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6FsRootHandlePolicyV1Get(),
        XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return -1;
    xroot root = xrtRootOpenIn(((const xlir_fs_root*)access.raw)->root, ".");
    if (!xl6NativeHandleAccessEndV1(&access) || !root) {
        if (root) xrtRootClose(root);
        return -1;
    }
    XL6HttpMount* mount = xrtCalloc(1, sizeof(*mount));
    XL6HttpSite* site = mount ? xrtCalloc(1, sizeof(*site)) : NULL;
    if (!site || !xrtMutexInit(&site->lock)) {
        xerror* cause = xrtTakeError();
        xrtFree(site);
        xrtFree(mount);
        xrtRootClose(root);
        if (cause) xrtSetErrorTake(cause);
        return -1;
    }
    site->refs = 1;
    mount->root = root;
    mount->site = site;
    xrtHttpStaticServeConfigInit(&mount->config);
    *output = mount;
    return 0;
}

/* Configuration inputs belong to the caller. Pack all text and index
 * views in a single allocation, replacing the previous snapshot only after
 * validating the complete request. No lock is needed before publication. */
bool xl6HttpMountConfigure(XL6HttpMount* mount, xstrview prefix, uint32 flags,
    const xhttpstaticplanconfig* plan, xstrview type, xstrview cache, xstrview boundary,
    const xstrview* indexes, size_t count)
{
    if (mount->pool || mount->stopped) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    xhttpstaticpathconfig path = {.Mount = prefix, .Flags = flags};
    size_t length = 0;
    bool slash = false;
    if (xrtHttpStaticPathWrite(prefix, &path, NULL, 0, &length, &slash) == XHTTP_STATIC_PATH_ERROR)
        return false;
    if (count > SIZE_MAX / sizeof(xstrview) - 4 || plan->MaxRanges > SIZE_MAX / sizeof(xhttpbyterange))
        goto overflow;
    const xstrview fields[] = {prefix, type, cache, boundary};
    size_t total = (count + 4) * sizeof(xstrview);
    for (size_t i = 0; i < count + 4; ++i) {
        xstrview text = i < 4 ? fields[i] : indexes[i - 4];
        if (i >= 4 && (!text.Size || memchr(text.Data, '/', text.Size) ||
            memchr(text.Data, '\\', text.Size) || !xrtPathIsSafeEntry(text, false) ||
            (!(flags & XHTTP_STATIC_PATH_ALLOW_HIDDEN) && text.Data[0] == '.'))) {
            xrtSetErrorKind(XERR_VALUE);
            return false;
        }
        if (text.Size > SIZE_MAX - total) goto overflow;
        total += text.Size;
    }
    xstrview* snapshot = xrtMalloc(total);
    if (!snapshot) return false;
    char* cursor = (char*)(snapshot + count + 4);
    for (size_t i = 0; i < count + 4; ++i) {
        xstrview text = i < 4 ? fields[i] : indexes[i - 4];
        if (text.Size) memcpy(cursor, text.Data, text.Size);
        snapshot[i] = (xstrview){text.Size ? cursor : NULL, text.Size};
        cursor += text.Size;
    }
    xrtFree(mount->snapshot);
    mount->snapshot = snapshot;
    mount->config.Path = (xhttpstaticpathconfig){.Mount = snapshot[0], .Flags = flags};
    mount->config.Reply = (xhttpstaticreplyconfig){
        .Plan = *plan, .ContentType = snapshot[1], .CacheControl = snapshot[2], .Boundary = snapshot[3]
    };
    mount->config.Indexes = count ? snapshot + 4 : NULL;
    mount->config.IndexCount = count;
    return true;
overflow:
    xrtSetErrorKind(XERR_RANGE);
    return false;
}

/* The owning thread is the only writer. Keep the original submission
 * reference until the task can no longer borrow root. No worker executes
 * a cleanup callback into a possibly unloaded client module. */
bool xl6HttpMountTryDrain(XL6HttpMount* mount)
{
    size_t live = 0;
    for (size_t i = 0; i < mount->count; ++i) {
        xfuture* future = mount->pending[i];
        switch (xrtFutureState(future)) {
        case XFUTURE_RESOLVED:
        case XFUTURE_CANCELLED:
        case XFUTURE_FAILED:
            xrtFutureDestroy(future);
            break;
        default:
            mount->pending[live++] = future;
        }
    }
    mount->count = live;
    return live == 0;
}

/* Explicitly requested by the owner, never by a finalizer or Worker.
 * This waits for completion, not success. Each caller's Future keeps its
 * own result and error. */
bool xl6HttpMountDrain(XL6HttpMount* mount)
{
    while (mount->count) {
        xfuture* future = mount->pending[mount->count - 1];
        if (xrtFutureWait(future) != XWAIT_OK) return false;
        --mount->count;
        xrtFutureDestroy(future);
    }
    return true;
}

static int submitStatic(XL6HttpMount* mount, xvalue* pool, const char* path,
    const xhttpserverrequest* request, xfuture** output)
{
    if (mount->stopped || mount->pool) {
        xrtSetErrorKind(XERR_STATE);
        return -1;
    }
    /* Reserve before admission. Reap at capacity so bulk submissions do
     * not scan every outstanding task on every call. */
    if (mount->count == mount->capacity) {
        xl6HttpMountTryDrain(mount);
        if (mount->count == mount->capacity) {
            if (mount->capacity > SIZE_MAX / sizeof(xfuture*) / 2) {
                xrtSetErrorKind(XERR_RANGE);
                return -1;
            }
            size_t capacity = mount->capacity ? mount->capacity * 2 : 8;
            xfuture** next = xrtRealloc(mount->pending, capacity * sizeof(*next));
            if (!next) return -1;
            mount->pending = next;
            mount->capacity = capacity;
        }
    }
    xfuture* future = NULL;
    bool ok = xl6HttpSubmitStatic(pool, mount->root, path, request, &mount->config, &future);
    /* Even if leaving a checked scope or publishing the caller's handle
     * fails, every accepted task still has the mount's lifetime guard. */
    if (!future) return -1;
    mount->pending[mount->count++] = future;
    if (!ok) return -1;
    *output = xrtFutureRef(future);
    return *output ? 0 : -1;
}

int xl6HttpMountFile(XL6HttpMount* mount, xvalue* pool, const char* path, xfuture** output)
{
    return submitStatic(mount, pool, path, NULL, output);
}

int xl6HttpMountReply(XL6HttpMount* mount, xvalue* pool, const xhttpserverrequest* request, xfuture** output)
{
    return submitStatic(mount, pool, NULL, request, output);
}

bool xl6HttpMountStart(XL6HttpMount* mount, uint32 threads, size_t limit)
{
    if (mount->stopped || mount->pool || !xl6HttpMountTryDrain(mount)) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    xtaskpoolconfig config = {.Threads = threads, .QueueLimit = limit};
    mount->pool = xrtTaskPoolCreate(&config);
    if (!mount->pool) return false;
    lockSite(mount->site);
    mount->site->target = mount;
    unlockSite(mount->site);
    return true;
}

int xl6HttpMountSite(XL6HttpMount* mount, XL6HttpSite** output)
{
    XL6HttpSite* site = mount->site;
    lockSite(site);
    bool ok = site->target && site->refs < SIZE_MAX;
    if (ok) ++site->refs;
    unlockSite(site);
    if (!ok) {
        xrtSetErrorKind(XERR_STATE);
        return -1;
    }
    *output = site;
    return 0;
}

void xl6HttpSiteDrop(XL6HttpSite* site)
{
    if (!site) return;
    lockSite(site);
    bool last = --site->refs == 0;
    unlockSite(site);
    if (last) {
        if (!xrtMutexUnit(&site->lock)) abort();
        xrtFree(site);
    }
}

static XL6HttpMount* enterSite(XL6HttpSite* site)
{
    lockSite(site);
    XL6HttpMount* mount = site->target;
    if (mount) ++site->active;
    unlockSite(site);
    if (!mount) xrtSetErrorKind(XERR_STATE);
    return mount;
}

static void leaveSite(XL6HttpSite* site)
{
    lockSite(site);
    --site->active;
    unlockSite(site);
}

int xl6HttpSiteOpen(XL6HttpSite* site, const char* path, xfuture** output)
{
    XL6HttpMount* mount = enterSite(site);
    if (!mount) return -1;
    *output = xrtHttpStaticFileFuture(mount->pool, mount->root, path);
    leaveSite(site);
    return *output ? 0 : -1;
}

int xl6HttpSiteReply(XL6HttpSite* site, const xhttpserverrequest* request, xfuture** output)
{
    XL6HttpMount* mount = enterSite(site);
    if (!mount) return -1;
    *output = xrtHttpReplyStaticFuture(mount->pool, mount->root, request, &mount->config);
    leaveSite(site);
    return *output ? 0 : -1;
}

bool xl6HttpSiteServe(XL6HttpSite* site, xhttpconn* connection)
{
    XL6HttpMount* mount = enterSite(site);
    if (!mount) return false;
    bool ok = xrtHttpConnStatic(connection, mount->pool, mount->root, &mount->config);
    leaveSite(site);
    return ok;
}

/* The HTTP continuations can still be using Root after the final language
 * Future is dropped. Also wait for native finalizer credits from opened
 * files and bodies. A busy return leaves an owner for the next safe point. */
bool xl6HttpMountStop(XL6HttpMount* mount)
{
    mount->stopped = true;
    XL6HttpSite* site = mount->site;
    lockSite(site);
    site->target = NULL;
    bool busy = site->active != 0;
    unlockSite(site);
    if (busy || !xl6HttpMountTryDrain(mount)) return false;
    if (!mount->pool) return true;
    if (!xrtTaskPoolClose(mount->pool)) return false;
    if (xrtTaskPoolTryJoinV1(mount->pool) != XWAIT_OK) return false;
    if (!xrtTaskPoolDestroy(mount->pool)) return false;
    mount->pool = NULL;
    return true;
}

/* Rollback is only possible before start. */
void xl6HttpMountDrop(XL6HttpMount* mount)
{
    if (!mount) return;
    xrtFree(mount->pending);
    xrtFree(mount->snapshot);
    xl6HttpSiteDrop(mount->site);
    xrtRootClose(mount->root);
    xrtFree(mount);
}

static bool destroyMount(void* raw)
{
    if (!xl6HttpMountStop(raw)) return false;
    xl6HttpMountDrop(raw);
    return true;
}

static bool destroySite(void* raw)
{
    xl6HttpSiteDrop(raw);
    return true;
}

static bool destroyOpenFuture(void* raw)
{
    xrtFutureDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6HttpMountPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.static-mount", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyMount,
    .flags = XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE
};

const XL6_ForeignViewDescriptorV1 xl6HttpSitePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.static-site", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroySite,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

const XL6_ForeignViewDescriptorV1 xl6HttpOpenFuturePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.static-file-future", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyOpenFuture
};
