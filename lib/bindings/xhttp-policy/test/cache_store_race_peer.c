#define XRT_MODULE_THREAD
#define XRT_MODULE_EVENT
#include "cache_store_race.h"
#include <stdlib.h>

typedef struct ReplaceAttempt {
    xevent* Gate;
    xhttpcache* Cache;
    const xhttpcacherecord* Expected;
    xhttpcacherecord* Replacement;
} ReplaceAttempt;

static int32 replaceAfterGate(void* raw)
{
    const ReplaceAttempt* attempt = raw;
    if (xrtEventWaitFor(attempt->Gate, 3000) != XWAIT_OK) return XHTTP_CACHE_PUT_ERROR;
    return xrtHttpCacheReplace(attempt->Cache, attempt->Expected, attempt->Replacement);
}

bool xhttpPolicyTestReplaceRace(xhttpcache* cache, const xhttpcacherecord* expected,
    xhttpcacherecord* first, xhttpcacherecord* second)
{
    xevent gate;
    if (!xrtEventInit(&gate, true, false)) return false;
    ReplaceAttempt left = {&gate, cache, expected, first};
    ReplaceAttempt right = {&gate, cache, expected, second};
    xthread* threads[2] = {xrtThreadCreate(replaceAfterGate, &left, 0), xrtThreadCreate(replaceAfterGate, &right, 0)};
    bool success = xrtEventSet(&gate);
    int32 outcomes[2] = {XHTTP_CACHE_PUT_ERROR, XHTTP_CACHE_PUT_ERROR};
    for (size_t i = 0; i < 2; ++i) {
        if (!threads[i]) continue;
        if (xrtThreadWait(threads[i]) != XWAIT_OK) abort();
        outcomes[i] = xrtThreadExitCode(threads[i]);
        xrtThreadDestroy(threads[i]);
    }
    if (!xrtEventUnit(&gate)) return false;
    return success && ((outcomes[0] == XHTTP_CACHE_PUT_REPLACED && outcomes[1] == XHTTP_CACHE_PUT_CONFLICT) ||
                       (outcomes[1] == XHTTP_CACHE_PUT_REPLACED && outcomes[0] == XHTTP_CACHE_PUT_CONFLICT));
}
