#include "query_reference.h"
#include <string.h>

void queryHeap(QueryHeap* output)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *output = (QueryHeap){snapshot.AllocCount, snapshot.ReallocCount};
}

static bool matches(xstrview field, const char* text)
{
    return field.Size == strlen(text) && (!field.Size ||
        (xrtUtf8Valid(field, NULL) && !memcmp(field.Data, text, field.Size)));
}

static bool checkPairs(const xqueryparams* params)
{
    static const char* const names[] = {"fruit", "flag", "tag", "fruit"};
    static const char* const values[] = {"apple", NULL, "", "pear"};
    xquerypair pair;
    for (size_t i = 0; i < 4; ++i) {
        if (!xrtQueryParamsAt(params, i, &pair) || !matches(pair.Key, names[i]) ||
            !!(pair.Flags & XQUERY_HAS_VALUE) != (values[i] != NULL) ||
            (values[i] && !matches(pair.Value, values[i]))) return false;
    }
    return !xrtQueryParamsAt(params, 4, &pair);
}

bool queryReference(const xqueryparams* params, bool snapshot, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        xqueryparams* copy = snapshot ? xrtQueryParamsClone(params) : NULL;
        if (snapshot && !copy) return false;
        bool ok = checkPairs(snapshot ? copy : params);
        if (copy) xrtQueryParamsDestroy(copy);
        if (!ok) return false;
    }
    return true;
}

bool queryFlagsReference(const xqueryparams* params, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        size_t bare = 0;
        size_t size = xrtQueryParamsCount(params);
        for (size_t index = 0; index < size; ++index) {
            xquerypair pair;
            if (!xrtQueryParamsAt(params, index, &pair)) return false;
            if (!(pair.Flags & XQUERY_HAS_VALUE)) ++bare;
        }
        if (bare != 1) return false;
    }
    return true;
}

bool queryIndexReference(const xqueryparams* params, size_t count)
{
    xstrview name = {"fruit", 5};
    for (size_t i = 0; i < count; ++i) {
        size_t next = 0;
        xquerypair pair;
        if (xrtQueryParamsFind(params, name, &next, &pair) != XQUERY_NEXT_ITEM || next != 1 ||
            xrtQueryParamsFind(params, name, &next, &pair) != XQUERY_NEXT_ITEM || next != 4 ||
            xrtQueryParamsFind(params, name, &next, &pair) != XQUERY_NEXT_END) return false;
    }
    return true;
}

bool queryValueCheck(const void* output, size_t capacity, size_t size, size_t next)
{
    if (!output || size > capacity) return false;
    return (next == 1 && size == 5 && !memcmp(output, "apple", 5)) ||
           (next == 4 && size == 4 && !memcmp(output, "pear", 4));
}

bool queryValueReference(const xqueryparams* params, void* output, size_t capacity, size_t count)
{
    xstrview name = xrtStrView("fruit");
    for (size_t i = 0; i < count; ++i) {
        size_t next = 0;
        xquerypair pair;
        for (int item = 0; item < 2; ++item) {
            if (xrtQueryParamsFind(params, name, &next, &pair) != XQUERY_NEXT_ITEM ||
                    !(pair.Flags & XQUERY_HAS_VALUE) || pair.Value.Size > capacity)
                return false;
            if (pair.Value.Size) memcpy(output, pair.Value.Data, pair.Value.Size);
            if (next != (item ? 4 : 1) || !queryValueCheck(output, capacity, pair.Value.Size, next))
                return false;
        }
        if (xrtQueryParamsFind(params, name, &next, &pair) != XQUERY_NEXT_END)
            return false;
    }
    return true;
}

bool queryBufferCheck(const void* storage, size_t capacity, size_t nameSize,
    size_t valueSize, bool hasValue, size_t index)
{
    static const char* const names[] = {"fruit", "flag", "tag", "fruit"};
    static const char* const values[] = {"apple", NULL, "", "pear"};
    if (index >= 4 || !storage || nameSize > capacity || valueSize > capacity - nameSize)
        return false;
    const char* buffer = storage;
    return nameSize == strlen(names[index]) && !memcmp(buffer, names[index], nameSize) &&
        hasValue == (values[index] != NULL) &&
        valueSize == (hasValue ? strlen(values[index]) : 0) &&
        (!valueSize || !memcmp(buffer + nameSize, values[index], valueSize));
}

static bool checkBuffered(const xqueryparams* input, void* storage, size_t capacity)
{
    size_t j = 0;
    xquerypair pair;
    while (xrtQueryParamsAt(input, j, &pair)) {
        bool hasValue = (pair.Flags & XQUERY_HAS_VALUE) != 0;
        size_t valueSize = hasValue ? pair.Value.Size : 0;
        if (pair.Key.Size > capacity || valueSize > capacity - pair.Key.Size) break;
        if (pair.Key.Size) memcpy(storage, pair.Key.Data, pair.Key.Size);
        if (valueSize) memcpy((char*)storage + pair.Key.Size, pair.Value.Data, valueSize);
        if (!queryBufferCheck(storage, capacity, pair.Key.Size, valueSize, hasValue, j)) break;
        ++j;
    }
    return j == 4 && !xrtQueryParamsAt(input, j, &pair);
}

bool queryBufferReference(const xqueryparams* params, bool snapshot,
    void* storage, size_t capacity, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        xqueryparams* copy = snapshot ? xrtQueryParamsClone(params) : NULL;
        if (snapshot && !copy) return false;
        const xqueryparams* input = snapshot ? copy : params;
        bool ok = checkBuffered(input, storage, capacity);
        if (copy) xrtQueryParamsDestroy(copy);
        if (!ok) return false;
    }
    return true;
}

bool queryReuseReference(const xqueryparams* params, xqueryparams* scratch,
    void* storage, size_t capacity, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        size_t size = xrtQueryParamsCount(params);
        xrtQueryParamsClear(scratch);
        if (!xrtQueryParamsReserve(scratch, size, xrtQueryParamsBytes(params))) return false;
        for (size_t j = 0; j < size; ++j) {
            xquerypair pair;
            if (!xrtQueryParamsAt(params, j, &pair) ||
                !xrtQueryParamsAppendPair(scratch, pair)) return false;
        }
        if (!checkBuffered(scratch, storage, capacity)) return false;
    }
    return true;
}
