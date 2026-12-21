#ifndef XLANG_XHTTP_QUERY_PARAMS_H
#define XLANG_XHTTP_QUERY_PARAMS_H

#include "xlang_xhttp_query.h"
#include <__xl_runtime/xl6_foreign_view.h>

extern const XL6_ForeignViewDescriptorV1 xl6XhttpQueryParamsPolicy;

int xl6XhttpCreateParams(const xqueryparamsconfig* config, xqueryparams** output);
int xl6XhttpParseParams(xstrview text, const xqueryparamsconfig* config, xqueryparams** output);
int xl6XhttpParseParamsWithMode(xstrview text, bool lenient, xqueryparams** output);
int xl6XhttpCloneParams(const xqueryparams* params, xqueryparams** output);
int xl6XhttpQueryParamsAt(const xqueryparams* params, size_t index, int* state,
    xbytesview* name, xbytesview* value);
/* Distinguish no item, a name without '=', and an explicitly empty
   name or value. Both spans are copied before leaving the call scope. */
static inline int xl6XhttpQueryParamsTextAt(const xqueryparams* params, size_t index,
    int* state, xstrview* name, xstrview* value)
{
    xquerypair pair;
    *name = (xstrview){0};
    *value = (xstrview){0};
    if (!xrtQueryParamsAt(params, index, &pair)) {
        *state = XQUERY_NEXT_END;
        return 0;
    }
    if ((pair.Key.Size && !xrtUtf8Valid(pair.Key, NULL)) ||
        ((pair.Flags & XQUERY_HAS_VALUE) && pair.Value.Size && !xrtUtf8Valid(pair.Value, NULL))) {
        *state = XQUERY_NEXT_ERROR;
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    *state = XQUERY_NEXT_ITEM;
    *name = pair.Key.Data ? pair.Key : (xstrview){"", 0};
    if (pair.Flags & XQUERY_HAS_VALUE)
        *value = pair.Value.Data ? pair.Value : (xstrview){"", 0};
    return 0;
}

static inline bool xl6XhttpRequirePair(const xqueryparams* params, int64 index,
    xquerypair* pair)
{
    if (index >= 0 && (uint64)index <= SIZE_MAX &&
            xrtQueryParamsAt(params, (size_t)index, pair)) return true;
    const xerrordescview desc = {XERR_RANGE, 0, 0, XRT_STR_LITERAL("xlang"),
        XRT_STR_LITERAL("QueryParams"), XRT_STR_LITERAL("Query parameter index is out of range"),
        XRT_STR_LITERAL("IndexError"), NULL};
    xerror* error = xrtErrorBuildView(&desc);
    if (error) xrtSetErrorTake(error);
    return false;
}

static inline xstrview xl6XhttpQueryField(xstrview text)
{
    if (text.Size && !xrtUtf8Valid(text, NULL)) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return (xstrview){0};
    }
    return text.Data ? text : (xstrview){"", 0};
}

static inline xstrview xl6XhttpQueryNameAt(const xqueryparams* params, int64 index)
{
    xquerypair pair;
    if (!xl6XhttpRequirePair(params, index, &pair)) return (xstrview){0};
    return xl6XhttpQueryField(pair.Key);
}

static inline bool xl6XhttpQueryHasValueAt(const xqueryparams* params, int64 index)
{
    xquerypair pair;
    return xl6XhttpRequirePair(params, index, &pair) && (pair.Flags & XQUERY_HAS_VALUE);
}

static inline xstrview xl6XhttpQueryValueAt(const xqueryparams* params, int64 index)
{
    xquerypair pair;
    if (!xl6XhttpRequirePair(params, index, &pair) || !(pair.Flags & XQUERY_HAS_VALUE))
        return (xstrview){0};
    return xl6XhttpQueryField(pair.Value);
}

static inline int64 xl6XhttpQueryLength(const xqueryparams* params)
{
    return (int64)xrtQueryParamsCount(params);
}

int xl6XhttpQueryParamsGet(const xqueryparams* params, xstrview search, int* state,
    xbytesview* name, xbytesview* value);
xstrview xl6XhttpQueryParamsValue(const xqueryparams* params, xstrview search, int64 occurrence);
int xl6XhttpQueryParamsFind(const xqueryparams* params, xstrview search, size_t start, int* state,
    size_t* next, xbytesview* name, xbytesview* value);
int xl6XhttpQueryParamsFindRaw(const xqueryparams* params, xbytesview search, size_t start, int* state,
    size_t* next, xbytesview* name, xbytesview* value);
int xl6XhttpQueryParamsBuild(const xqueryparams* params, char** text, size_t* length);

static inline bool xl6XhttpAppendName(xqueryparams* params, xstrview name)
{
    return xrtQueryParamsAppendPair(params, (xquerypair){.Key = name});
}

static inline bool xl6XhttpSetName(xqueryparams* params, xstrview name)
{
    return xrtQueryParamsSetPair(params, (xquerypair){.Key = name});
}

static inline bool xl6XhttpAppendPair(xqueryparams* params, xbytesview name,
    xbytesview value, uint32 flags)
{
    return xrtQueryParamsAppendPair(params, (xquerypair){
        .Flags = flags,
        .Key = xl6XhttpBytesAsTextView(name),
        .Value = xl6XhttpBytesAsTextView(value)
    });
}

static inline bool xl6XhttpSetPair(xqueryparams* params, xbytesview name,
    xbytesview value, uint32 flags)
{
    return xrtQueryParamsSetPair(params, (xquerypair){
        .Flags = flags,
        .Key = xl6XhttpBytesAsTextView(name),
        .Value = xl6XhttpBytesAsTextView(value)
    });
}

static inline int xl6XhttpQueryParamsWrite(const xqueryparams* params,
    void* output, size_t capacity, size_t* length)
{
    return xrtQueryParamsWrite(params, output, capacity, length);
}

static inline int xl6XhttpQueryParamsParseAppend(xqueryparams* params,
    xstrview text, size_t* offset)
{
    return xrtQueryParamsParseAppend(params, text, offset);
}

#endif
