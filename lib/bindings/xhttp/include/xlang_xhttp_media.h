#ifndef XLANG_XHTTP_MEDIA_H
#define XLANG_XHTTP_MEDIA_H

#include "xlang_xhttp_headers.h"
#include "xlang_xhttp_parameter.h"

extern const XL6_ForeignViewDescriptorV1 xl6XhttpMediaTypePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpMediaRangePolicy;

int xl6XhttpResponseContentType(const xhttpresponse*, xmediatype**);
int xl6XhttpParseMediaType(xbytesview text, xmediatype** output);
void xl6XhttpFreeMediaType(xmediatype* type);
int xl6XhttpAllocMediaRange(xhttpmediarange** output);
void xl6XhttpFreeMediaRange(xhttpmediarange* range);
int xl6XhttpReadMediaRange(xhttpmediarange* range, xbytesview list, size_t start, size_t* next);
int xl6XhttpReadAcceptRange(xhttpmediarange* range, const xhttpheaders* headers, const xhttpacceptcursor* cursor,
    xhttpacceptcursor* next);

static inline xstrview xl6XhttpMimeByExtBytes(xbytesview extension)
{
    return xrtMimeByExt(xl6XhttpBytesAsTextView(extension));
}

static inline xstrview xl6XhttpMimeByPathBytes(xbytesview path)
{
    return xrtMimeByPath(xl6XhttpBytesAsTextView(path));
}

static inline xbytesview xl6XhttpOptionalMediaBytes(xstrview text)
{
    return (xbytesview){(const uint8*)text.Data, text.Size};
}

static inline xbytesview xl6XhttpMediaTypeName(const xmediatype* media) { return xl6XhttpPresentBytes(media->Type); }
static inline xbytesview xl6XhttpMediaSubtype(const xmediatype* media) { return xl6XhttpPresentBytes(media->Subtype); }
static inline xbytesview xl6XhttpMediaParameters(const xmediatype* media) { return xl6XhttpOptionalMediaBytes(media->Parameters); }
static inline xbytesview xl6XhttpMediaSuffix(const xmediatype* media) { return xl6XhttpOptionalMediaBytes(xrtHttpMediaTypeSuffix(media)); }

static inline bool xl6XhttpMediaTypeEqual(const xmediatype* media, xbytesview type, xbytesview subtype)
{
    return xrtHttpMediaTypeEqual(media, xl6XhttpBytesAsTextView(type), xl6XhttpBytesAsTextView(subtype));
}

static inline bool xl6XhttpContentTypeCompressible(xbytesview text)
{
    return xrtHttpContentTypeCompressible(xl6XhttpBytesAsTextView(text));
}

static inline int xl6XhttpMediaTypeParam(const xmediatype* media, xbytesview key, int* state,
    uint32* flags, xbytesview* name, xbytesview* value)
{
    xhttpparam param;
    xhttpnext result = xrtHttpMediaTypeParam(media, xl6XhttpBytesAsTextView(key), &param);
    return xl6XhttpProjectParam(result, &param, state, flags, name, value);
}

static inline int xl6XhttpMediaTypeWrite(const xmediatype* media, void* output, size_t capacity, size_t* size)
{
    return xrtHttpMediaTypeWrite(media, output, capacity, size);
}

static inline int xl6XhttpMediaTypeBuild(const xmediatype* media, char** data, size_t* size)
{
    *data = xrtHttpMediaTypeBuild(media, size);
    return *data ? 0 : -1;
}

static inline xbytesview xl6XhttpRangeType(const xhttpmediarange* range) { return xl6XhttpOptionalMediaBytes(range->Type); }
static inline xbytesview xl6XhttpRangeSubtype(const xhttpmediarange* range) { return xl6XhttpOptionalMediaBytes(range->Subtype); }
static inline xbytesview xl6XhttpRangeParameters(const xhttpmediarange* range) { return xl6XhttpOptionalMediaBytes(range->Parameters); }

static inline int xl6XhttpMediaRangeParamNext(const xhttpmediarange* range, size_t start,
    int* state, size_t* next, uint32* flags, xbytesview* name, xbytesview* value)
{
    xhttpparam param;
    *next = start;
    xhttpnext result = xrtHttpMediaRangeParamNext(range, next, &param);
    return xl6XhttpProjectParam(result, &param, state, flags, name, value);
}

static inline int xl6XhttpAcceptMatch(const xhttpheaders* headers, xbytesview media, xhttpacceptmatch* match)
{
    return xrtHttpAcceptMatch(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers),
        xl6XhttpBytesAsTextView(media), match);
}

static inline uint16 xl6XhttpAcceptQuality(const xhttpheaders* headers, xbytesview media)
{
    return xrtHttpAcceptQuality(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), xl6XhttpBytesAsTextView(media));
}

static inline int xl6XhttpAcceptSelect(const xhttpheaders* headers, const xstrview* media, size_t count, size_t* index)
{
    return xrtHttpAcceptSelect(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), media, count, index);
}

#endif
