/* Include the actual benchmark module so a failed scope entry can be
 * injected on the second trip around the same native output call. */
/* This external host links the runtime DLL through xl.def. TinyCC needs
 * dllimport on data as well as the runtime header's function declarations. */
#if defined(_WIN32) && defined(__TINYC__) && !defined(XL6_FOREIGN_API)
#define XL6_FOREIGN_API __declspec(dllimport)
#endif
#include <assert.h>
#include <stdio.h>
#include <__xl_runtime/xrt_decl.h>
#include <__xl_runtime/xruntime_decl.h>
#include <__xl_runtime/xl6_deferred_cleanup.h>
#include "reference.h"

#ifdef NDEBUG
#error This test needs assertions enabled
#endif

static unsigned entries, producers, drops, failEntry, failCleanup, drained;
static bool diagnostic;
static void* payload;

static bool failDeferred(void)
{
    ++drained;
    if (diagnostic) xrtSetErrorKind(XERR_ARGUMENT);
    return false;
}
static XL6_DeferredCleanupV1 work = {.Run=failDeferred};

bool checkedBegin(xl6_foreign_error_scope* scope)
{
    if (++entries!=failEntry) return xl6ForeignCallBegin(scope);
    if (diagnostic) xrtSetErrorKind(XERR_ARGUMENT);
    return false;
}

static int track(int status, char** data)
{
    assert(!status && !payload && *data);
    payload=*data;
    if (++producers==failCleanup) xl6DeferredCleanupScheduleV1(&work);
    return status;
}

static int makeText(int64_t seed, char** data, size_t* size)
{
    return track(core_perf_text(seed,data,size),data);
}

static int makeBytes(int64_t seed, char** data, size_t* size)
{
    return track(core_perf_bytes(seed,data,size),data);
}

void checkedFree(void* data)
{
    if (data) {
        assert(data==payload);
        payload=NULL;
        ++drops;
    }
    xrtFree(data);
}

#define core_perf_text makeText
#define core_perf_bytes makeBytes
#define xl6ForeignCallBegin checkedBegin
#define xrtFree checkedFree
#include "workload.c"
#undef xrtFree
#undef xl6ForeignCallBegin
#undef core_perf_bytes
#undef core_perf_text

int main(void)
{
    assert(xrtMemDebugEnable(true));
    for (int workload=1;workload<=2;++workload) {
        int64_t expected=core_perf_reference(workload,3,37);
        unsigned calls=workload==1 ? 1 : 3;
        for (unsigned at=1;at<=calls;++at) {
            for (unsigned scenario=0;scenario<5;++scenario) {
                entries=producers=drops=drained=0;
                failEntry=scenario==1 || scenario==2 ? at : 0;
                failCleanup=scenario>=3 ? at : 0;
                diagnostic=scenario==2 || scenario==4;
                xmemdebugsnapshot before,after;
                xrtMemDebugSnapshot(&before);
                xlir_result_i64 result=xlir_fn_8(workload,3,37);
                assert(result.ok==(scenario==0));
                if (result.ok) assert(result.value==expected);
                assert(entries==(scenario ? at : calls));
                assert(producers==entries-(failEntry!=0));
                assert(drained==(failCleanup!=0) && drops==producers && !payload);
                if (diagnostic) assert(xrtErrorKind(xrtGetError())==XERR_ARGUMENT);
                else assert(!xrtGetError());
                xrtClearError();
                xrtMemDebugSnapshot(&after);
                assert(before.LiveBytes==after.LiveBytes && before.LiveCount==after.LiveCount);
                assert(before.InvalidFreeCount==after.InvalidFreeCount);
                assert(before.DoubleFreeCount==after.DoubleFreeCount);
            }
        }
    }
    puts("core native ownership ok");
    return 0;
}
