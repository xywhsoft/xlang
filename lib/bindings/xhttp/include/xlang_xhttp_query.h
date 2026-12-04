#ifndef XLANG_XHTTP_QUERY_H
#define XLANG_XHTTP_QUERY_H

#include "xlang_xhttp.h"

int xl6XhttpQueryNext(xstrview query, size_t start, int* state, size_t* next,
    xbytesview* name, xbytesview* value);
int xl6XhttpQueryFind(xstrview query, xstrview key, size_t start, int* state,
    size_t* next, xbytesview* name, xbytesview* value);
int xl6XhttpQueryRawBuild(const xquerypair* pairs, size_t count, char** result, size_t* length);
int xl6XhttpQueryBuild(const xquerypair* pairs, size_t count, char** result, size_t* length);
int xl6XhttpQueryRawWrite(const xquerypair* pairs, size_t count,
    void* output, size_t capacity, size_t* length);
int xl6XhttpQueryWrite(const xquerypair* pairs, size_t count,
    void* output, size_t capacity, size_t* length);

static inline xstrview xl6XhttpBytesAsTextView(xbytesview bytes)
{
    return (xstrview){(const char*)bytes.Data, bytes.Size};
}

static inline xbytesview xl6XhttpPresentBytes(xstrview text)
{
    return (xbytesview){(const uint8*)(text.Data != NULL ? text.Data : ""), text.Size};
}

static inline void xl6XhttpReadPair(const xquerypair* pair, xbytesview* name, xbytesview* value)
{
    *name = pair != NULL ? xl6XhttpPresentBytes(pair->Key) : (xbytesview){0};
    *value = pair != NULL && (pair->Flags & XQUERY_HAS_VALUE)
        ? xl6XhttpPresentBytes(pair->Value) : (xbytesview){0};
}

static inline int xl6XhttpQueryNextBytes(xbytesview query, size_t start, int* state, size_t* next,
    xbytesview* name, xbytesview* value)
{
    return xl6XhttpQueryNext(xl6XhttpBytesAsTextView(query), start, state, next, name, value);
}

static inline int xl6XhttpQueryFindBytes(xbytesview query, xbytesview key, size_t start,
    int* state, size_t* next, xbytesview* name, xbytesview* value)
{
    return xl6XhttpQueryFind(xl6XhttpBytesAsTextView(query), xl6XhttpBytesAsTextView(key),
        start, state, next, name, value);
}

static inline int xl6XhttpQueryCount(xstrview query, size_t* count)
{
    return xrtQueryCount(query, count);
}

static inline int xl6XhttpQueryValidate(xstrview query, const xquerylimits* limits, size_t* count)
{
    return xrtQueryValidate(query, limits, count);
}

#endif
