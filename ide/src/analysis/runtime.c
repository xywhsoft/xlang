/* The standalone analysis process owns exactly one compiler XRT implementation.
 * This file must never be linked into the XGE-owned IDE process. */
#define XRT_IMPLEMENTATION
#if defined(XLS_RUNTIME_PAGE_SPANS)
#include "xrt-span-impl.h"
#else
#include <xrt.h>
#endif
#include "analysis/pool_idle.h"
#include "analysis/runtime_heap.h"
#include "runtime_heap.inc"

int xlsRuntimeTaskPoolIdle(xtaskpool* pool)
{
    if(!pool || !__xrtTaskPoolEnter(pool,false))return 0;
    int idle=0;
    if(xrtMutexLock(&pool->Lock)) {
        idle=__xrtTaskPoolIdleLocked(pool);
        xrtMutexUnlock(&pool->Lock);
    }
    __xrtTaskPoolLeave(pool);return idle;
}
