#include "xlang_http_files.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_fs_resource.h>
#include <__xl_runtime/xl6_execution_resource.h>

typedef struct FilePoolAccess {
    XL6_NativeHandleAccessV1 handle;
    XL6_ExecutionScopeV1 execution;
    XL6_TaskNativeScopeV1 submission;
} FilePoolAccess;

static bool leaveFilePool(FilePoolAccess* use)
{
    if (use->submission.native) xl6TaskNativeEndV1(&use->submission);
    if (use->execution.resource) xl6ExecutionResourceLeaveV1(&use->execution);
    return xl6NativeHandleAccessEndV1(&use->handle);
}

static bool enterFilePool(xvalue* pool, FilePoolAccess* use)
{
    xvalue* handle = xrtValueObjectGet(pool, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6TaskPoolHandlePolicyV1Get(),
        XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &use->handle)) return false;
    if (xl6ExecutionResourceEnterV1(use->handle.raw, true, &use->execution) &&
        xl6TaskNativeBeginV1(use->execution.pool, &use->submission)) return true;
    leaveFilePool(use);
    return false;
}

/* Only borrow the application pool through admission. The mount tracks
 * the accepted task, and XRT holds its own credits for asynchronous files. */
bool xl6HttpSubmitStatic(xvalue* pool, xroot root, const char* path,
    const xhttpserverrequest* request, const xhttpstaticserveconfig* config, xfuture** output)
{
    FilePoolAccess use = {0};
    if (!enterFilePool(pool, &use)) return false;
    *output = request ? xrtHttpReplyStaticFuture(use.submission.native, root, request, config)
                      : xrtHttpStaticFileFuture(use.submission.native, root, path);
    return leaveFilePool(&use) && *output;
}

int xl6HttpStaticFileOpen(xvalue* pool, xvalue* directory, const char* path, xhttpstaticfile** output)
{
    XL6_NativeHandleAccessV1 root = {0};
    xvalue* handle = xrtValueObjectGet(directory, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6FsRootHandlePolicyV1Get(),
        XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &root)) return -1;
    FilePoolAccess use = {0};
    bool ok = enterFilePool(pool, &use);
    if (ok) {
        *output = xrtHttpStaticFileOpen(use.submission.native, ((const xlir_fs_root*)root.raw)->root, path);
        ok = leaveFilePool(&use) && *output;
    }
    return xl6NativeHandleAccessEndV1(&root) && ok ? 0 : -1;
}

static bool destroyStaticFile(void* file)
{
    xrtHttpStaticFileDestroy(file);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6HttpStaticFilePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.static-file", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyStaticFile
};

/* Inspect and adopt the same open file. No second path lookup and no
 * HTTP static resource, metadata validators or retained root are needed. */
static XL6HttpFileSource* openSource(xtaskpool* pool, xroot root, const char* path)
{
    xfileoptions options;
    xrtFileOptionsInit(&options);
    options.Flags = XFILE_READ;
    xfile file = root ? xrtRootFileOpen(root, path, &options) : xrtFileOpen(path, &options);
    if (!file) return NULL;
    xfileinfo info;
    if (!xrtFileStat(file, &info)) goto fail;
    if (info.Type != XFILE_TYPE_FILE) {
        xrtSetErrorKind(XERR_TYPE);
        goto fail;
    }
    if (!(info.Available & XFILE_INFO_SIZE)) {
        xrtSetErrorKind(XERR_UNSUPPORTED);
        goto fail;
    }
    if (info.Size > (uint64)INT64_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        goto fail;
    }
    XL6HttpFileSource* source = xrtMalloc(sizeof(*source));
    if (!source) goto fail;
    source->size = info.Size;
    source->file = xrtAsyncFileAdopt(pool, file);
    if (source->file) return source;
    xrtFree(source);
fail: {
        xerror* cause = xrtTakeError();
        xrtClose(file);
        if (cause) xrtSetErrorTake(cause);
        return NULL;
    }
}

static int fromPath(xvalue* pool, XL6_NativeHandleAccessV1* access,
    const char* path, XL6HttpFileSource** output)
{
    FilePoolAccess use = {0};
    XL6HttpFileSource* source = NULL;
    bool ok = enterFilePool(pool, &use);
    if (ok) {
        xroot root = access ? ((const xlir_fs_root*)access->raw)->root : NULL;
        if (!access || root) source = openSource(use.submission.native, root, path);
        else xrtSetErrorKind(XERR_STATE);
        ok = leaveFilePool(&use);
    }
    if (access && !xl6NativeHandleAccessEndV1(access)) ok = false;
    if (!source) return -1;
    if (!ok) {
        xerror* cause = xrtTakeError();
        xl6HttpDropFileSource(source);
        if (cause) xrtSetErrorTake(cause);
        return -1;
    }
    *output = source;
    return 0;
}

int xl6HttpSourceOpen(xvalue* pool, const char* path, XL6HttpFileSource** output)
{
    return fromPath(pool, NULL, path, output);
}

int xl6HttpSourceOpenIn(xvalue* pool, xvalue* directory, const char* path, XL6HttpFileSource** output)
{
    XL6_NativeHandleAccessV1 root = {0};
    xvalue* handle = xrtValueObjectGet(directory, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6FsRootHandlePolicyV1Get(),
        XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &root)) return -1;
    return fromPath(pool, &root, path, output);
}

/* Reserve the owner before taking the file. A failed take leaves all
 * existing aliases of the static resource in their original state. */
int xl6HttpTakeFile(xhttpstaticfile* file, XL6HttpFileSource** output)
{
    XL6HttpFileSource* source = xrtMalloc(sizeof(*source));
    if (!source) return -1;
    source->size = xrtHttpStaticFileSize(file);
    source->file = xrtHttpStaticFileTakeFile(file);
    if (!source->file) {
        xrtFree(source);
        return -1;
    }
    *output = source;
    return 0;
}

void xl6HttpDropFileSource(XL6HttpFileSource* source)
{
    if (!source) return;
    if (source->file) xrtFutureDestroy(xrtAsyncFileClose(source->file));
    xrtFree(source);
}

static bool destroyFileSource(void* source)
{
    xl6HttpDropFileSource(source);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6HttpFileSourcePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.file-source", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyFileSource
};

static bool destroyFileFuture(void* future)
{
    xrtFutureDestroy(future);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6HttpFileBodyPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.file-body-future", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyFileFuture
};

const XL6_ForeignViewDescriptorV1 xl6HttpFileReplyPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.file-reply-future", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyFileFuture
};

/* Native file submissions copy their path and request options and acquire
 * pool resource credits. Keep the language entry gate only through admission. */
int xl6HttpFileBodyOpen(xvalue* pool, const char* path, const xhttpbodyfileconfig* config, xfuture** output)
{
    FilePoolAccess use = {0};
    if (!enterFilePool(pool, &use)) return -1;
    *output = xrtHttpBodyFileFuture(use.submission.native, path, config);
    return leaveFilePool(&use) && *output ? 0 : -1;
}

int xl6HttpFileBodyRange(xvalue* pool, const char* path, uint64 offset, uint64 length,
    const xhttpbodyfileconfig* config, xfuture** output)
{
    FilePoolAccess use = {0};
    if (!enterFilePool(pool, &use)) return -1;
    *output = xrtHttpBodyFileRangeFuture(use.submission.native, path, offset, length, config);
    return leaveFilePool(&use) && *output ? 0 : -1;
}

int xl6HttpFileReplyOpen(xvalue* pool, uint16 status, xstrview type, const char* path, xfuture** output)
{
    FilePoolAccess use = {0};
    if (!enterFilePool(pool, &use)) return -1;
    *output = xrtHttpReplyFileFuture(use.submission.native, status, type, path);
    return leaveFilePool(&use) && *output ? 0 : -1;
}

int xl6HttpFileReplyRange(xvalue* pool, uint16 status, xstrview type, const char* path,
    uint64 offset, uint64 length, xfuture** output)
{
    FilePoolAccess use = {0};
    if (!enterFilePool(pool, &use)) return -1;
    *output = xrtHttpReplyFileRangeFuture(use.submission.native, status, type, path, offset, length);
    return leaveFilePool(&use) && *output ? 0 : -1;
}

bool xl6HttpSendFile(xhttpconn* connection, xvalue* pool, uint16 status, xstrview type, const char* path)
{
    FilePoolAccess use = {0};
    if (!enterFilePool(pool, &use)) return false;
    bool ok = xrtHttpConnFile(connection, use.submission.native, status, type, path);
    return leaveFilePool(&use) && ok;
}

bool xl6HttpSendFileRange(xhttpconn* connection, xvalue* pool, uint16 status, xstrview type,
    const char* path, uint64 offset, uint64 length)
{
    FilePoolAccess use = {0};
    if (!enterFilePool(pool, &use)) return false;
    bool ok = xrtHttpConnFileRange(connection, use.submission.native, status, type, path, offset, length);
    return leaveFilePool(&use) && ok;
}
