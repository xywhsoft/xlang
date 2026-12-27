#ifndef XLANG_XHTTP_REQUEST_H
#define XLANG_XHTTP_REQUEST_H

#include "xlang_xhttp_form_data.h"

#include "xlang_xhttp_body.h"
#include "xlang_xhttp_headers.h"
#include "xlang_xhttp_url.h"

extern const XL6_ForeignViewDescriptorV1 xl6XhttpRequestPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpRequestFieldsPolicy;

typedef struct XL6XhttpRequestCall {
    xhttprequest* Request;
} XL6XhttpRequestCall;

typedef struct XL6XhttpRequestFieldWatch {
    const xhttpheaders* Fields;
} XL6XhttpRequestFieldWatch;

static inline int xl6XhttpRequestCreate(xstrview method, xstrview url, xhttprequest** output)
{
    *output = xrtHttpRequestCreate(method, url);
    return *output ? 0 : -1;
}

static inline int xl6XhttpRequestCreateWithHeaders(xstrview method, xstrview url,
    const xhttpheadersconfig* config, xhttprequest** output)
{
    *output = xrtHttpRequestCreateWithHeaders(method, url, config);
    return *output ? 0 : -1;
}

static inline int xl6XhttpRequestCreateFromUrl(xstrview method, const xurl* url, xhttprequest** output)
{
    return xl6XhttpRequestCreate(method, xl6XhttpUrlText(url), output);
}

static inline int xl6XhttpRequestClone(const xhttprequest* request, xhttprequest** output)
{
    *output = xrtHttpRequestClone(request);
    return *output ? 0 : -1;
}

static inline bool xl6XhttpRequestSetParsedUrl(xhttprequest* request, const xurl* url)
{
    return xrtHttpRequestSetUrl(request, xl6XhttpUrlText(url));
}

static inline int xl6XhttpRequestCopyUrl(const xhttprequest* request, xurl** output)
{
    return xl6XhttpParseUrl(xrtHttpRequestUrlText(request), output);
}

static inline int xl6XhttpRequestTarget(const xhttprequest* request, char** text, size_t* size)
{
    return xl6XhttpTargetText(xrtHttpRequestUrl(request), text, size);
}

static inline bool xl6XhttpRequestAddHeader(xhttprequest* request, xbytesview name, xbytesview value)
{
    return xrtHttpRequestAddHeader(request, xl6XhttpBytesAsTextView(name), xl6XhttpBytesAsTextView(value));
}

static inline bool xl6XhttpRequestSetHeader(xhttprequest* request, xbytesview name, xbytesview value)
{
    return xrtHttpRequestSetHeader(request, xl6XhttpBytesAsTextView(name), xl6XhttpBytesAsTextView(value));
}

static inline xbytesview xl6XhttpRequestHeaderValue(const xhttprequest* request, xstrview name)
{
    const xhttpfield* field = xrtHttpRequestHeader(request, name);
    return field ? xl6XhttpPresentBytes(field->Value) : (xbytesview){0};
}

static inline int xl6XhttpRequestFieldViews(const xhttpfield* field, xbytesview* name, xbytesview* value)
{
    *name = field ? xl6XhttpPresentBytes(field->Name) : (xbytesview){0};
    *value = field ? xl6XhttpPresentBytes(field->Value) : (xbytesview){0};
    return 0;
}

static inline int xl6XhttpRequestHeaderAt(const xhttprequest* request, size_t index, xbytesview* name, xbytesview* value)
{
    return xl6XhttpRequestFieldViews(xrtHttpRequestHeaderAt(request, index), name, value);
}

static inline int xl6XhttpRequestCopyHeaders(xhttprequest* request, xhttpheaders** output)
{
    return xl6XhttpCloneHeaders(xrtHttpRequestHeaders(request), output);
}

/* Commit the body and Content-Type together, without a transient body handle. */
static inline bool xl6XhttpRequestSetText(xhttprequest* request, xstrview text, xstrview contentType)
{
    return xrtHttpRequestSetBytes(request, (xbytesview){(cbytes)text.Data, text.Size}, contentType);
}

static inline bool xl6XhttpRequestSetPlainText(xhttprequest* request, xstrview text)
{
    static const char kind[] = "text/plain; charset=utf-8";
    return xl6XhttpRequestSetText(request, text, (xstrview){kind, sizeof(kind) - 1});
}

static inline bool xl6XhttpRequestSetBytes(xhttprequest* request, xbytesview data, xbytesview contentType)
{
    return xrtHttpRequestSetBytes(request, data, xl6XhttpBytesAsTextView(contentType));
}

static inline int xl6XhttpRequestRetainBody(const xhttprequest* request, xhttpbody** output)
{
    xhttpbody* body = xrtHttpRequestBody(request);
    *output = NULL;
    return body ? xl6XhttpBodyRetain(body, output) : 0;
}

static inline bool xl6XhttpRequestAddTrailer(xhttprequest* request, xbytesview name, xbytesview value)
{
    return xrtHttpRequestAddTrailer(request, xl6XhttpBytesAsTextView(name), xl6XhttpBytesAsTextView(value));
}

static inline bool xl6XhttpRequestSetTrailer(xhttprequest* request, xbytesview name, xbytesview value)
{
    return xrtHttpRequestSetTrailer(request, xl6XhttpBytesAsTextView(name), xl6XhttpBytesAsTextView(value));
}

static inline xbytesview xl6XhttpRequestTrailerValue(const xhttprequest* request, xstrview name)
{
    const xhttpfield* field = xrtHttpRequestTrailer(request, name);
    return field ? xl6XhttpPresentBytes(field->Value) : (xbytesview){0};
}

static inline int xl6XhttpRequestTrailerAt(const xhttprequest* request, size_t index, xbytesview* name, xbytesview* value)
{
    return xl6XhttpRequestFieldViews(xrtHttpRequestTrailerAt(request, index), name, value);
}

static inline int xl6XhttpRequestCopyTrailers(const xhttprequest* request, xhttpheaders** output)
{
    const xhttpheaders* trailers = xrtHttpRequestTrailers(request);
    *output = NULL;
    return trailers ? xl6XhttpCloneHeaders(trailers, output) : 0;
}

static inline int xl6XhttpRequestHeaderDataAt(const xhttprequest* request, size_t index,
    xbytesview* name, xbytesview* value)
{
    const xhttpfield* data = xrtHttpRequestHeaderData(request);
    return xl6XhttpRequestFieldViews(data && index < xrtHttpRequestHeaderCount(request) ?
        data + index : NULL, name, value);
}

static inline int xl6XhttpRequestTrailerDataAt(const xhttprequest* request, size_t index,
    xbytesview* name, xbytesview* value)
{
    const xhttpfield* data = xrtHttpRequestTrailerData(request);
    return xl6XhttpRequestFieldViews(data && index < xrtHttpRequestTrailerCount(request) ?
        data + index : NULL, name, value);
}

static inline bool xl6XhttpRequestReserveTrailers(xhttprequest* request, size_t fields, size_t bytes)
{
    xhttpheaders* trailers = xrtHttpRequestEditTrailers(request);
    return trailers && xrtHttpHeadersReserve(trailers, fields, bytes);
}

int xl6XhttpRequestValueInto(const xhttprequest*, size_t, void*, size_t, size_t*);

#endif
