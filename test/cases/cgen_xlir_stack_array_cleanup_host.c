/* Each run schedules the next batch. The runtime detaches only one batch
 * per safe point, so this exercises real boundaries without rewriting C. */
#include <assert.h>
#include <stdio.h>
#include <__xl_runtime/xrt_decl.h>
#include <__xl_runtime/xruntime_decl.h>
#include <__xl_runtime/xl6_deferred_cleanup.h>
#include "cgen_xlir_stack_array_cleanup.c"

#ifdef NDEBUG
#error This host requires assertions
#endif

static unsigned calls, stop;
static bool diagnose;
static bool drain(void);
static XL6_DeferredCleanupV1 work={.Run=drain};

static bool drain(void)
{
    if (++calls<stop) {
        xl6DeferredCleanupScheduleV1(&work);
        return true;
    }
    if (diagnose) xrtSetErrorKind(XERR_ARGUMENT);
    return false;
}

int main(void)
{
    /* Two insertions, count, two item reads, then the iterator drop.
     * Catch returns the negative sum of the already committed prefix. */
    const int64_t expected[]={0,0,-2,-7};
    for (unsigned mode=0;mode<2;++mode) {
        diagnose=mode!=0;
        for (stop=3;stop<=6;++stop) {
            for (unsigned path=0;path<3;++path) {
                calls=0;
                xl6DeferredCleanupScheduleV1(&work);
                int64_t got;
                if (path==0) got=xlir_fn_1();
                else if (path==1) {
                    xlir_result_i64 result=xlir_fn_2();
                    assert(result.ok);
                    got=result.value;
                } else got=xlir_fn_3(0);
                assert(calls==stop && got==expected[stop-3] && !xrtGetError());
            }
        }
    }
    puts("Stack array cleanup prefixes passed");
    return 0;
}
