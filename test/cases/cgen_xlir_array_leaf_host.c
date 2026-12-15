/* Exercise generated code with real deferred work and a counted foreign
 * boundary. A failed callback can report failure without a diagnostic. */
#include <assert.h>
#include <stdio.h>
#include <__xl_runtime/xrt_decl.h>
#include <__xl_runtime/xruntime_decl.h>
#include <__xl_runtime/xl6_deferred_cleanup.h>

static unsigned calls, polls, interrupt, drained, writes, counts;
static int failure;
static bool badCount;
static xtypedarray* owner;

static bool drain(void)
{
    ++drained;
    if (owner) {
        assert(writes==1 && xrtTypedArrayCount(owner)==4);
        assert(((const int64_t*)xrtTypedArrayConstData(owner))[3]==17);
        assert(xrtTypedArrayReserve(owner,4096));
    }
    if (failure==1) xrtSetErrorKind(XERR_ARGUMENT);
    return failure==0;
}
static XL6_DeferredCleanupV1 work={.Run=drain};

bool countedBegin(xl6_foreign_error_scope* scope)
{
    ++calls;
    return xl6ForeignCallBegin(scope);
}
bool countedCleanup(void)
{
    if (++polls==interrupt) xl6DeferredCleanupScheduleV1(&work);
    return xl6ErrorScopeCompleteLeafCleanupV1();
}
static void* writable(xtypedarray* array)
{
    ++writes;
    owner=array;
    return xrtTypedArrayData(array);
}
static size_t count(const xtypedarray* array)
{
    size_t n=xrtTypedArrayCount(array);
    if (++counts==2 && badCount) {
        xrtSetErrorKind(XERR_RANGE);
        xl6DeferredCleanupScheduleV1(&work);
    }
    return n;
}

#define xl6ForeignCallBegin countedBegin
#define xl6ErrorScopeCompleteLeafCleanupV1 countedCleanup
#define xrtTypedArrayData writable
#define xrtTypedArrayCount count
#include "cgen_xlir_array_leaf.c"
#undef xrtTypedArrayCount
#undef xrtTypedArrayData
#undef xl6ErrorScopeCompleteLeafCleanupV1
#undef xl6ForeignCallBegin

static void reset(void)
{
    calls=polls=drained=writes=counts=0;
    owner=NULL;
}

int main(void)
{
#ifndef XL6_TCC_JIT_DATA_IMPORTS
    /* The JIT already has a live allocator when the host starts. */
    assert(xrtMemDebugEnable(true));
    xmemdebugsnapshot before,after;
    xrtMemDebugSnapshot(&before);
#endif
    /* The first poll follows resize. The others follow the write,
     * length, indexed read, loop count and snapshot drop. The portable
     * path also calls through for the borrowed index receiver drop. */
#ifdef xlir_leaf_cleanup_head
    const unsigned total=6;
#else
    const unsigned total=7;
#endif
    for (interrupt=2;interrupt<=total;++interrupt) {
        for (failure=0;failure<=2;++failure) {
            reset();
            xlir_result_i64 r=xlir_fn_1(4,-1);
            assert(drained==1 && writes==1);
            if (!failure) {
                assert(r.ok && r.value==38 && polls==total && !xrtGetError());
#ifdef xlir_leaf_cleanup_head
                assert(calls==1);
#endif
            } else {
                assert(!r.ok && polls==interrupt);
                if (failure==1) assert(xrtErrorKind(xrtGetError())==XERR_ARGUMENT);
                else assert(!xrtGetError());
                xrtClearError();
            }
        }
    }

    /* A count can return a usable length and still fail. The first
     * diagnostic must survive the destructor, even if that also fails. */
    reset();
    interrupt=0;
    failure=1;
    badCount=true;
    xlir_result_i64 r=xlir_fn_1(4,-1);
    assert(!r.ok && drained==1 && counts==2 && writes==1 && xrtErrorKind(xrtGetError())==XERR_RANGE);
    xrtClearError();
    badCount=false;

    reset();
    interrupt=2;
    r=xlir_fn_2(4);
    assert(!r.ok && drained==1 && xrtErrorKind(xrtGetError())==XERR_ARGUMENT);
    assert(xrtErrorLine(xrtGetError())==17 && xrtErrorColumn(xrtGetError())==27);
    xrtClearError();

    reset();
    interrupt=0;
    failure=0;
    xrtSetErrorKind(XERR_STATE);
    const xerror* ambient=xrtGetError();
    r=xlir_fn_1(4,-1);
    assert(r.ok && r.value==38 && xrtGetError()==ambient && calls>=5);
    xrtClearError();

    const int64_t indices[]={INT64_MIN,-5,4,INT64_MAX};
    for (size_t i=0;i<sizeof(indices)/sizeof(indices[0]);++i) {
        reset();
        r=xlir_fn_1(4,indices[i]);
        assert(!r.ok && !writes && xrtErrorKind(xrtGetError())==XERR_RANGE);
        xrtClearError();
    }
#ifndef XL6_TCC_JIT_DATA_IMPORTS
    xrtMemDebugSnapshot(&after);
    assert(before.LiveCount==after.LiveCount && before.LiveBytes==after.LiveBytes);
    assert(before.InvalidFreeCount==after.InvalidFreeCount && before.DoubleFreeCount==after.DoubleFreeCount);
#endif
    puts("Private integer array access and cleanup checks passed");
    return 0;
}
