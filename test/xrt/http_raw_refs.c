/* Isolate descriptor allocation and reference ownership from the HTTP transport.
 * The Python test includes the production send and rollback functions below. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef int xerror, xhttpconn, xnetresult;
typedef unsigned uint32;
typedef int64_t int64;
typedef uint64_t uint64;
enum { XNET_RESULT_OK = 0, XNET_RESULT_ERROR = -1, XERR_RANGE = 1 };
enum { NORMAL, FAIL_ALLOC, FAIL_READ, FAIL_RETAIN, REJECT_SEND };
enum { PARTS = 12 };

typedef struct { int index, refs, size; } xvalue;
typedef struct { int Size; } xbytesview;
typedef struct {
    const void* Data;
    size_t Size;
    void (*Release)(void*, const void*, size_t);
    void* Context;
} xnetref;

static xvalue parts[PARTS], array;
static xerror error;
static int mode, allocations, frees, releases, issued, sends;
static xnetref pending[PARTS];
static size_t queued;

static xerror* xrtTakeError(void)
{
    static xerror saved;
    saved = error;
    error = 0;
    return saved ? &saved : NULL;
}

static void xrtSetErrorTake(xerror* saved) { error = *saved; }
static xerror* xrtGetError(void) { return error ? &error : NULL; }
static void xrtSetErrorKind(int kind) { error = kind; }

static void* xrtMalloc(size_t size)
{
    ++allocations;
    if (mode == FAIL_ALLOC) {
        error = 9;
        return NULL;
    }
    return malloc(size);
}

static void xrtFree(void* p) { ++frees; free(p); }
static int64 xl6ArrayErasedSizeV1(const xvalue* value) { return value->size; }

static xvalue* xl6ArrayErasedReadV1(const xvalue* value, int64 index)
{
    assert(index >= 0 && index < value->size);
    if (mode == FAIL_READ && index == 11) {
        error = 8;
        return NULL;
    }
    ++parts[index].refs;
    return &parts[index];
}

static void xrtValueRelease(xvalue* value)
{
    assert(value->refs > 0);
    --value->refs;
}

static bool xrtValueGetBytes(xvalue* value, xbytesview* view)
{
    view->Size = value->size;
    return true;
}

static void release(void* owner, const void* data, size_t size)
{
    assert(owner == data && size == 1);
    xrtValueRelease(owner);
    ++releases;
}

static bool xl6NetRefFromBytesV1(xvalue* value, xnetref* ref)
{
    if (mode == FAIL_RETAIN && value->index == 10) {
        error = 7;
        return false;
    }
    assert(value->size == 1);
    ++value->refs;
    ++issued;
    *ref = (xnetref){value, 1, release, value};
    return true;
}

static int xrtHttpConnRespondRawRefs(xhttpconn* conn, const xnetref* refs, size_t count, uint32 flags)
{
    (void)conn;
    ++sends;
    size_t next = 0;
    for (int i = 0; i < PARTS; ++i) {
        if (!parts[i].size) continue;
        assert(next < count && refs[next].Data == &parts[i]);
        ++next;
    }
    assert(next == count);
    if (flags || !count) {
        error = 6;
        return XNET_RESULT_ERROR;
    }
    queued = count;
    memcpy(pending, refs, count * sizeof(*refs));
    return XNET_RESULT_OK;
}

#include "response_vectors.inc"

static void check(int mask)
{
    int count = 0;
    for (int i = 0; i < PARTS; ++i) {
        parts[i] = (xvalue){i, 0, (mask >> i) & 1};
        count += parts[i].size;
    }
    error = allocations = frees = releases = issued = sends = 0;
    queued = 0;
    int result = xl6HttpRawRefs(NULL, &array, mode == REJECT_SEND);
    bool failedGrowth = mode == FAIL_ALLOC && count > 8;
    bool failedRead = mode == FAIL_READ;
    bool failedRetain = mode == FAIL_RETAIN && parts[10].size;
    int expected = failedGrowth ? 9 : failedRead ? 8 : failedRetain ? 7 :
                   mode == REJECT_SEND || !count ? 6 : 0;
    assert(error == expected);
    assert(result == (expected ? XNET_RESULT_ERROR : XNET_RESULT_OK));
    if (mode == NORMAL || mode == FAIL_ALLOC) assert(allocations == (count > 8));
    if (failedGrowth) assert(issued == 8 && releases == 8);
    assert(sends == !(failedGrowth || failedRead || failedRetain));
    assert(allocations == frees + failedGrowth);
    if (!expected) {
        assert(issued == count && releases == 0);
        for (size_t i = 0; i < queued; ++i)
            pending[i].Release(pending[i].Context, pending[i].Data, pending[i].Size);
    }
    assert(issued == releases);
    for (int i = 0; i < PARTS; ++i) assert(parts[i].refs == 0);
}

int main(void)
{
    array.size = PARTS;
    for (mode = NORMAL; mode <= REJECT_SEND; ++mode)
        for (int mask = 0; mask < (1 << PARTS); ++mask) check(mask);
    return 0;
}
