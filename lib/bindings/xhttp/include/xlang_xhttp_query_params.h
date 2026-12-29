#ifndef XLANG_XHTTP_QUERY_PARAMS_H
#define XLANG_XHTTP_QUERY_PARAMS_H

#include "xlang_xhttp_query.h"
#include <string.h>
#include <__xl_runtime/xl6_foreign_view.h>

extern const XL6_ForeignViewDescriptorV1 xl6XhttpQueryParamsPolicy;

int xl6XhttpCreateParams(const xqueryparamsconfig* config, xqueryparams** output);
int xl6XhttpParseParams(xstrview text, const xqueryparamsconfig* config, xqueryparams** output);
int xl6XhttpParseParamsWithMode(xstrview text, bool lenient, xqueryparams** output);
int xl6XhttpCloneParams(const xqueryparams* params, xqueryparams** output);

/* Refill scratch storage with independent, decoded pairs. The destination's
   limits still apply. Never expose a partial result on failure. */
static inline bool xl6XhttpQueryParamsReplaceFrom(xqueryparams* target,
    const xqueryparams* source)
{
    if (target == source) return true;
    size_t count = xrtQueryParamsCount(source);
    xrtQueryParamsClear(target);
    if (!xrtQueryParamsReserve(target, count, xrtQueryParamsBytes(source)))
        return false;
    for (size_t i = 0; i < count; ++i) {
        xquerypair pair;
        if (!xrtQueryParamsAt(source, i, &pair) ||
            !xrtQueryParamsAppendPair(target, pair)) {
            xrtQueryParamsClear(target);
            return false;
        }
    }
    return true;
}

int xl6XhttpQueryParamsAt(const xqueryparams* params, size_t index, int* state,
    xbytesview* name, xbytesview* value);
typedef struct XL6XhttpQueryFieldInfo {
    size_t NameBytes;
    size_t ValueBytes;
    bool Found;
    bool HasValue;
    bool Written;
} XL6XhttpQueryFieldInfo;

typedef struct XL6XhttpQueryValueInfo {
    size_t Next;
    size_t ValueBytes;
    bool Found;
    bool HasValue;
    bool Written;
} XL6XhttpQueryValueInfo;

/* Advance only after the full value fits. A flag (no '=') and an empty
   value are both successful zero-byte reads, distinguished by HasValue. */
static inline int xl6XhttpQueryValueInto(const xqueryparams* params,
    xstrview name, void* output, size_t capacity, size_t start,
    XL6XhttpQueryValueInfo* info)
{
    size_t next = start;
    xquerypair pair;
    *info = (XL6XhttpQueryValueInfo){.Next = start};
    xquerynext status = xrtQueryParamsFind(params, name, &next, &pair);
    if (status == XQUERY_NEXT_ERROR) return 0;
    if (status == XQUERY_NEXT_END) return 1;
    info->Found = true;
    info->HasValue = (pair.Flags & XQUERY_HAS_VALUE) != 0;
    info->ValueBytes = info->HasValue ? pair.Value.Size : 0;
    if (info->ValueBytes > capacity) return 1;
    if (info->ValueBytes) memcpy(output, pair.Value.Data, info->ValueBytes);
    info->Written = true;
    info->Next = next;
    return 1;
}

static inline int xl6XhttpQueryValueIntoBytes(const xqueryparams* params,
    xbytesview name, void* output, size_t capacity, size_t start,
    XL6XhttpQueryValueInfo* info)
{
    return xl6XhttpQueryValueInto(params, xl6XhttpBytesAsTextView(name),
        output, capacity, start, info);
}

/* Copy both decoded spans or neither. Empty fields still consume a position.
   Validate the lengths separately to avoid wrapping their sum. */
static inline void xl6XhttpQueryParamsAtInto(const xqueryparams* params,
    size_t index, void* output, size_t capacity, XL6XhttpQueryFieldInfo* info)
{
    xquerypair pair;
    *info = (XL6XhttpQueryFieldInfo){0};
    if (!xrtQueryParamsAt(params, index, &pair)) return;
    info->Found = true;
    info->HasValue = (pair.Flags & XQUERY_HAS_VALUE) != 0;
    info->NameBytes = pair.Key.Size;
    info->ValueBytes = info->HasValue ? pair.Value.Size : 0;
    if (info->NameBytes > capacity || info->ValueBytes > capacity - info->NameBytes)
        return;
    if (info->NameBytes) memcpy(output, pair.Key.Data, info->NameBytes);
    if (info->ValueBytes)
        memcpy((unsigned char*)output + info->NameBytes, pair.Value.Data, info->ValueBytes);
    info->Written = true;
}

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

/* Compare decoded spans while the receiver is borrowed. A bare key and a
   present zero-length value have different flags, even if both spans are empty. */
static inline bool xl6XhttpQueryEqualSpan(xstrview actual, xstrview expected)
{
    return actual.Size == expected.Size &&
        (!actual.Size || !memcmp(actual.Data, expected.Data, actual.Size));
}

static inline bool xl6XhttpQueryMatch(const xqueryparams* params, int64 index,
    xstrview name, xstrview value, bool present, bool text)
{
    xquerypair pair;
    if (!xl6XhttpRequirePair(params, index, &pair)) return false;
    bool hasValue = (pair.Flags & XQUERY_HAS_VALUE) != 0;
    if (text && ((pair.Key.Size && !xrtUtf8Valid(pair.Key, NULL)) ||
            (hasValue && pair.Value.Size && !xrtUtf8Valid(pair.Value, NULL)))) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return false;
    }
    return present == hasValue && xl6XhttpQueryEqualSpan(pair.Key, name) &&
        (!present || xl6XhttpQueryEqualSpan(pair.Value, value));
}

static inline bool xl6XhttpQueryMatchBare(const xqueryparams* params, int64 index, xstrview name)
{
    return xl6XhttpQueryMatch(params, index, name, (xstrview){0}, false, true);
}

static inline bool xl6XhttpQueryMatchValue(const xqueryparams* params, int64 index, xstrview name, xstrview value)
{
    return xl6XhttpQueryMatch(params, index, name, value, true, true);
}

static inline bool xl6XhttpQueryMatchBareBytes(const xqueryparams* params, int64 index, xbytesview name)
{
    return xl6XhttpQueryMatch(params, index, xl6XhttpBytesAsTextView(name), (xstrview){0}, false, false);
}

static inline bool xl6XhttpQueryMatchValueBytes(const xqueryparams* params, int64 index,
    xbytesview name, xbytesview value)
{
    return xl6XhttpQueryMatch(params, index, xl6XhttpBytesAsTextView(name),
        xl6XhttpBytesAsTextView(value), true, false);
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

/* Find advances next past the match. Keep both borrowed spans local so
   callers scanning names do not need a copy of the key or its value. */
static inline int64 xl6XhttpQueryIndexOf(const xqueryparams* params, xstrview name, int64 start)
{
    if (start < 0 || (uint64)start > SIZE_MAX) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    size_t next = (size_t)start;
    xquerypair pair;
    if (xrtQueryParamsFind(params, name, &next, &pair) != XQUERY_NEXT_ITEM)
        return -1;
    return (int64)(next - 1);
}

static inline int64 xl6XhttpQueryIndexOfBytes(const xqueryparams* params, xbytesview name, int64 start)
{
    return xl6XhttpQueryIndexOf(params, xl6XhttpBytesAsTextView(name), start);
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

/* Keep exceptional failures (especially allocation failure) in the XRT
   error slot. Only the two recoverable input errors have useful offsets. */
static inline int xl6XhttpQueryParamsTryParseAppend(xqueryparams* params,
    xstrview text, size_t* offset)
{
    *offset = 0;
    if (xrtGetError()) return -1;
    if (xrtQueryParamsParseAppend(params, text, offset)) return 1;
    switch (xrtErrorKind(xrtGetError())) {
    case XERR_VALUE:
        xrtClearError();
        return 0;
    case XERR_RANGE:
        xrtClearError();
        return 2;
    default:
        return -1;
    }
}

/* Iterator-private storage. The clone can outlive its mutable source.
   Text and byte reads only peek. The caller advances after copying. */
typedef struct XL6XhttpQuerySnapshot {
    xqueryparams* params;
    size_t index;
} XL6XhttpQuerySnapshot;

static inline int xl6XhttpQuerySnapshotInit(XL6XhttpQuerySnapshot* snapshot, xqueryparams* params)
{
    snapshot->index = 0;
    return xl6XhttpCloneParams(params, &snapshot->params);
}

static inline void xl6XhttpQuerySnapshotUnit(XL6XhttpQuerySnapshot* snapshot)
{
    if (snapshot->params) xrtQueryParamsDestroy(snapshot->params);
    snapshot->params = NULL;
}

extern const XL6_ForeignViewDescriptorV1 xl6XhttpQuerySnapshotPolicy;

static inline size_t xl6XhttpQuerySnapshotCount(const XL6XhttpQuerySnapshot* snapshot)
{
    return xrtQueryParamsCount(snapshot->params);
}

static inline size_t xl6XhttpQuerySnapshotPosition(const XL6XhttpQuerySnapshot* snapshot)
{
    return snapshot->index;
}

static inline bool xl6XhttpQuerySnapshotSeek(XL6XhttpQuerySnapshot* snapshot, size_t index)
{
    if (index > xrtQueryParamsCount(snapshot->params)) return false;
    snapshot->index = index;
    return true;
}

/* Like QueryParams.replaceFrom, a failed refill leaves an empty copy.
   Its cursor must never point past the new end, even on allocation failure. */
static inline bool xl6XhttpQuerySnapshotReplaceFrom(XL6XhttpQuerySnapshot* snapshot,
    const xqueryparams* source)
{
    snapshot->index = 0;
    return xl6XhttpQueryParamsReplaceFrom(snapshot->params, source);
}

/* Absolute lookups use the private clone. Only the caller's search offset
   can advance. The sequential reader keeps its position even on a retry. */
static inline int64 xl6XhttpQuerySnapshotIndexOf(const XL6XhttpQuerySnapshot* snapshot,
    xstrview name, int64 start)
{
    return xl6XhttpQueryIndexOf(snapshot->params, name, start);
}

static inline int64 xl6XhttpQuerySnapshotIndexOfBytes(const XL6XhttpQuerySnapshot* snapshot,
    xbytesview name, int64 start)
{
    return xl6XhttpQueryIndexOfBytes(snapshot->params, name, start);
}

static inline int xl6XhttpQuerySnapshotValueInto(const XL6XhttpQuerySnapshot* snapshot,
    xstrview name, void* output, size_t capacity, size_t start, XL6XhttpQueryValueInfo* info)
{
    return xl6XhttpQueryValueInto(snapshot->params, name, output, capacity, start, info);
}

static inline int xl6XhttpQuerySnapshotValueIntoBytes(const XL6XhttpQuerySnapshot* snapshot,
    xbytesview name, void* output, size_t capacity, size_t start, XL6XhttpQueryValueInfo* info)
{
    return xl6XhttpQueryValueIntoBytes(snapshot->params, name, output, capacity, start, info);
}

/* Compare in the private clone without advancing or exporting a field view. */
static inline bool xl6XhttpQuerySnapshotMatchBare(const XL6XhttpQuerySnapshot* snapshot,
    int64 index, xstrview name)
{
    return xl6XhttpQueryMatchBare(snapshot->params, index, name);
}

static inline bool xl6XhttpQuerySnapshotMatchValue(const XL6XhttpQuerySnapshot* snapshot,
    int64 index, xstrview name, xstrview value)
{
    return xl6XhttpQueryMatchValue(snapshot->params, index, name, value);
}

static inline bool xl6XhttpQuerySnapshotMatchBareBytes(const XL6XhttpQuerySnapshot* snapshot,
    int64 index, xbytesview name)
{
    return xl6XhttpQueryMatchBareBytes(snapshot->params, index, name);
}

static inline bool xl6XhttpQuerySnapshotMatchValueBytes(const XL6XhttpQuerySnapshot* snapshot,
    int64 index, xbytesview name, xbytesview value)
{
    return xl6XhttpQueryMatchValueBytes(snapshot->params, index, name, value);
}

static inline bool xl6XhttpQuerySnapshotHasValueAt(const XL6XhttpQuerySnapshot* snapshot,
    int64 index)
{
    return xl6XhttpQueryHasValueAt(snapshot->params, index);
}

static inline void xl6XhttpQuerySnapshotAtInto(const XL6XhttpQuerySnapshot* snapshot,
    size_t index, void* output, size_t capacity, XL6XhttpQueryFieldInfo* info)
{
    xl6XhttpQueryParamsAtInto(snapshot->params, index, output, capacity, info);
}

static inline int xl6XhttpQuerySnapshotTextAt(const XL6XhttpQuerySnapshot* snapshot, size_t index,
    int* state, xstrview* name, xstrview* value)
{
    return xl6XhttpQueryParamsTextAt(snapshot->params, index, state, name, value);
}

static inline int xl6XhttpQuerySnapshotText(const XL6XhttpQuerySnapshot* snapshot,
    int* state, xstrview* name, xstrview* value)
{
    return xl6XhttpQueryParamsTextAt(snapshot->params, snapshot->index, state, name, value);
}

static inline int xl6XhttpQuerySnapshotBytes(const XL6XhttpQuerySnapshot* snapshot,
    int* state, xbytesview* name, xbytesview* value)
{
    return xl6XhttpQueryParamsAt(snapshot->params, snapshot->index, state, name, value);
}

static inline void xl6XhttpQuerySnapshotAdvance(XL6XhttpQuerySnapshot* snapshot)
{
    if (snapshot->index < xrtQueryParamsCount(snapshot->params)) ++snapshot->index;
}

static inline void xl6XhttpQuerySnapshotNextInto(XL6XhttpQuerySnapshot* snapshot,
    void* output, size_t capacity, XL6XhttpQueryFieldInfo* info)
{
    xl6XhttpQueryParamsAtInto(snapshot->params, snapshot->index, output, capacity, info);
    if (info->Written) ++snapshot->index;
}

#endif
