/* Include the emitted C for cgen_xlir_array_extent_loop.xl. Intercept the
 * actual method and both empty-queue polls without replacing their logic. */
#include <assert.h>
#include <stdio.h>
#include <__xl_runtime/xrt_decl.h>
#include <__xl_runtime/xruntime_decl.h>
#include <__xl_runtime/xl6_array_methods.h>
#include <__xl_runtime/xl6_array_erased.h>
#include <__xl_runtime/xl6_collection_count.h>
#include <__xl_runtime/xl6_deferred_cleanup.h>

static unsigned reads, polls, at, drained, clones;
static bool failRead, failCleanup;
static xtypedarray* live;
static unsigned creates, drops, missing;
static bool watchItems, watchPasses, reading, appending, relocate;
static unsigned typedCounts;
static bool watchExtents;
static xtypedarray* create(const xrttype* type)
{
    assert(!live && type==xrtTypeInt64());
    live=xrtTypedArrayCreate(type);
    if (live) ++creates;
    return live;
}
static void destroy(xtypedarray* array)
{
    assert(live && live==array);
    live=NULL;
    ++drops;
    xrtTypedArrayDestroy(array);
}
static void* writable(xtypedarray* array)
{
    assert(live==array);
    if (missing==2) xrtSetErrorKind(XERR_ARGUMENT);
    return missing ? NULL : xrtTypedArrayData(array);
}
static const void* readable(const xtypedarray* array)
{
    assert(live==array);
    reading=true;
    return xrtTypedArrayConstData(array);
}
static int64_t observe(int64_t value)
{
    ++reads;
    if (failRead) xrtSetErrorKind(XERR_RANGE);
    return value;
}
static int64_t count(const xvalue* array) { return observe(xl6CollectionCountV1(array)); }
static int64_t capacity(const xvalue* array) { return observe(xl6ArrayMethodCapacityV1(array)); }
static size_t typedCount(const xtypedarray* array)
{
    ++typedCounts;
    size_t n=xrtTypedArrayCount(array);
    return watchExtents ? (size_t)observe((int64_t)n) : n;
}
static size_t typedCapacity(const xtypedarray* array)
{
    size_t n=xrtTypedArrayCapacity(array);
    return watchExtents ? (size_t)observe((int64_t)n) : n;
}
static bool run(void)
{
    ++drained;
    if (watchPasses) {
        assert(live && reading && polls==at && xrtTypedArrayCount(live)==7);
        const int64_t* items=xrtTypedArrayConstData(live);
        assert(items[0]==(at<=7 ? 1 : 28) && items[6]==7);
        assert(xrtTypedArrayReserve(live,4096));
    }
    if (watchItems) {
        assert(live && polls==at && reading==(at>7));
        size_t size=appending && !reading ? at : 7;
        assert(xrtTypedArrayCount(live)==size);
        const int64_t* items=xrtTypedArrayConstData(live);
        for (unsigned i=0;i<size;++i) assert(items[i]==(i<at ? (int64_t)i+1 : 0));
        if (relocate) assert(xrtTypedArrayReserve(live,4096));
    }
    if (failCleanup) xrtSetErrorKind(XERR_ARGUMENT);
    return !failCleanup;
}
static XL6_DeferredCleanupV1 work={.Run=run};
static void poll(void)
{
    bool active=watchPasses ? reading : (watchItems ? live!=NULL : reads!=0);
    if (active && ++polls==at) xl6DeferredCleanupScheduleV1(&work);
}

static xvalue* snapshot(const xvalue* array)
{
    ++clones;
    return xl6ValueCloneV1(array);
}

#define xl6ValueCloneV1 snapshot
#define xl6CollectionCountV1 count
#define xl6ArrayMethodCapacityV1 capacity
#define xrtTypedArrayCreate create
#define xrtTypedArrayDestroy destroy
#define xrtTypedArrayCount typedCount
#define xrtTypedArrayCapacity typedCapacity
#define xrtTypedArrayData writable
#define xrtTypedArrayConstData readable
#define __atomic_load_n(p,order) (poll(),__atomic_load_n((p),(order)))
#include "cgen_xlir_array_extent_loop.c"
#undef __atomic_load_n
#undef xrtTypedArrayConstData
#undef xrtTypedArrayData
#undef xrtTypedArrayCount
#undef xrtTypedArrayCapacity
#undef xrtTypedArrayDestroy
#undef xrtTypedArrayCreate
#undef xl6ArrayMethodCapacityV1
#undef xl6CollectionCountV1
#undef xl6ValueCloneV1

int main(void)
{
    assert(xrtMemDebugEnable(true));
    xmemdebugsnapshot before,after;
    xrtMemDebugSnapshot(&before);
    watchExtents=true;
    for (int path=0;path<4;++path) {
        int cap=path%2;
        xlir_result_i64 (*measure)(int64_t,int64_t)=path<2 ?
            (cap ? xlir_fn_2 : xlir_fn_1) : (cap ? xlir_fn_17 : xlir_fn_16);
        unsigned entered=creates;
        reads=polls=at=0;
        failRead=true;
        xlir_result_i64 r=measure(8,0);
        assert(r.ok && !r.value && !reads);
        r=measure(8,7);
        assert(!r.ok && reads==1 && xrtErrorKind(xrtGetError())==XERR_RANGE);
        xrtClearError();
        failRead=false;
        r=measure(8,1);
        assert(r.ok && r.value>=8);
        int64_t expected=7*r.value+21;
        reads=polls=0;
        r=measure(8,7);
        assert(r.ok && r.value==expected);
#ifdef xlir_leaf_cleanup_head
        assert(reads==1 && polls==6u*(1+cap));
        for (at=1;at<=6u*(1+cap);++at) {
            for (int fail=0;fail<=1;++fail) {
                reads=polls=drained=0;
                failCleanup=fail!=0;
                r=measure(8,7);
                assert(drained==1 && reads==(cap && !(at%2) ? 1u : 2u));
                if (fail) {
                    assert(!r.ok && polls==at && xrtErrorKind(xrtGetError())==XERR_ARGUMENT);
                    xrtClearError();
                } else assert(r.ok && r.value==expected && !xrtGetError());
            }
        }
        failCleanup=false;
        at=0;
#else
        assert(reads==7);
#endif
        assert(!live && creates==drops && (creates!=entered)==(path<2));
    }
    watchExtents=false;
    creates=drops=0;
    reads=0;
    xlir_result_i64 r=xlir_fn_3(7);
    assert(r.ok && r.value==18 && reads==7);
    reads=typedCounts=0;
    r=xlir_fn_5(7);
    assert(r.ok && r.value==21 && typedCounts==7 && !reads);
    assert(creates==1 && drops==1 && !live);
    creates=drops=0;
    reads=0;
    r=xlir_fn_6(7);
    assert(r.ok && r.value==42);
#ifdef xlir_leaf_cleanup_head
    assert(reads==4);
#else
    assert(reads==28);
#endif
    clones=0;
    r=xlir_fn_8(8);
    assert(r.ok && r.value==72 && clones==0);
    r=xlir_fn_8(0);
    assert(r.ok && !r.value && clones==0);
    r=xlir_fn_9(9);
    assert(r.ok && r.value==18 && clones==1);
    r=xlir_fn_10(9);
    assert(r.ok && r.value==9 && clones==2);
    assert(creates==2 && drops==2 && !live);
    r=xlir_fn_11(0,0);
    assert(r.ok && !r.value && creates==3 && drops==3);
    r=xlir_fn_12(8,-1);
    assert(r.ok && r.value==46 && creates==4 && drops==4);
    for (unsigned error=0;error<5;++error) {
        r=error==0 ? xlir_fn_11(-1,0) : error==1 ? xlir_fn_11(3,4) :
          error==2 ? xlir_fn_11(0,1) : xlir_fn_12(8,error==3 ? INT64_MIN : 8);
        assert(!r.ok && !live && xrtErrorKind(xrtGetError())==XERR_RANGE);
        xrtClearError();
    }
    for (missing=1;missing<=2;++missing) {
        r=xlir_fn_11(7,7);
        assert(!r.ok && !live && xrtErrorKind(xrtGetError())==(missing==1 ? XERR_STATE : XERR_ARGUMENT));
        xrtClearError();
    }
    missing=0;
#ifdef xlir_leaf_cleanup_head
    watchItems=true;
    for (unsigned growth=0;growth<2;++growth) for (at=1;at<=14;++at) {
        appending=growth!=0;
        for (unsigned fail=0;fail<=1;++fail) {
            polls=drained=0;
            reading=false;
            failCleanup=fail!=0;
            r=appending ? xlir_fn_13(7,1) : xlir_fn_11(7,7);
            assert(drained==1 && !live);
            if (fail) {
                assert(!r.ok && xrtErrorKind(xrtGetError())==XERR_ARGUMENT);
                xrtClearError();
            } else assert(r.ok && r.value==28 && !xrtGetError());
        }
    }
    // An interrupted private builder must reacquire the data after a
    // callback relocates it, even if no traversal follows the writes.
    relocate=true;
    for (unsigned growth=0;growth<2;++growth) for (at=1;at<=7;++at) {
        appending=growth!=0;
        for (unsigned fail=0;fail<=1;++fail) {
            unsigned entered=creates;
            polls=drained=0;
            reading=false;
            failCleanup=fail!=0;
            r=appending ? xlir_fn_15(7) : xlir_fn_14(7,7);
            assert(drained==1 && !live && creates==entered+1 && creates==drops);
            if (fail) {
                assert(!r.ok && xrtErrorKind(xrtGetError())==XERR_ARGUMENT);
                xrtClearError();
            } else assert(r.ok && r.value==(growth ? 8 : 7) && !xrtGetError());
        }
    }
    watchItems=failCleanup=relocate=false;
    watchPasses=true;
    for (at=1;at<=14;++at) for (unsigned fail=0;fail<=1;++fail) {
        polls=drained=0;
        reading=false;
        failCleanup=fail!=0;
        r=xlir_fn_19(7);
        assert(drained==1 && !live && creates==drops);
        if (fail) {
            assert(!r.ok && xrtErrorKind(xrtGetError())==XERR_ARGUMENT);
            xrtClearError();
        } else assert(r.ok && r.value==193 && !xrtGetError());
    }
    watchPasses=failCleanup=false;
    at=0;
#endif
    // Both snapshots must borrow or both must clone. Moving and
    // shrinking the storage between passes must refresh the view.
    clones=0;
    for (unsigned grow=0;grow<2;++grow) for (unsigned point=0;;++point) {
        unsigned entered=creates;
        assert(point<8 && xrtMemDebugFailAfter(point));
        r=grow ? xlir_fn_20(7) : xlir_fn_19(7);
        bool failed=xrtMemDebugFailTriggered();
        xrtMemDebugFailClear();
        assert(!clones && !live && creates==drops);
        if (!failed) {
            assert(point==(grow ? 3u : 2u) && creates==entered+1);
            assert(r.ok && r.value==(grow ? 30 : 193));
            break;
        }
        assert(!r.ok && xrtErrorKind(xrtGetError())==XERR_MEMORY);
        xrtClearError();
    }
    r=xlir_fn_21(7);
    assert(r.ok && r.value==113 && clones==2);
    r=xlir_fn_22(7);
    assert(r.ok && r.value==37 && clones==4);
    unsigned prior=creates;
    r=xlir_fn_23(7);
    assert(r.ok && r.value==24 && clones==6 && creates==prior+1 && creates==drops);
    for (unsigned growth=0;growth<2;++growth) for (unsigned point=0;;++point) {
        assert(point<32 && xrtMemDebugFailAfter(point));
        r=growth ? xlir_fn_13(513,3) : xlir_fn_11(513,513);
        bool failed=xrtMemDebugFailTriggered();
        xrtMemDebugFailClear();
        assert(!live && creates==drops);
        if (!failed) {
            assert(point && r.ok && r.value==(growth ? 395544 : 131841));
            printf("Private typed array %s balanced at %u allocation failures\n",
                growth ? "append" : "resize",point);
            break;
        }
        assert(!r.ok && xrtErrorKind(xrtGetError())==XERR_MEMORY);
        xrtClearError();
    }
    r=xlir_fn_14(7,INT64_MAX);
    assert(!r.ok && !live && xrtErrorKind(xrtGetError())==XERR_RANGE);
    xrtClearError();
    // Size methods alone also qualify. Keep the checked range error
    // and unwind the single owner when either allocation fails.
    for (unsigned path=0;path<3;++path) {
        r=path==0 ? xlir_fn_1(-1,1) : path==1 ? xlir_fn_2(-1,1) : xlir_fn_18(-1);
        assert(!r.ok && !live && creates==drops && xrtErrorKind(xrtGetError())==XERR_RANGE);
        xrtClearError();
        for (unsigned point=0;point<=2;++point) {
            unsigned entered=creates;
            assert(xrtMemDebugFailAfter(point));
            r=path==0 ? xlir_fn_1(19,1) : path==1 ? xlir_fn_2(19,1) : xlir_fn_18(19);
            bool failed=xrtMemDebugFailTriggered();
            xrtMemDebugFailClear();
            assert(!live && creates==drops && failed==(point<2));
            if (failed) {
                assert(!r.ok && xrtErrorKind(xrtGetError())==XERR_MEMORY);
                xrtClearError();
            } else {
                assert(creates==entered+1 && r.ok && (path==1 ? r.value>=19 : r.value==19));
            }
        }
    }
    for (unsigned growth=0;growth<2;++growth) for (unsigned point=0;;++point) {
        assert(point<32 && xrtMemDebugFailAfter(point));
        r=growth ? xlir_fn_15(513) : xlir_fn_14(513,513);
        bool failed=xrtMemDebugFailTriggered();
        xrtMemDebugFailClear();
        assert(!live && creates==drops);
        if (!failed) {
            assert(point==(growth ? 10u : 2u) && r.ok && r.value==(growth ? 514 : 513));
            break;
        }
        assert(!r.ok && xrtErrorKind(xrtGetError())==XERR_MEMORY);
        xrtClearError();
    }
    xrtMemDebugSnapshot(&after);
    assert(before.LiveCount==after.LiveCount && before.LiveBytes==after.LiveBytes &&
        after.AllocCount-before.AllocCount==after.FreeCount-before.FreeCount &&
        before.InvalidFreeCount==after.InvalidFreeCount && before.DoubleFreeCount==after.DoubleFreeCount &&
        before.UseAfterFreeCount==after.UseAfterFreeCount && !xrtGetError());
    puts("Array extent reads, zero trips, cleanup and escape paths balanced");
    return 0;
}
