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
static bool openSource(xtaskpool* pool, xroot root, const char* path, XL6HttpFileSource* source)
{
    xfileoptions options;
    xrtFileOptionsInit(&options);
    options.Flags = XFILE_READ;
    xfile file = root ? xrtRootFileOpen(root, path, &options) : xrtFileOpen(path, &options);
    if (!file) return false;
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
    source->size = info.Size;
    source->file = xrtAsyncFileAdopt(pool, file);
    if (source->file) return true;
fail: {
        xerror* cause = xrtTakeError();
        xrtClose(file);
        if (cause) xrtSetErrorTake(cause);
        return false;
    }
}

/* An unsuccessful handoff keeps the original error while giving back
 * the file and its task-pool finalizer credit. */
static void discardSource(XL6HttpFileSource* source)
{
    if (!source->file) return;
    xerror* cause = xrtTakeError();
    xrtFutureDestroy(xrtAsyncFileClose(source->file));
    source->file = NULL;
    xrtClearError();
    if (cause) xrtSetErrorTake(cause);
}

static bool prepareSource(xvalue* pool, xvalue* directory, const char* path, XL6HttpFileSource* source)
{
    XL6_NativeHandleAccessV1 access = {0};
    xroot root = NULL;
    if (directory) {
        xvalue* handle = xrtValueObjectGet(directory, XRT_STR_LITERAL("handle"));
        if (!xl6NativeHandleAccessBeginV1(handle, xl6FsRootHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return false;
        root = ((const xlir_fs_root*)access.raw)->root;
        if (!root) {
            xl6NativeHandleAccessEndV1(&access);
            xrtSetErrorKind(XERR_STATE);
            return false;
        }
    }
    FilePoolAccess use = {0};
    bool ok = enterFilePool(pool, &use);
    if (ok) {
        ok = openSource(use.submission.native, root, path, source);
        if (!leaveFilePool(&use)) ok = false;
    }
    if (directory && !xl6NativeHandleAccessEndV1(&access)) ok = false;
    if (!ok) discardSource(source);
    return ok;
}

static int ownedSource(xvalue* pool, xvalue* directory, const char* path, XL6HttpFileSource** output)
{
    XL6HttpFileSource* source = xrtCalloc(1, sizeof(*source));
    if (!source) return -1;
    if (!prepareSource(pool, directory, path, source)) {
        xrtFree(source);
        return -1;
    }
    *output = source;
    return 0;
}

int xl6HttpSourceOpen(xvalue* pool, const char* path, XL6HttpFileSource** output)
{
    return ownedSource(pool, NULL, path, output);
}

static bool hasDirectory(xvalue* directory)
{
    if (directory) return true;
    xrtSetErrorKind(XERR_ARGUMENT);
    return false;
}

int xl6HttpSourceOpenIn(xvalue* pool, xvalue* directory, const char* path, XL6HttpFileSource** output)
{
    if (!hasDirectory(directory)) return -1;
    return ownedSource(pool, directory, path, output);
}

/* Keep the temporary owner on the stack when the caller only wants the
 * final body. The same range checks and failure rules apply to both APIs. */
static int openBody(xvalue* pool, xvalue* directory, const char* path, bool all,
    uint64 offset, uint64 length, xhttpbody** output)
{
    XL6HttpFileSource source = {0};
    if (!hasDirectory(directory) || !prepareSource(pool, directory, path, &source)) return -1;
    int result = xl6HttpAdoptBody(&source, offset, all ? source.size : length, NULL, output);
    if (result) discardSource(&source);
    return result;
}

int xl6HttpOpenBody(xvalue* pool, xvalue* directory, const char* path, xhttpbody** output)
{
    return openBody(pool, directory, path, true, 0, 0, output);
}

int xl6HttpOpenBodyRange(xvalue* pool, xvalue* directory, const char* path,
    uint64 offset, uint64 length, xhttpbody** output)
{
    return openBody(pool, directory, path, false, offset, length, output);
}

int xl6HttpOpenMultipart(xvalue* pool, xvalue* directory, const char* path, const void* data,
    size_t bytes, size_t count, xstrview type, xstrview boundary, xhttpbody** output)
{
    if (!hasDirectory(directory) || !xl6HttpValidRanges(bytes, count)) return -1;
    XL6HttpFileSource source = {0};
    if (!prepareSource(pool, directory, path, &source)) return -1;
    int result = xl6HttpAdoptMultipart(&source, data, bytes, count, type, boundary, output);
    if (result) discardSource(&source);
    return result;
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
    discardSource(source);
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
