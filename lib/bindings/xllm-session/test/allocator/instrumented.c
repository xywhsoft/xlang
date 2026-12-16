#include <stdlib.h>
#include "xlang_xllm_session.h"
#include "xllm_time.h"
#include "test_allocator.h"

/* Only the private, single-threaded fixture redirects the vendor's CRT calls. */
static size_t allocated, resized, released, requested, live;

static void* trackAlloc(size_t size)
{
    void* result = malloc(size);
    ++allocated;
    requested += size;
    if (result) ++live;
    return result;
}

static void* trackCalloc(size_t count, size_t size)
{
    void* result = calloc(count, size);
    ++allocated;
    requested += count * size;
    if (result) ++live;
    return result;
}

static void* trackResize(void* value, size_t size)
{
    bool fresh = !value;
    void* result = realloc(value, size);
    ++resized;
    requested += size;
    if (fresh && result) ++live;
    return result;
}

static void trackFree(void* value)
{
    if (value) {
        ++released;
        --live;
    }
    free(value);
}

#define malloc trackAlloc
#define calloc trackCalloc
#define realloc trackResize
#define free trackFree
#define XLLM_SESSION_TEST_FAULTS
#include "../../native/xllm_session.c"
#undef free
#undef realloc
#undef calloc
#undef malloc

void xl6SessionTestFail(size_t position) { xllm_session__test_alloc_fail(position); }
size_t xl6SessionTestReset(void)
{
    size_t n = xllm_session__test_alloc_count();
    xllm_session__test_alloc_reset();
    return n;
}
size_t xl6SessionTestLive(void) { return live; }

/* Single owner, no concurrent access in this fixture. Restore the live
 * count immediately after reaching the otherwise impractical boundary. */
unsigned int xl6SessionTestExchange(xllm_session_snapshot* snapshot, unsigned int count)
{
    return xrtAtomic32Exchange(&snapshot->tReferences, count, XMEMORY_ACQ_REL);
}

bool xl6SessionTestTarget(const xllm_request* target, const XL6XllmSharedMessage* message,
                          const XL6XllmSharedTools* tools, bool replaced)
{
    size_t count = replaced ? 1 : 2;
    return message->references == count && tools->references == count &&
           (target->pCancel != NULL) == !replaced &&
           (target->pbMessageBorrowed != NULL) == !replaced &&
           (target->pbToolBorrowed != NULL) == !replaced;
}
