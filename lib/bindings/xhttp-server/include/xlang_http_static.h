#ifndef XLANG_HTTP_STATIC_H
#define XLANG_HTTP_STATIC_H

#include "xlang_xhttp_server_runtime.h"
#include "xlang_xhttp_validators.h"

extern const XL6_ForeignViewDescriptorV1 xl6StaticPathPolicy;

static inline void xl6StaticPathDefaults(xstrview* mount, uint32* flags)
{
    xhttpstaticpathconfig config;
    xrtHttpStaticPathConfigInit(&config);
    *mount = config.Mount;
    *flags = config.Flags;
}

static inline int xl6StaticPathMeasure(xstrview raw, xstrview mount, uint32 flags, size_t* size, bool* slash)
{
    const xhttpstaticpathconfig config = {mount, flags};
    return xrtHttpStaticPathWrite(raw, &config, NULL, 0, size, slash);
}

static inline int xl6StaticPathWrite(xstrview raw, void* output, size_t capacity, xstrview mount,
    uint32 flags, size_t* size, bool* slash)
{
    const xhttpstaticpathconfig config = {mount, flags};
    xhttpstaticpathstatus status = xrtHttpStaticPathWrite(raw, &config, output, capacity, size, slash);
    /* An empty Buffer can have NULL data. Only measure() requests a length query. */
    if (!output && status == XHTTP_STATIC_PATH_MATCH) {
        xrtSetErrorKind(XERR_RANGE);
        return XHTTP_STATIC_PATH_ERROR;
    }
    return status;
}

/* Only turn a verified capacity failure into a retry. XRT publishes the
 * path length before this failure, excluding its trailing NUL. */
static inline int xl6StaticPathTryWrite(xstrview raw, void* output, size_t capacity, xstrview mount,
    uint32 flags, size_t* size, bool* slash, bool* written)
{
    const xhttpstaticpathconfig config = {mount, flags};
    *size = SIZE_MAX;
    *written = false;
    xhttpstaticpathstatus status = xrtHttpStaticPathWrite(raw, &config, output, capacity, size, slash);
    if (status == XHTTP_STATIC_PATH_ERROR && *size != SIZE_MAX && *size >= capacity &&
        xrtErrorKind(xrtGetError()) == XERR_RANGE) {
        xrtClearError();
        return XHTTP_STATIC_PATH_MATCH;
    }
    *written = status == XHTTP_STATIC_PATH_MATCH && output != NULL;
    return status;
}

static inline int xl6StaticPathOpen(xhttpstaticpath** result)
{
    *result = xrtMalloc(sizeof(**result));
    if (!*result) return -1;
    xrtHttpStaticPathInit(*result);
    return 0;
}

static inline void xl6StaticPathDrop(xhttpstaticpath* path)
{
    xrtHttpStaticPathFree(path);
    xrtFree(path);
}

static inline bool xl6StaticPathMap(xhttpstaticpath* path, xstrview raw, xstrview mount, uint32 flags)
{
    const xhttpstaticpathconfig config = {mount, flags};
    return xrtHttpStaticPathMap(raw, &config, path);
}

static inline xbytesview xl6StaticPathValue(const xhttpstaticpath* path)
{
    return (xbytesview){(const uint8*)path->Path, path->Size};
}

static inline int xl6StaticPlanBuild(xstrview method, const xhttpheaders* headers,
    const XL6XhttpRepresentationFacts* facts, uint64 length, void* ranges, size_t bytes,
    const xhttpstaticplanconfig* config, xbytesview opaque, bool weak, xhttpstaticplan* plan)
{
    const xhttprepresentation current = xl6XhttpRepresentationInput(facts, opaque, weak);
    return xrtHttpStaticPlanBuild(method, xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers),
        &current, length, ranges, bytes / sizeof(xhttpbyterange), config, plan);
}

static inline void xl6StaticResponseDefaults(xstrview* type, xstrview* cache, xstrview* boundary)
{
    xhttpstaticresponseconfig config;
    xrtHttpStaticResponseConfigInit(&config);
    *type = config.ContentType;
    *cache = config.CacheControl;
    *boundary = config.Boundary;
}

typedef void (*XL6StaticVisitor)(const xhttpstaticresponse*, void*);

/* The upstream response routine trusts RangeCount. Check the backing span even for a size query. */
static inline int xl6StaticResponseBuild(const xhttpstaticplan* plan, const void* ranges, size_t bytes,
    const XL6XhttpRepresentationFacts* facts, void* workspace, size_t capacity,
    XL6StaticVisitor visit, void* user, xbytesview opaque, bool weak, xstrview type,
    xstrview cache, xstrview boundary, size_t* used)
{
    if (plan->RangeCount > bytes / sizeof(xhttpbyterange)) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    const xhttprepresentation current = xl6XhttpRepresentationInput(facts, opaque, weak);
    const xhttpstaticresponseconfig config = {type, cache, boundary};
    xhttpstaticresponse response;
    if (!xrtHttpStaticResponseBuild(plan, ranges, &current, &config, workspace, capacity,
                                    used, visit ? &response : NULL)) return 0;
    if (visit) visit(&response, user);
    return 1;
}

static inline void xl6StaticResponseTryBuild(const xhttpstaticplan* plan, const void* ranges, size_t bytes,
    const XL6XhttpRepresentationFacts* facts, void* workspace, size_t capacity,
    XL6StaticVisitor visit, void* user, xbytesview opaque, bool weak, xstrview type,
    xstrview cache, xstrview boundary, bool* built, size_t* used)
{
    /* A range-array error does not set used. Never swallow that error or
     * a visitor failure, even if the visitor itself reports XERR_RANGE. */
    *used = 0;
    *built = xl6StaticResponseBuild(plan, ranges, bytes, facts, workspace, capacity,
            visit, user, opaque, weak, type, cache, boundary, used) != 0;
    if (!*built && *used > capacity && xrtErrorKind(xrtGetError()) == XERR_RANGE) xrtClearError();
}

static inline int xl6StaticResponseMeasure(const xhttpstaticplan* plan, const void* ranges, size_t bytes,
    const XL6XhttpRepresentationFacts* facts, xbytesview opaque, bool weak, xstrview type,
    xstrview cache, xstrview boundary, size_t* used)
{
    return xl6StaticResponseBuild(plan, ranges, bytes, facts, NULL, 0, NULL, NULL,
        opaque, weak, type, cache, boundary, used);
}

static inline xbytesview xl6StaticResponseType(const xhttpstaticresponse* response)
{
    return (xbytesview){(const uint8*)response->ContentType.Data, response->ContentType.Size};
}

static inline xbytesview xl6StaticResponseBoundary(const xhttpstaticresponse* response)
{
    return (xbytesview){(const uint8*)response->Boundary.Data, response->Boundary.Size};
}

static inline int xl6StaticResponseField(const xhttpstaticresponse* response, size_t index,
    xbytesview* name, xbytesview* value)
{
    if (index >= response->FieldCount) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    *name = xl6XhttpPresentBytes(response->Fields[index].Name);
    *value = xl6XhttpPresentBytes(response->Fields[index].Value);
    return 1;
}

static inline int xl6StaticReply(const xhttpstaticresponse* response, xhttpbody* body, xhttpreply** output)
{
    *output = xrtHttpReplyFromStatic(response, body);
    return *output ? 0 : -1;
}

#endif
