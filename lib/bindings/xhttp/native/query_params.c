#include "xlang_xhttp_query_params.h"

static bool destroyParams(void* raw)
{
    xrtQueryParamsDestroy(raw);
    return true;
}

/* QueryParams is mutable. Keep the default creator-thread protection and
 * materialize borrowed pair views while that call scope is active. */
const XL6_ForeignViewDescriptorV1 xl6XhttpQueryParamsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.query_params",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyParams
};

int xl6XhttpCreateParams(const xqueryparamsconfig* config, xqueryparams** output)
{
    *output = xrtQueryParamsCreate(config);
    return *output != NULL ? 0 : -1;
}

int xl6XhttpParseParams(xstrview text, const xqueryparamsconfig* config, xqueryparams** output)
{
    *output = xrtQueryParamsParse(text, config, NULL);
    return *output != NULL ? 0 : -1;
}

int xl6XhttpParseParamsWithMode(xstrview text, bool lenient, xqueryparams** output)
{
    xqueryparamsconfig config;
    xrtQueryParamsConfigInit(&config);
    if (lenient) config.Flags |= XQUERY_PARAMS_LENIENT_PERCENT;
    return xl6XhttpParseParams(text, &config, output);
}

int xl6XhttpCloneParams(const xqueryparams* params, xqueryparams** output)
{
    *output = xrtQueryParamsClone(params);
    return *output != NULL ? 0 : -1;
}

static bool destroyQuerySnapshot(void* raw)
{
    xl6XhttpQuerySnapshotUnit((XL6XhttpQuerySnapshot*)raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpQuerySnapshotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.query_snapshot",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyQuerySnapshot,
    .DestroyUnadopted = destroyQuerySnapshot
};

int xl6XhttpQueryParamsAt(const xqueryparams* params, size_t index, int* state,
    xbytesview* name, xbytesview* value)
{
    xquerypair pair;
    bool found = xrtQueryParamsAt(params, index, &pair);
    *state = found ? XQUERY_NEXT_ITEM : XQUERY_NEXT_END;
    xl6XhttpReadPair(found ? &pair : NULL, name, value);
    return 0;
}

int xl6XhttpQueryParamsGet(const xqueryparams* params, xstrview search, int* state,
    xbytesview* name, xbytesview* value)
{
    xquerypair pair;
    bool found = xrtQueryParamsGet(params, search, &pair);
    *state = found ? XQUERY_NEXT_ITEM : XQUERY_NEXT_END;
    xl6XhttpReadPair(found ? &pair : NULL, name, value);
    return 0;
}

xstrview xl6XhttpQueryParamsValue(const xqueryparams* params, xstrview search, int64 occurrence)
{
    if (occurrence < 0) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return (xstrview){0};
    }
    size_t index = 0;
    xquerypair pair;
    while (xrtQueryParamsFind(params, search, &index, &pair) == XQUERY_NEXT_ITEM) {
        if (occurrence-- == 0) {
            if (!(pair.Flags & XQUERY_HAS_VALUE)) return (xstrview){0};
            return pair.Value.Data != NULL ? pair.Value : (xstrview){"", 0};
        }
    }
    return (xstrview){0};
}

int xl6XhttpQueryParamsFind(const xqueryparams* params, xstrview search, size_t start, int* state,
    size_t* next, xbytesview* name, xbytesview* value)
{
    xquerypair pair;
    *next = start;
    *state = xrtQueryParamsFind(params, search, next, &pair);
    xl6XhttpReadPair(*state == XQUERY_NEXT_ITEM ? &pair : NULL, name, value);
    return *state == XQUERY_NEXT_ERROR ? -1 : 0;
}

int xl6XhttpQueryParamsFindRaw(const xqueryparams* params, xbytesview search, size_t start, int* state,
    size_t* next, xbytesview* name, xbytesview* value)
{
    return xl6XhttpQueryParamsFind(params, xl6XhttpBytesAsTextView(search), start, state, next, name, value);
}

int xl6XhttpQueryParamsBuild(const xqueryparams* params, char** text, size_t* length)
{
    *text = xrtQueryParamsBuild(params, length);
    return *text != NULL ? 0 : -1;
}
