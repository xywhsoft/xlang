#ifndef XLANG_XWORK_OUTPUT_H
#define XLANG_XWORK_OUTPUT_H

#include "xlang_xwork_data.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_fs_resource.h>

extern const XL6_ForeignViewDescriptorV1 xl6WorkToolOutputPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkFileScopePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkArtifactStorePolicy;

#define xl6WorkSetEmptyContent xworkToolOutputSet
#define xl6WorkResetToolOutput xworkToolOutputUnit

#ifdef _WIN32
/* The Windows source and static providers can resolve snprintf to the
 * pre-C99 CRT. Enforce the same bounded MIME result as C99 snprintf. */
static inline bool xl6WorkToolSetImage(xwork_tool_output* output, const uint8_t* data, size_t size, const char* mime)
{
    bool ok = xworkToolOutputSetImage(output, data, size, mime);
    if (ok) output->sImageMime[sizeof(output->sImageMime) - 1] = 0;
    return ok;
}
#else
#define xl6WorkToolSetImage xworkToolOutputSetImage
#endif

static inline void xl6WorkToolImage(const xwork_tool_output* output, xbytesview* bytes)
{
    *bytes = (xbytesview){output->iImageSize ? output->pImageBytes : (const uint8_t*)"", output->iImageSize};
}

static inline size_t xl6WorkMimeSize(const xwork_tool_output* output)
{
    size_t n = 0;
    while (n < sizeof(output->sImageMime) && output->sImageMime[n]) ++n;
    return n;
}

static inline void xl6WorkToolMime(const xwork_tool_output* output, xstrview* text)
{
    *text = (xstrview){output->sImageMime, xl6WorkMimeSize(output)};
}

static inline void xl6WorkToolMimeBytes(const xwork_tool_output* output, xbytesview* data)
{
    *data = (xbytesview){(const uint8_t*)output->sImageMime, xl6WorkMimeSize(output)};
}

static inline int xl6WorkFileScope(bool external, xwork_file_scope** output)
{
    *output = xworkFileScopeCreate(external);
    return 0;
}

static inline int xl6WorkHoldScope(xwork_file_scope* scope, xwork_file_scope** output)
{
    *output = xworkFileScopeRef(scope);
    return 0;
}

static inline int xl6WorkHoldStore(xwork_artifact_store* store, xwork_artifact_store** output)
{
    *output = xworkArtifactStoreRef(store);
    return 0;
}

/* The standard FileRoot owns this handle. Its policy validates the
 * call-scoped borrow. XWORK clones the root before returning an owner. */
static inline bool xl6WorkRoot(xvalue* directory, XL6_NativeHandleAccessV1* access, xroot* root)
{
    xvalue* handle = xrtValueObjectGet(directory, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6FsRootHandlePolicyV1Get(),
                                     XL6_NATIVE_HANDLE_ACCESS_CALL_V1, access)) return false;
    const xlir_fs_root* value = (const xlir_fs_root*)access->raw;
    *root = value->root;
    if (*root) return true;
    (void)xl6NativeHandleAccessEndV1(access);
    xrtSetErrorKind(XERR_ARGUMENT);
    return false;
}

static inline int xl6WorkOpenStore(xvalue* directory, xwork_error* issue, xwork_artifact_store** output)
{
    XL6_NativeHandleAccessV1 access = {0};
    xroot root;
    if (!xl6WorkRoot(directory, &access, &root)) return 1;
    *output = xworkArtifactStoreCreate(root, issue);
    return xl6NativeHandleAccessEndV1(&access) ? 0 : 1;
}

typedef struct XL6WorkOutputFiles {
    const char* stdoutPath;
    const char* stderrPath;
} XL6WorkOutputFiles;

extern const XL6_ForeignViewDescriptorV1 xl6WorkProcessOptionsPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkProcessOutputPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkOutputSnapshotPolicy;

static inline void xl6WorkDropProcessOptions(xwork_process_output_options* config) { (void)config; }

/* Creating the store probes for the directory. A scan reads optional
 * completion files and accepts either uint or int JSON numbers. XRT keeps
 * the last failed probe even when the provider handled it. Preserve all
 * other errors, particularly OOM and I/O failures. */
static inline void xl6WorkScanResult(void)
{
    if (!xrtGetError()) return;
    switch (xrtErrorKind(xrtGetError())) {
    case XERR_NOT_FOUND:
    case XERR_TYPE:
    case XERR_EXISTS:
        xrtClearError();
        break;
    default: break;
    }
}

static inline bool xl6WorkProcessWrite(xwork_process_output* output, bool stderrStream, const void* data, size_t count)
{
    bool ok = xworkProcessOutputWrite(output, stderrStream, data, count);
    if (ok) xl6WorkScanResult();
    return ok;
}

/* Keep the no-root overload independent of FileRoot. A standalone
 * program that uses only memory or explicit paths has no root policy. */
static inline int xl6WorkProcessOpenDefault(xwork_process_output_options* options, xwork_error* issue,
                                            const XL6WorkOutputFiles* files, xwork_process_output** output)
{
    options->StdoutPath = files->stdoutPath;
    options->StderrPath = files->stderrPath;
    *output = xworkProcessOutputCreate(options, issue);
    options->StdoutPath = options->StderrPath = NULL;
    return 0;
}

static inline int xl6WorkProcessOpen(xwork_process_output_options* options, xwork_error* issue,
                                     xvalue* directory, const XL6WorkOutputFiles* files, xwork_process_output** output)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6WorkRoot(directory, &access, &options->Directory)) return 1;
    xl6WorkProcessOpenDefault(options, issue, files, output);
    options->Directory = NULL;
    if (*output) xl6WorkScanResult();
    return xl6NativeHandleAccessEndV1(&access) ? 0 : 1;
}

static inline bool xl6WorkProcessCollect(xvalue* directory, uint64_t maxBytes, uint64_t maxAgeSeconds)
{
    XL6_NativeHandleAccessV1 access = {0};
    xroot root;
    if (!xl6WorkRoot(directory, &access, &root)) return false;
    bool ok = xworkProcessOutputCollect(root, maxBytes, maxAgeSeconds);
    /* An active reservation can legitimately keep total above quota. */
    xl6WorkScanResult();
    return xl6NativeHandleAccessEndV1(&access) && ok;
}

static inline int xl6WorkProcessSnapshot(xwork_process_output* output, bool includeText, xvalue** result)
{
    *result = xworkProcessOutputSnapshot(output, includeText);
    return 0;
}

static inline int xl6WorkProcessPreview(xwork_process_output* output, bool preferStderr, xvalue** result)
{
    *result = xworkProcessOutputPreview(output, preferStderr);
    return 0;
}

/* Read the immutable provider result directly. Only requested text is
 * copied into xlang. A missing optional preview has a null string view. */
#define XL6_WORK_SNAPSHOT_UINT(Name, Parent, Key) \
    static inline uint64_t xl6WorkProcess##Name(const xvalue* root) \
    { \
        uint64 number = 0; \
        (void)xrtValueGetUInt(xrtValueObjectGet(Parent, XRT_STR_LITERAL(Key)), &number); \
        return number; \
    }
#define XL6_WORK_SNAPSHOT_BOOL(Name, Parent, Key) \
    static inline bool xl6WorkProcess##Name(const xvalue* root) \
    { \
        bool flag = false; \
        (void)xrtValueGetBool(xrtValueObjectGet(Parent, XRT_STR_LITERAL(Key)), &flag); \
        return flag; \
    }
#define XL6_WORK_SNAPSHOT_TEXT(Name, Parent, Key) \
    static inline void xl6WorkProcess##Name(const xvalue* root, xstrview* text) \
    { \
        const xvalue* item = xrtValueObjectGet(Parent, XRT_STR_LITERAL(Key)); \
        *text = (xstrview){0}; \
        if (item) (void)xrtValueGetString(item, text); \
    }
#define XL6_WORK_STREAM(Name) xrtValueObjectGet(root, XRT_STR_LITERAL(Name))
XL6_WORK_SNAPSHOT_BOOL(Complete, root, "output_complete")
XL6_WORK_SNAPSHOT_BOOL(StderrMerged, root, "stderr_merged")
XL6_WORK_SNAPSHOT_TEXT(OutputError, root, "output_error")
XL6_WORK_SNAPSHOT_UINT(SystemCode, root, "output_system_code")
XL6_WORK_SNAPSHOT_UINT(StdoutBytes, XL6_WORK_STREAM("stdout"), "bytes")
XL6_WORK_SNAPSHOT_UINT(StdoutSavedBytes, XL6_WORK_STREAM("stdout"), "saved_bytes")
XL6_WORK_SNAPSHOT_BOOL(StdoutComplete, XL6_WORK_STREAM("stdout"), "complete")
XL6_WORK_SNAPSHOT_BOOL(StdoutPreviewOmitted, XL6_WORK_STREAM("stdout"), "preview_omitted")
XL6_WORK_SNAPSHOT_TEXT(StdoutPath, XL6_WORK_STREAM("stdout"), "path")
XL6_WORK_SNAPSHOT_TEXT(StdoutNativePath, XL6_WORK_STREAM("stdout"), "native_path")
XL6_WORK_SNAPSHOT_TEXT(StdoutText, XL6_WORK_STREAM("stdout"), "text")
XL6_WORK_SNAPSHOT_UINT(StderrBytes, XL6_WORK_STREAM("stderr"), "bytes")
XL6_WORK_SNAPSHOT_UINT(StderrSavedBytes, XL6_WORK_STREAM("stderr"), "saved_bytes")
XL6_WORK_SNAPSHOT_BOOL(StderrComplete, XL6_WORK_STREAM("stderr"), "complete")
XL6_WORK_SNAPSHOT_BOOL(StderrPreviewOmitted, XL6_WORK_STREAM("stderr"), "preview_omitted")
XL6_WORK_SNAPSHOT_TEXT(StderrPath, XL6_WORK_STREAM("stderr"), "path")
XL6_WORK_SNAPSHOT_TEXT(StderrNativePath, XL6_WORK_STREAM("stderr"), "native_path")
XL6_WORK_SNAPSHOT_TEXT(StderrText, XL6_WORK_STREAM("stderr"), "text")
#undef XL6_WORK_STREAM
#undef XL6_WORK_SNAPSHOT_TEXT
#undef XL6_WORK_SNAPSHOT_BOOL
#undef XL6_WORK_SNAPSHOT_UINT

#endif
