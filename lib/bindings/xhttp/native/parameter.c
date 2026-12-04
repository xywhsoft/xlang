#include "xlang_xhttp_parameter.h"
#include <string.h>

static int projectParam(xhttpnext result, const xhttpparam* param, int* state,
    uint32* flags, xbytesview* name, xbytesview* value)
{
    *state = result;
    *flags = result == XHTTP_NEXT_ITEM ? param->Flags : 0;
    *name = result == XHTTP_NEXT_ITEM ? xl6XhttpPresentBytes(param->Name) : (xbytesview){0};
    *value = (*flags & XHTTP_PARAM_HAS_VALUE) != 0
        ? xl6XhttpPresentBytes(param->Value) : (xbytesview){0};
    return result == XHTTP_NEXT_ERROR ? -1 : 0;
}

int xl6XhttpParamNext(xbytesview input, size_t start, int* state, size_t* next,
    uint32* flags, xbytesview* name, xbytesview* value)
{
    xhttpparam param;
    *next = start;
    xhttpnext result = xrtHttpParamNext(xl6XhttpBytesAsTextView(input), next, &param);
    return projectParam(result, &param, state, flags, name, value);
}

int xl6XhttpNameValueNext(xbytesview input, size_t start, char separator, bool ignoreEmpty,
    int* state, size_t* next, uint32* flags, xbytesview* name, xbytesview* value)
{
    xhttpparam param;
    *next = start;
    xhttpnext result = xrtHttpNameValueNext(xl6XhttpBytesAsTextView(input), next, &param,
        separator, ignoreEmpty);
    return projectParam(result, &param, state, flags, name, value);
}

int xl6XhttpDirectiveNext(xbytesview input, size_t start, int* state, size_t* next,
    uint32* flags, xbytesview* name, xbytesview* value)
{
    xhttpparam param;
    *next = start;
    xhttpnext result = xrtHttpDirectiveNext(xl6XhttpBytesAsTextView(input), next, &param);
    return projectParam(result, &param, state, flags, name, value);
}

int xl6XhttpParamFind(xbytesview input, xbytesview key, int* state,
    uint32* flags, xbytesview* name, xbytesview* value)
{
    xhttpparam param;
    xhttpnext result = xrtHttpParamFind(xl6XhttpBytesAsTextView(input),
        xl6XhttpBytesAsTextView(key), &param);
    return projectParam(result, &param, state, flags, name, value);
}

int xl6XhttpDirectiveFind(xbytesview input, xbytesview key, int* state,
    uint32* flags, xbytesview* name, xbytesview* value)
{
    xhttpparam param;
    xhttpnext result = xrtHttpDirectiveFind(xl6XhttpBytesAsTextView(input),
        xl6XhttpBytesAsTextView(key), &param);
    return projectParam(result, &param, state, flags, name, value);
}

int xl6XhttpQuotedBuild(xbytesview value, char** output, size_t* length)
{
    *output = xrtHttpQuotedBuild(xl6XhttpBytesAsTextView(value), length);
    return *output != NULL ? 0 : -1;
}

int xl6XhttpParamBuild(xbytesview name, xbytesview value, uint32 flags, char** output, size_t* length)
{
    *output = xrtHttpParamBuild(xl6XhttpBytesAsTextView(name), xl6XhttpBytesAsTextView(value),
        flags, length);
    return *output != NULL ? 0 : -1;
}

struct XL6XhttpParamCursor {
    xhttpparam param;
    xhttpparamvaluecursor cursor;
    char raw[];
};

int xl6XhttpParamCursorCreate(const xhttpparam* param, XL6XhttpParamCursor** output)
{
    *output = NULL;
    if (param->Value.Size > SIZE_MAX - sizeof(XL6XhttpParamCursor)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6XhttpParamCursor* cursor = xrtMalloc(sizeof(*cursor) + param->Value.Size);
    if (cursor == NULL) return -1;
    if (param->Value.Size != 0) memcpy(cursor->raw, param->Value.Data, param->Value.Size);
    cursor->param = (xhttpparam){
        .Flags = param->Flags,
        .Value = {param->Value.Data != NULL ? cursor->raw : NULL, param->Value.Size}
    };
    xrtHttpParamValueCursorInit(&cursor->cursor);
    *output = cursor;
    return 0;
}

void xl6XhttpParamCursorReset(XL6XhttpParamCursor* cursor)
{
    xrtHttpParamValueCursorInit(&cursor->cursor);
}

int xl6XhttpParamCursorNext(XL6XhttpParamCursor* cursor, size_t* offset, uint8* byte)
{
    int state = xrtHttpParamValueNext(&cursor->param, &cursor->cursor, byte);
    *offset = cursor->cursor.Offset;
    return state;
}

void xl6XhttpParamCursorFree(XL6XhttpParamCursor* cursor)
{
    xrtFree(cursor);
}

static bool destroyParamCursor(void* cursor)
{
    xl6XhttpParamCursorFree(cursor);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpParamCursorPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.param_cursor",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyParamCursor
};
