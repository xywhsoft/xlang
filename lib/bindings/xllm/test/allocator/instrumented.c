/* Private, single-threaded test build. The installed providers do not contain
 * the test allocator or its controls. Keep the production entry point intact. */
#define XLLM_TEST_ALLOCATOR
#include "../../native/xllm.c"
#include "test_allocator.h"

static size_t remaining, live;
static bool armed, hit;
static bool observing;
static void* observed[4];
static size_t changes;

void xl6XllmTestObserve(void)
{
    for (size_t i = 0; i < 4; ++i) observed[i] = NULL;
    observing = true;
    changes = 0;
}

static size_t slot(void* p)
{
    for (size_t i = 0; i < 4; ++i) if (observed[i] == p) return i;
    return 4;
}

static void note(void* p)
{
    if (!observing || !p) return;
    ++changes;
    size_t i = slot(NULL);
    if (i < 4) observed[i] = p;
}

size_t xl6XllmTestChanges(void) { return changes; }
bool xl6XllmTestSame(const char* text) { return text && slot((void*)text) < 4; }
bool xl6XllmTestReleased(void)
{
    observing = false;
    for (size_t i = 0; i < 4; ++i) if (observed[i]) return false;
    return true;
}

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
    note(p);
    return p;
}

static void freeBlock(void* p)
{
    if (observing && p) {
        size_t i = slot(p);
        if (i < 4) observed[i] = NULL;
    }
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
    if (reject()) return NULL;
    size_t i = observing ? slot(p) : 4;
    void* newer = realloc(p, size);
    if (newer && i < 4) observed[i] = NULL;
    note(newer);
    return newer;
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
