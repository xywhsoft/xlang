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
