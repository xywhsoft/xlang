#ifndef XLANG_XHTTP_RANGE_H
#define XLANG_XHTTP_RANGE_H

#include "xlang_xhttp_headers.h"
#include <string.h>

static inline int xl6XhttpRangeParse(xbytesview wire, xbytesview* unit, xbytesview* set)
{
    xstrview nativeUnit, nativeSet;
    if (!xrtHttpRangeParse(xl6XhttpBytesAsTextView(wire), &nativeUnit, &nativeSet)) return false;
    *unit = xl6XhttpPresentBytes(nativeUnit);
    *set = xl6XhttpPresentBytes(nativeSet);
    return true;
}

static inline void xl6XhttpRangeTryParse(xbytesview wire, bool* valid, xbytesview* unit, xbytesview* set)
{
    xstrview nativeUnit, nativeSet;
    *valid = xrtHttpBridgeRangeParseValue(xl6XhttpBytesAsTextView(wire), &nativeUnit, &nativeSet);
    *unit = *valid ? xl6XhttpPresentBytes(nativeUnit) : (xbytesview){0};
    *set = *valid ? xl6XhttpPresentBytes(nativeSet) : (xbytesview){0};
}

static inline void xl6XhttpByteRangeNext(xbytesview set, size_t offset, int* status, size_t* next,
                                        xhttprangespec* spec)
{
    *next = offset;
    *spec = (xhttprangespec){0};
    *status = xrtHttpByteRangeNext(xl6XhttpBytesAsTextView(set), next, spec);
}

static inline void xl6XhttpByteRangeTryNext(xbytesview set, size_t offset, int* status, size_t* next,
                                           xhttprangespec* spec)
{
    *next = offset;
    *spec = (xhttprangespec){0};
    *status = xrtHttpBridgeByteRangeNextValue(xl6XhttpBytesAsTextView(set), next, spec);
}

static inline int xl6XhttpByteRangeCount(xbytesview set, size_t* count)
{
    return xrtHttpByteRangeCount(xl6XhttpBytesAsTextView(set), count);
}

static inline void xl6XhttpByteRangeResolve(const xhttprangespec* spec, uint64 length, int* status,
                                           xhttpbyterange* range)
{
    *range = (xhttpbyterange){0};
    *status = xrtHttpByteRangeResolve(spec, length, range);
}

static inline void xl6XhttpByteRangesResolve(xbytesview set, uint64 length, void* output, size_t size,
                                             uint64 mergeGap, int* status, size_t* count, uint64* selectedLength)
{
    *status = xrtHttpByteRangesResolve(xl6XhttpBytesAsTextView(set), length, output,
                                      size / sizeof(xhttpbyterange), mergeGap, count, selectedLength);
}

static inline size_t xl6XhttpByteRangeRecordSize(void)
{
    return sizeof(xhttpbyterange);
}

static inline int xl6XhttpByteRangeRecordAt(const void* data, size_t size, size_t index, xhttpbyterange* range)
{
    if (index >= size / sizeof(*range)) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    memcpy(range, (const unsigned char*)data + index * sizeof(*range), sizeof(*range));
    return true;
}

static inline int xl6XhttpRangeWrite(const xhttprangespec* specs, size_t count, void* output, size_t capacity,
                                    size_t* size)
{
    return xrtHttpRangeWrite(specs, count, output, capacity, size);
}

static inline int xl6XhttpRangeBuild(const xhttprangespec* specs, size_t count, char** output, size_t* size)
{
    *output = xrtHttpRangeBuild(specs, count, size);
    return *output ? 0 : -1;
}

static inline int xl6XhttpContentRangeParse(xbytesview wire, xhttpcontentrange* range)
{
    return xrtHttpContentRangeParse(xl6XhttpBytesAsTextView(wire), range);
}

static inline void xl6XhttpContentRangeTryParse(xbytesview wire, bool* valid, xhttpcontentrange* range)
{
    *range = (xhttpcontentrange){0};
    *valid = xrtHttpBridgeContentRangeParseValue(xl6XhttpBytesAsTextView(wire), range);
}

static inline int xl6XhttpContentRangeWrite(const xhttpcontentrange* range, void* output, size_t capacity, size_t* size)
{
    return xrtHttpContentRangeWrite(range, output, capacity, size);
}

static inline int xl6XhttpContentRangeBuild(const xhttpcontentrange* range, char** output, size_t* size)
{
    *output = xrtHttpContentRangeBuild(range, size);
    return *output ? 0 : -1;
}

static inline int xl6XhttpRangeMultipartLength(const xhttpbyterange* ranges, size_t count, uint64 completeLength,
                                                xbytesview contentType, xbytesview boundary, uint64* length)
{
    return xrtHttpRangeMultipartLength(ranges, count, completeLength, xl6XhttpBytesAsTextView(contentType),
                                       xl6XhttpBytesAsTextView(boundary), length);
}

static inline int xl6XhttpRangeMultipartHeadWrite(const xhttpbyterange* range, uint64 completeLength,
                                                   xbytesview contentType, xbytesview boundary,
                                                   void* output, size_t capacity, size_t* size)
{
    return xrtHttpRangeMultipartHeadWrite(range, completeLength, xl6XhttpBytesAsTextView(contentType),
                                          xl6XhttpBytesAsTextView(boundary), output, capacity, size);
}

static inline int xl6XhttpRangeMultipartEndWrite(void* output, size_t capacity, size_t* size)
{
    return xrtHttpRangeMultipartEndWrite(output, capacity, size);
}

static inline int xl6XhttpRangeMultipartCloseWrite(xbytesview boundary, void* output, size_t capacity, size_t* size)
{
    return xrtHttpRangeMultipartCloseWrite(xl6XhttpBytesAsTextView(boundary), output, capacity, size);
}

static inline void xl6XhttpRangeTryLength(const xhttpbyterange* ranges, size_t count, uint64 completeLength,
    xbytesview contentType, xbytesview boundary, bool* ok, uint64* length)
{
    *ok = xrtHttpBridgeRangeMultipartLength(ranges, count, completeLength, xl6XhttpBytesAsTextView(contentType),
                                            xl6XhttpBytesAsTextView(boundary), length);
    if (!*ok) {
        *length = 0;
        xrtClearError();
    }
}

#endif
