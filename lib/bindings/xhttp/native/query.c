#include "xlang_xhttp_query.h"
#include <string.h>

int xl6XhttpQueryNext(xstrview query, size_t start, int* state, size_t* next,
    xbytesview* name, xbytesview* value)
{
    xquerypair pair;
    *next = start;
    *state = xrtQueryNext(query, next, &pair);
    xl6XhttpReadPair(*state == XQUERY_NEXT_ITEM ? &pair : NULL, name, value);
    return *state == XQUERY_NEXT_ERROR ? -1 : 0;
}

int xl6XhttpQueryFind(xstrview query, xstrview key, size_t start, int* state,
    size_t* next, xbytesview* name, xbytesview* value)
{
    xquerypair pair;
    *next = start;
    *state = xrtQueryFind(query, key, next, &pair);
    xl6XhttpReadPair(*state == XQUERY_NEXT_ITEM ? &pair : NULL, name, value);
    return *state == XQUERY_NEXT_ERROR ? -1 : 0;
}

/* A nonnullable byte column stores even an empty value as a present view.
 * XRT requires an absent value to have a NULL view. Normalize the records
 * only when a bare key needs it, without copying the key/value bytes. */
static bool preparePairs(const xquerypair* pairs, size_t count,
    const xquerypair** view, xquerypair** storage)
{
    *view = pairs;
    *storage = NULL;
    if (pairs == NULL || count > SIZE_MAX / sizeof(*pairs)) return true;
    for (size_t i = 0; i < count; ++i) {
        if (pairs[i].Flags != 0 || pairs[i].Value.Size != 0 || pairs[i].Value.Data == NULL) continue;
        xquerypair* records = xrtMalloc(count * sizeof(*records));
        if (records == NULL) return false;
        memcpy(records, pairs, count * sizeof(*records));
        for (size_t j = i; j < count; ++j) {
            if (records[j].Flags == 0 && records[j].Value.Size == 0) records[j].Value.Data = NULL;
        }
        *view = records;
        *storage = records;
        break;
    }
    return true;
}

int xl6XhttpQueryRawBuild(const xquerypair* pairs, size_t count, char** result, size_t* length)
{
    *result = NULL;
    const xquerypair* view;
    xquerypair* storage;
    if (!preparePairs(pairs, count, &view, &storage)) return -1;
    *result = xrtQueryRawBuild(view, count, length);
    xrtFree(storage);
    return *result != NULL ? 0 : -1;
}

int xl6XhttpQueryBuild(const xquerypair* pairs, size_t count, char** result, size_t* length)
{
    *result = NULL;
    const xquerypair* view;
    xquerypair* storage;
    if (!preparePairs(pairs, count, &view, &storage)) return -1;
    *result = xrtQueryBuild(view, count, length);
    xrtFree(storage);
    return *result != NULL ? 0 : -1;
}

int xl6XhttpQueryRawWrite(const xquerypair* pairs, size_t count, void* output,
    size_t capacity, size_t* length)
{
    const xquerypair* view;
    xquerypair* storage;
    if (!preparePairs(pairs, count, &view, &storage)) return 0;
    bool success = xrtQueryRawWrite(view, count, output, capacity, length);
    xrtFree(storage);
    return success;
}

int xl6XhttpQueryWrite(const xquerypair* pairs, size_t count, void* output,
    size_t capacity, size_t* length)
{
    const xquerypair* view;
    xquerypair* storage;
    if (!preparePairs(pairs, count, &view, &storage)) return 0;
    bool success = xrtQueryWrite(view, count, output, capacity, length);
    xrtFree(storage);
    return success;
}
