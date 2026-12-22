#ifndef XLANG_XHTTP_FORM_DATA_H
#define XLANG_XHTTP_FORM_DATA_H

#include "xlang_xhttp_body.h"
#include "xlang_xhttp_multipart.h"

extern const XL6_ForeignViewDescriptorV1 xl6XhttpFormDataPolicy;

static inline int xl6XhttpServerRequestFormData(const xhttpserverrequest* request, const xformdataconfig* config,
    const xmultipartlimits* limits, void* diagnostic, size_t capacity, xformdata** output)
{
    *output = NULL;
    if (!xl6XhttpMultipartDiagnosticValid(diagnostic, capacity)) return -1;
    *output = xrtHttpServerRequestFormData(request, config, limits, diagnostic);
    return *output ? 0 : -1;
}

static inline int xl6XhttpFormDataOpen(const xformdataconfig* config, xformdata** output)
{
    *output = xrtFormDataCreate(config);
    return *output ? 0 : -1;
}

static inline int xl6XhttpFormDataClone(const xformdata* form, xformdata** output)
{
    *output = xrtFormDataClone(form);
    return *output ? 0 : -1;
}

static inline void xl6XhttpFormDataPartViews(const xformdatapart* part, uint64* length, uint32* flags,
    xbytesview* name, xbytesview* filename, xbytesview* contentType, xhttpbody** body)
{
    *length = part->Length;
    *flags = part->Flags;
    *name = xl6XhttpAuthOptionalBytes(part->Name);
    *filename = xl6XhttpAuthOptionalBytes(part->Filename);
    *contentType = xl6XhttpAuthOptionalBytes(part->ContentType);
    *body = part->Body;
}

static inline int xl6XhttpFormDataPartAt(const xformdata* form, size_t index, uint64* length, uint32* flags,
    xbytesview* name, xbytesview* filename, xbytesview* contentType, xhttpbody** body)
{
    xformdatapart part;
    if (!xrtFormDataAt(form, index, &part)) return -1;
    xl6XhttpFormDataPartViews(&part, length, flags, name, filename, contentType, body);
    return 0;
}

static inline void xl6XhttpFormDataPartGet(const xformdata* form, xbytesview key, bool* found,
    uint64* length, uint32* flags, xbytesview* name, xbytesview* filename, xbytesview* contentType, xhttpbody** body)
{
    xformdatapart part = {0};
    *found = xrtFormDataGet(form, xl6XhttpBytesAsTextView(key), &part);
    xl6XhttpFormDataPartViews(&part, length, flags, name, filename, contentType, body);
}

/* Only return scalars. The borrowed body and views stay inside this call. */
static inline int xl6XhttpFormDataFindTextInfo(const xformdata* form, xstrview key, size_t start,
    int* status, size_t* next, uint64* length, uint32* flags)
{
    xformdatapart part;
    *next = start;
    *status = xrtFormDataFind(form, key, next, &part);
    if (*status == XHTTP_NEXT_ERROR) return -1;
    *length = part.Length;
    *flags = part.Flags;
    return 0;
}

static inline int xl6XhttpFormDataFindInfo(const xformdata* form, xbytesview key, size_t start,
    int* status, size_t* next, uint64* length, uint32* flags)
{
    return xl6XhttpFormDataFindTextInfo(form, xl6XhttpBytesAsTextView(key), start, status, next, length, flags);
}

static inline int xl6XhttpFormDataPartFind(const xformdata* form, xbytesview key, size_t start, int* status,
    size_t* next, uint64* length, uint32* flags, xbytesview* name, xbytesview* filename, xbytesview* contentType,
    xhttpbody** body)
{
    xformdatapart part = {0};
    *next = start;
    *status = xrtFormDataFind(form, xl6XhttpBytesAsTextView(key), next, &part);
    if (*status == XHTTP_NEXT_ERROR) return -1;
    xl6XhttpFormDataPartViews(&part, length, flags, name, filename, contentType, body);
    return 0;
}

static inline bool xl6XhttpFormDataAppendText(xformdata* form, xbytesview name, xbytesview value)
{
    return xrtFormDataAppendText(form, xl6XhttpBytesAsTextView(name), xl6XhttpBytesAsTextView(value));
}

static inline bool xl6XhttpFormDataSetText(xformdata* form, xbytesview name, xbytesview value)
{
    return xrtFormDataSetText(form, xl6XhttpBytesAsTextView(name), xl6XhttpBytesAsTextView(value));
}

static inline size_t xl6XhttpFormDataRemove(xformdata* form, xbytesview name)
{
    return xrtFormDataRemove(form, xl6XhttpBytesAsTextView(name));
}

static inline size_t xl6XhttpFormDataCountName(const xformdata* form, xbytesview name)
{
    return xrtFormDataCountName(form, xl6XhttpBytesAsTextView(name));
}

static inline bool xl6XhttpFormDataHas(const xformdata* form, xbytesview name)
{
    return xrtFormDataHas(form, xl6XhttpBytesAsTextView(name));
}

static inline bool xl6XhttpFormDataAppendBody(xformdata* form, xbytesview name,
    xhttpbody* data, xbytesview contentType)
{
    return xrtFormDataAppendBody(form, xl6XhttpBytesAsTextView(name), data,
        NULL, xl6XhttpBytesAsTextView(contentType));
}

static inline bool xl6XhttpFormDataAppendFileBody(xformdata* form, xbytesview name,
    xhttpbody* data, xbytesview filename, xbytesview contentType)
{
    const xstrview saved = xl6XhttpBytesAsTextView(filename);
    return xrtFormDataAppendBody(form, xl6XhttpBytesAsTextView(name), data,
        &saved, xl6XhttpBytesAsTextView(contentType));
}

static inline bool xl6XhttpFormDataAppendBytes(xformdata* form, xbytesview name,
    xbytesview data, xbytesview contentType)
{
    return xrtFormDataAppendBytes(form, xl6XhttpBytesAsTextView(name), data,
        NULL, xl6XhttpBytesAsTextView(contentType));
}

static inline bool xl6XhttpFormDataAppendFileBytes(xformdata* form, xbytesview name,
    xbytesview data, xbytesview filename, xbytesview contentType)
{
    const xstrview saved = xl6XhttpBytesAsTextView(filename);
    return xrtFormDataAppendBytes(form, xl6XhttpBytesAsTextView(name), data,
        &saved, xl6XhttpBytesAsTextView(contentType));
}

static inline bool xl6XhttpFormDataSetBody(xformdata* form, xbytesview name,
    xhttpbody* data, xbytesview contentType)
{
    return xrtFormDataSetBody(form, xl6XhttpBytesAsTextView(name), data,
        NULL, xl6XhttpBytesAsTextView(contentType));
}

static inline bool xl6XhttpFormDataSetFileBody(xformdata* form, xbytesview name,
    xhttpbody* data, xbytesview filename, xbytesview contentType)
{
    const xstrview saved = xl6XhttpBytesAsTextView(filename);
    return xrtFormDataSetBody(form, xl6XhttpBytesAsTextView(name), data,
        &saved, xl6XhttpBytesAsTextView(contentType));
}

static inline bool xl6XhttpFormDataSetBytes(xformdata* form, xbytesview name,
    xbytesview data, xbytesview contentType)
{
    return xrtFormDataSetBytes(form, xl6XhttpBytesAsTextView(name), data,
        NULL, xl6XhttpBytesAsTextView(contentType));
}

static inline bool xl6XhttpFormDataSetFileBytes(xformdata* form, xbytesview name,
    xbytesview data, xbytesview filename, xbytesview contentType)
{
    const xstrview saved = xl6XhttpBytesAsTextView(filename);
    return xrtFormDataSetBytes(form, xl6XhttpBytesAsTextView(name), data,
        &saved, xl6XhttpBytesAsTextView(contentType));
}
static inline int xl6XhttpFormDataRetainBody(xhttpbody* body)
{
    return xrtHttpBodyRef(body) ? 0 : -1;
}

static inline int xl6XhttpFormDataBody(const xformdata* form, const xmultipartboundary* boundary, xhttpbody** output)
{
    *output = xrtFormDataBody(form, boundary);
    return *output ? 0 : -1;
}

static inline int xl6XhttpFormDataBodyRandom(const xformdata* form, void* boundary, size_t capacity, xhttpbody** output)
{
    *output = NULL;
    if (!boundary || capacity < sizeof(xmultipartboundary)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    *output = xrtFormDataBodyRandom(form, boundary);
    return *output ? 0 : -1;
}

static inline int xl6XhttpFormDataParse(xbytesview body, const xmultipartboundary* boundary,
    const xformdataconfig* config, const xmultipartlimits* limits, void* diagnostic, size_t capacity, xformdata** output)
{
    *output = NULL;
    if (!xl6XhttpMultipartDiagnosticValid(diagnostic, capacity)) return -1;
    *output = xrtFormDataParse(body, boundary, config, limits, diagnostic);
    return *output ? 0 : -1;
}

static inline int xl6XhttpFormDataParseContentType(xbytesview contentType, xbytesview body,
    const xformdataconfig* config, const xmultipartlimits* limits, void* diagnostic, size_t capacity, xformdata** output)
{
    *output = NULL;
    if (!xl6XhttpMultipartDiagnosticValid(diagnostic, capacity)) return -1;
    *output = xrtFormDataParseContentType(xl6XhttpBytesAsTextView(contentType), body, config, limits, diagnostic);
    return *output ? 0 : -1;
}

static inline int xl6XhttpRequestSetFormDataRandom(xhttprequest* request, const xformdata* form, xmultipartboundary* boundary)
{
    return xrtHttpRequestSetFormDataRandom(request, form, boundary);
}

#endif
