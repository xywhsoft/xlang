#ifndef XLANG_HTTP_FILES_H
#define XLANG_HTTP_FILES_H

#include "xlang_http_service.h"
#include "xlang_xhttp_validators.h"

extern const XL6_ForeignViewDescriptorV1 xl6HttpStaticFilePolicy;
bool xl6HttpSubmitStatic(xvalue*, xroot, const char*, const xhttpserverrequest*,
    const xhttpstaticserveconfig*, xfuture**);
int xl6HttpStaticFileOpen(xvalue*, xvalue*, const char*, xhttpstaticfile**);

static inline int xl6HttpStaticFileRetain(xhttpstaticfile* file, xhttpstaticfile** output)
{
    *output = xrtHttpStaticFileRef(file);
    return *output ? 0 : -1;
}

static inline int xl6HttpStaticFileInfo(const xhttpstaticfile* file, xfileinfo* info)
{
    const xfileinfo* metadata = xrtHttpStaticFileInfo(file);
    if (!metadata) return -1;
    *info = *metadata;
    return 0;
}

static inline int xl6HttpStaticFileRepresentation(const xhttpstaticfile* file,
    XL6XhttpRepresentationFacts* facts, xbytesview* tag, bool* weak)
{
    const xhttprepresentation* current = xrtHttpStaticFileRepresentation(file);
    if (!current) return -1;
    *facts = (XL6XhttpRepresentationFacts){current->Exists, current->HasETag, current->HasLastModified,
        current->LastModifiedStrong, current->LastModified};
    *tag = xl6XhttpPresentBytes(current->ETag.Opaque);
    *weak = current->ETag.Weak;
    return 0;
}

static inline int xl6HttpStaticFileTakeBody(xhttpstaticfile* file, uint64 offset, uint64 length, xhttpbody** output)
{
    *output = xrtHttpStaticFileTakeBody(file, offset, length);
    return *output ? 0 : -1;
}

static inline int xl6HttpStaticFileTakeBodyAll(xhttpstaticfile* file, xhttpbody** output)
{
    *output = xrtHttpStaticFileTakeBodyAll(file);
    return *output ? 0 : -1;
}

static inline bool xl6HttpValidRanges(size_t size, size_t count)
{
    if (count && count <= size / sizeof(xhttpbyterange)) return true;
    xrtSetErrorKind(XERR_RANGE);
    return false;
}

static inline int xl6HttpStaticFileTakeMultipartBody(xhttpstaticfile* file, const void* data, size_t bytes,
    size_t count, xstrview type, xstrview boundary, xhttpbody** output)
{
    if (!xl6HttpValidRanges(bytes, count)) return -1;
    *output = xrtHttpStaticFileTakeMultipartBody(file, data, count, type, boundary);
    return *output ? 0 : -1;
}

typedef struct XL6HttpFileSource {
    xasyncfile* file;
    uint64 size;
} XL6HttpFileSource;

extern const XL6_ForeignViewDescriptorV1 xl6HttpFileSourcePolicy;
void xl6HttpDropFileSource(XL6HttpFileSource*);
int xl6HttpSourceOpen(xvalue*, const char*, XL6HttpFileSource**);
int xl6HttpSourceOpenIn(xvalue*, xvalue*, const char*, XL6HttpFileSource**);
int xl6HttpOpenBody(xvalue*, xvalue*, const char*, xhttpbody**);
int xl6HttpOpenBodyRange(xvalue*, xvalue*, const char*, uint64, uint64, xhttpbody**);
int xl6HttpOpenMultipart(xvalue*, xvalue*, const char*, const void*, size_t, size_t,
    xstrview, xstrview, xhttpbody**);
int xl6HttpTakeFile(xhttpstaticfile*, XL6HttpFileSource**);

static inline int xl6HttpAdoptBody(XL6HttpFileSource* source, uint64 offset, uint64 length,
    const xhttpbodyfileconfig* config, xhttpbody** output)
{
    if (!source->file) {
        xrtSetErrorKind(XERR_STATE);
        return -1;
    }
    if (offset > source->size || length > source->size - offset) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    *output = xrtHttpBodyFileAdopt(source->file, offset, length, config);
    if (!*output) return -1;
    source->file = NULL;
    return 0;
}

static inline int xl6HttpAdoptAll(XL6HttpFileSource* source, xhttpbody** output)
{
    return xl6HttpAdoptBody(source, 0, source->size, NULL, output);
}

static inline int xl6HttpAdoptRange(XL6HttpFileSource* source, uint64 offset, uint64 length, xhttpbody** output)
{
    return xl6HttpAdoptBody(source, offset, length, NULL, output);
}

static inline int xl6HttpAdoptMultipart(XL6HttpFileSource* source, const void* data, size_t bytes,
    size_t count, xstrview type, xstrview boundary, xhttpbody** output)
{
    if (!source->file) {
        xrtSetErrorKind(XERR_STATE);
        return -1;
    }
    if (!xl6HttpValidRanges(bytes, count)) return -1;
    *output = xrtHttpStaticMultipartBodyAdopt(source->file, data, count, source->size, type, boundary);
    if (!*output) return -1;
    source->file = NULL;
    return 0;
}

static inline void xl6HttpStaticReplyDefaults(xhttpstaticplanconfig* plan,
    xstrview* type, xstrview* cache, xstrview* boundary)
{
    xhttpstaticreplyconfig config;
    xrtHttpStaticReplyConfigInit(&config);
    *plan = config.Plan;
    *type = config.ContentType;
    *cache = config.CacheControl;
    *boundary = config.Boundary;
}

static inline int xl6HttpStaticFileReply(xhttpstaticfile* file, const xhttpserverrequest* request,
    xstrview path, const xhttpstaticplanconfig* plan, xstrview type, xstrview cache, xstrview boundary,
    xhttpreply** output)
{
    const xhttpstaticreplyconfig config = {*plan, type, cache, boundary};
    *output = xrtHttpReplyStatic(request, file, path, &config);
    return *output ? 0 : -1;
}

#define xl6HttpStaticFileOwnedReply xl6HttpStaticFileReply

int xl6HttpFileBodyOpen(xvalue*, const char*, const xhttpbodyfileconfig*, xfuture**);
int xl6HttpFileBodyRange(xvalue*, const char*, uint64, uint64, const xhttpbodyfileconfig*, xfuture**);
int xl6HttpFileReplyOpen(xvalue*, uint16, xstrview, const char*, xfuture**);
int xl6HttpFileReplyRange(xvalue*, uint16, xstrview, const char*, uint64, uint64, xfuture**);
bool xl6HttpSendFile(xhttpconn*, xvalue*, uint16, xstrview, const char*);
bool xl6HttpSendFileRange(xhttpconn*, xvalue*, uint16, xstrview, const char*, uint64, uint64);

static inline const void* xl6HttpFileResult(const xfuture* future)
{
    xfutureresult result = {0};
    if (!xrtFutureResult(future, &result)) return NULL;
    if (result.State == XFUTURE_RESOLVED && result.Value) return result.Value;
    if (result.Error) xrtSetError(result.Error);
    else xrtSetErrorKind(result.State == XFUTURE_CANCELLED ? XERR_CANCELLED : XERR_STATE);
    return NULL;
}

static inline int xl6HttpFileBodyResult(const xfuture* future, xhttpbody** output)
{
    xhttpbody* body = (xhttpbody*)xl6HttpFileResult(future);
    if (!body) return -1;
    *output = xrtHttpBodyRef(body);
    return *output ? 0 : -1;
}

/* Read the immutable response status without cloning a reply or its body. */
static inline int xl6HttpFileReplyStatus(const xfuture* future, uint16* output)
{
    const xhttpreply* reply = xl6HttpFileResult(future);
    if (!reply) return -1;
    *output = xrtHttpReplyStatus(reply);
    return 0;
}

static inline int xl6HttpFileReplyResult(const xfuture* future, xhttpreply** output)
{
    const xhttpreply* reply = xl6HttpFileResult(future);
    if (!reply) return -1;
    *output = xrtHttpReplyClone(reply);
    return *output ? 0 : -1;
}

extern const XL6_ForeignViewDescriptorV1 xl6HttpFileBodyPolicy;
#define xl6HttpFileBodyDrop xrtFutureDestroy
#define xl6HttpFileBodyState xl6HttpServiceWaitState
#define xl6HttpFileBodyWait xrtFutureWaitFor
#define xl6HttpFileBodyCancel xrtFutureCancel
#define xl6HttpFileBodyError xl6HttpServiceRaiseFutureError

extern const XL6_ForeignViewDescriptorV1 xl6HttpFileReplyPolicy;
#define xl6HttpFileReplyDrop xrtFutureDestroy
#define xl6HttpFileReplyState xl6HttpServiceWaitState
#define xl6HttpFileReplyWait xrtFutureWaitFor
#define xl6HttpFileReplyCancel xrtFutureCancel
#define xl6HttpFileReplyError xl6HttpServiceRaiseFutureError

#endif
