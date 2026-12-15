/* Private, single-threaded test build. The installed providers do not contain
 * the test allocator or its controls. Keep the production entry point intact. */
#define XLLM_TEST_ALLOCATOR
#include "../../native/xllm.c"
#include "test_allocator.h"

static size_t remaining, live;
static bool armed, hit;

static bool reject(void)
{
    if (!armed) return false;
    if (remaining) {
        --remaining;
        return false;
    }
    armed = false;
    hit = true;
    return true;
}

static void* allocateBlock(size_t size)
{
    if (reject()) return NULL;
    void* p = malloc(size);
    if (p) ++live;
    return p;
}

static void freeBlock(void* p)
{
    if (p) --live;
    free(p);
}

static void* resizeBlock(void* p, size_t size)
{
    if (!p) return allocateBlock(size);
    if (!size) {
        freeBlock(p);
        return NULL;
    }
    return reject() ? NULL : realloc(p, size);
}

void xl6XllmTestInstall(void)
{
    const xllm_allocator allocator = {allocateBlock, resizeBlock, freeBlock};
    xllm__set_allocator(&allocator);
}

void xl6XllmTestFailAfter(size_t count)
{
    remaining = count;
    armed = true;
    hit = false;
}

bool xl6XllmTestDisarm(void)
{
    armed = false;
    return hit;
}

size_t xl6XllmTestLive(void) { return live; }
void xl6XllmTestReset(void) { xllm__set_allocator(NULL); }
