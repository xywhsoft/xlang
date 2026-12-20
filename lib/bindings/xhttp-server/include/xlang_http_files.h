#ifndef XLANG_HTTP_FILES_H
#define XLANG_HTTP_FILES_H

#include "xlang_xhttp_server_runtime.h"
#include "xlang_xhttp_validators.h"

extern const XL6_ForeignViewDescriptorV1 xl6HttpStaticFilePolicy;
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
int xl6HttpTakeFile(xhttpstaticfile*, XL6HttpFileSource**);

static inline int xl6HttpAdoptBody(XL6HttpFileSource* source, uint64 offset, uint64 length,
    const xhttpbodyfileconfig* config, xhttpbody** output)
{
    if (offset > source->size || length > source->size - offset) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    *output = xrtHttpBodyFileAdopt(source->file, offset, length, config);
    if (!*output) return -1;
    source->file = NULL;
    return 0;
}

static inline int xl6HttpAdoptMultipart(XL6HttpFileSource* source, const void* data, size_t bytes,
    size_t count, xstrview type, xstrview boundary, xhttpbody** output)
{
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

#endif
