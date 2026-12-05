#ifndef XLANG_XHTTP_PARAMETER_H
#define XLANG_XHTTP_PARAMETER_H

#include "xlang_xhttp_query.h"
#include <__xl_runtime/xl6_foreign_view.h>

int xl6XhttpParamNext(xbytesview input, size_t start, int* state, size_t* next,
    uint32* flags, xbytesview* name, xbytesview* value);
int xl6XhttpNameValueNext(xbytesview input, size_t start, char separator, bool ignoreEmpty,
    int* state, size_t* next, uint32* flags, xbytesview* name, xbytesview* value);
int xl6XhttpDirectiveNext(xbytesview input, size_t start, int* state, size_t* next,
    uint32* flags, xbytesview* name, xbytesview* value);
int xl6XhttpParamFind(xbytesview input, xbytesview key, int* state,
    uint32* flags, xbytesview* name, xbytesview* value);
int xl6XhttpDirectiveFind(xbytesview input, xbytesview key, int* state,
    uint32* flags, xbytesview* name, xbytesview* value);

int xl6XhttpQuotedBuild(xbytesview value, char** output, size_t* length);
int xl6XhttpParamBuild(xbytesview name, xbytesview value, uint32 flags, char** output, size_t* length);

typedef struct XL6XhttpParamCursor XL6XhttpParamCursor;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpParamCursorPolicy;
int xl6XhttpParamCursorCreate(const xhttpparam* param, XL6XhttpParamCursor** output);
void xl6XhttpParamCursorFree(XL6XhttpParamCursor* cursor);
void xl6XhttpParamCursorReset(XL6XhttpParamCursor* cursor);
int xl6XhttpParamCursorNext(XL6XhttpParamCursor* cursor, size_t* offset, uint8* byte);

static inline int xl6XhttpProjectParam(xhttpnext result, const xhttpparam* param, int* state,
    uint32* flags, xbytesview* name, xbytesview* value)
{
    *state = result;
    *flags = result == XHTTP_NEXT_ITEM ? param->Flags : 0;
    *name = result == XHTTP_NEXT_ITEM ? xl6XhttpPresentBytes(param->Name) : (xbytesview){0};
    *value = (*flags & XHTTP_PARAM_HAS_VALUE) != 0
        ? xl6XhttpPresentBytes(param->Value) : (xbytesview){0};
    return result == XHTTP_NEXT_ERROR ? -1 : 0;
}

static inline int xl6XhttpParamCount(xbytesview input, size_t* count)
{
    return xrtHttpParamCount(xl6XhttpBytesAsTextView(input), count);
}

static inline int xl6XhttpDirectiveCount(xbytesview input, size_t* count)
{
    return xrtHttpDirectiveCount(xl6XhttpBytesAsTextView(input), count);
}

static inline bool xl6XhttpQuotedValid(xbytesview quoted)
{
    return xrtHttpQuotedValid(xl6XhttpBytesAsTextView(quoted));
}

static inline int xl6XhttpQuotedRead(xbytesview quoted, void* output, size_t capacity, size_t* length)
{
    return xrtHttpQuotedRead(xl6XhttpBytesAsTextView(quoted), output, capacity, length);
}

static inline int xl6XhttpQuotedWrite(xbytesview value, void* output, size_t capacity, size_t* length)
{
    return xrtHttpQuotedWrite(xl6XhttpBytesAsTextView(value), output, capacity, length);
}

static inline int xl6XhttpParamWrite(xbytesview name, xbytesview value, uint32 flags,
    void* output, size_t capacity, size_t* length)
{
    return xrtHttpParamWrite(xl6XhttpBytesAsTextView(name), xl6XhttpBytesAsTextView(value),
        flags, output, capacity, length);
}

static inline int xl6XhttpParamValueWrite(const xhttpparam* param,
    void* output, size_t capacity, size_t* length)
{
    return xrtHttpParamValueWrite(param, output, capacity, length);
}

#endif
