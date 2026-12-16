/* Private single-threaded test provider. Only the XWORK implementation
 * is redirected. Leave the runtime, peers and installed package alone. */
#include "xlang_xwork.h"
#include "xllm_time.h"
#include "test_allocator.h"
#include <stdlib.h>

static size_t remaining, live, allocations, requested;
static bool armed, hit;

void xl6WorkTestFailAfter(size_t budget)
{
    armed = true;
    hit = false;
    remaining = budget;
}

bool xl6WorkTestDisarm(void) { armed = false; return hit; }
size_t xl6WorkTestLive(void) { return live; }
size_t xl6WorkTestAllocations(void) { return allocations; }
size_t xl6WorkTestRequested(void) { return requested; }

static bool reject(size_t bytes)
{
    ++allocations;
    requested += bytes;
    if (!armed) return false;
    if (remaining) {
        --remaining;
        return false;
    }
    hit = true;
    armed = false;
    return true;
}

static void* testAlloc(size_t bytes)
{
    if (reject(bytes)) return NULL;
    void* p = malloc(bytes);
    if (p) ++live;
    return p;
}

static void* testCalloc(size_t count, size_t bytes)
{
    if (reject(count * bytes)) return NULL;
    void* p = calloc(count, bytes);
    if (p) ++live;
    return p;
}

static void testFree(void* p)
{
    if (p) --live;
    free(p);
}

static void* testResize(void* p, size_t bytes)
{
    if (!bytes && p) {
        testFree(p);
        return NULL;
    }
    if (reject(bytes)) return NULL;
    bool fresh = p == NULL;
    void* next = realloc(p, bytes);
    if (next && fresh) ++live;
    return next;
}

#define malloc testAlloc
#define calloc testCalloc
#define realloc testResize
#define free testFree
#include "../../native/xwork.c"
#undef free
#undef realloc
#undef calloc
#undef malloc
