#ifndef XLANG_XHTTP_LANGUAGE_H
#define XLANG_XHTTP_LANGUAGE_H

#include "xlang_xhttp_headers.h"

static inline bool xl6XhttpLanguageRangeValid(xbytesview range)
{
    return xrtHttpLanguageRangeValid(xl6XhttpBytesAsTextView(range));
}

static inline bool xl6XhttpLanguageTagValid(xbytesview tag)
{
    return xrtHttpLanguageTagValid(xl6XhttpBytesAsTextView(tag));
}

static inline int xl6XhttpLanguageBasicMatch(xbytesview range, xbytesview tag)
{
    return xrtHttpLanguageBasicMatch(xl6XhttpBytesAsTextView(range), xl6XhttpBytesAsTextView(tag));
}

static inline int xl6XhttpLanguageRangeResult(xhttpnext state, const xhttplanguagerange* range,
    int* status, size_t* subtags, uint16* quality, xbytesview* text)
{
    *status = state;
    *subtags = range->SubtagCount;
    *quality = range->Quality;
    *text = (xbytesview){(const uint8*)range->Range.Data, range->Range.Size};
    return state == XHTTP_NEXT_ERROR ? -1 : 0;
}

static inline int xl6XhttpLanguageRangeNext(xbytesview list, size_t offset,
    int* status, size_t* next, size_t* subtags, uint16* quality, xbytesview* text)
{
    xhttplanguagerange range = {0};
    *next = offset;
    xhttpnext state = xrtHttpLanguageRangeNext(xl6XhttpBytesAsTextView(list), next, &range);
    return xl6XhttpLanguageRangeResult(state, &range, status, subtags, quality, text);
}

static inline int xl6XhttpAcceptLanguageNext(const xhttpheaders* headers, const xhttplanguagecursor* cursor,
    int* status, xhttplanguagecursor* next, size_t* subtags, uint16* quality, xbytesview* text)
{
    xhttplanguagerange range = {0};
    *next = *cursor;
    xhttpnext state = xrtHttpAcceptLanguageNext(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), next, &range);
    return xl6XhttpLanguageRangeResult(state, &range, status, subtags, quality, text);
}

static inline int xl6XhttpAcceptLanguageMatch(const xhttpheaders* headers, xbytesview tag, xhttplanguagematch* match)
{
    return xrtHttpAcceptLanguageMatch(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers),
        xl6XhttpBytesAsTextView(tag), match);
}

static inline uint16 xl6XhttpAcceptLanguageQuality(const xhttpheaders* headers, xbytesview tag)
{
    return xrtHttpAcceptLanguageQuality(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers),
        xl6XhttpBytesAsTextView(tag));
}

static inline int xl6XhttpAcceptLanguageSelect(const xhttpheaders* headers, const xstrview* tags,
    size_t count, size_t* index)
{
    return xrtHttpAcceptLanguageSelect(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), tags, count, index);
}

static inline int xl6XhttpAcceptLanguageLookup(const xhttpheaders* headers, const xstrview* tags,
    size_t count, size_t* index)
{
    return xrtHttpAcceptLanguageLookup(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), tags, count, index);
}

#endif
