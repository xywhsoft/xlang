/* Interpose on generated code to exercise both polls of every read and
 * distinguish a borrowed span from a per-element checked operation. */
#include <assert.h>
#include <stdio.h>
#include <__xl_runtime/xrt_decl.h>
#include <__xl_runtime/xruntime_decl.h>
#include <__xl_runtime/xl6_array_scalar_read.h>
#include <__xl_runtime/xl6_deferred_cleanup.h>

static unsigned views, reads, polls, interrupt, drained, missing, interval;
static bool failCleanup;
static bool unavailable(void)
{
    ++views;
    if (missing==2) xrtSetErrorKind(XERR_ARGUMENT);
    return missing!=0;
}
static const int64_t* view(const xvalue* owner,uint64_t type,uint64_t element,size_t* count)
{
    return unavailable() ? NULL : xl6ArrayPrivateI64DataV1(owner,type,element,count);
}
static int64_t checked(const xvalue* owner,uint64_t type,uint64_t element,int64_t index)
{
    ++reads;
    return xl6ArrayReadI64V1(owner,type,element,index);
}
static unsigned localViews;
static const void* localView(const xtypedarray* array)
{
    ++localViews;
    return unavailable() ? NULL : xrtTypedArrayConstData(array);
}
static const void* localChecked(const xtypedarray* array,size_t index)
{
    ++reads;
    return xrtTypedArrayConstGet(array,index);
}
static bool run(void)
{
    assert(polls==interrupt);
    ++drained;
    if (failCleanup) xrtSetErrorKind(XERR_ARGUMENT);
    return !failCleanup;
}
static XL6_DeferredCleanupV1 work={.Run=run};
static void poll(void)
{
    if (!views) return;
    ++polls;
    if (interval && polls%interval==0) interrupt=polls;
    if (polls==interrupt) xl6DeferredCleanupScheduleV1(&work);
}
#define xrtTypedArrayConstData localView
#define xrtTypedArrayConstGet localChecked
#define xl6ArrayReadI64V1 checked
#define xl6ArrayPrivateI64DataV1 view
#define __atomic_load_n(p,order) (poll(),__atomic_load_n((p),(order)))
#include "cgen_xlir_array_index_loop.c"
#undef __atomic_load_n
#undef xl6ArrayPrivateI64DataV1
#undef xl6ArrayReadI64V1
#undef xrtTypedArrayConstData
#undef xrtTypedArrayConstGet

static void checkUpdates(void)
{
    for (int tail=0;tail<=1;++tail) {
        xlir_result_i64 (*walk)(int64_t,int64_t)=tail ? xlir_fn_11 : xlir_fn_10;
        for (int64_t n=0;n<=9;++n) {
            // The failing read is just beyond the valid prefix, even
            // with a limit that would overflow a rounded-up loop bound.
            int64_t full=101+(tail ? -1 : 1)*n*(n+1)/2;
            views=reads=polls=0;
            xlir_result_i64 r=walk(n,INT64_MAX);
            assert(r.ok && r.value==-full && !xrtGetError());
#ifdef xlir_leaf_cleanup_head
            assert(!reads && polls==2*n);
            for (interrupt=1;interrupt<=2*n;++interrupt) {
                int64_t done=(interrupt-1)/2;
                int64_t prefix=tail ? 101-done*(2*n-done+1)/2 : 101+done*(done+1)/2;
                for (unsigned fail=0;fail<=1;++fail) {
                    views=reads=polls=drained=0;
                    failCleanup=fail!=0;
                    r=walk(n,n);
                    assert(r.ok && r.value==(fail ? -prefix : full) && !xrtGetError());
                    assert(drained==1 && reads==interrupt%2);
                }
            }
            interrupt=0;
            failCleanup=false;
            for (missing=1;missing<=2;++missing) {
                views=reads=0;
                r=walk(n,n);
                assert(r.ok && r.value==full && views==n && reads==n && !xrtGetError());
            }
            missing=0;
#endif
        }
    }
}

static void checkFolds(void)
{
    for (unsigned managed=0;managed<=1;++managed) {
        xlir_result_i64 (*walk)(int64_t)=managed ? xlir_fn_14 : xlir_fn_13;
        int64_t sums[12]={1};
        for (unsigned n=0;n<12;++n) {
            if (n) sums[n]=sums[n-1]*3+2*n;
            views=localViews=reads=polls=0;
            xlir_result_i64 r=walk(n);
            assert(r.ok && r.value==sums[n] && !xrtGetError());
#ifdef xlir_leaf_cleanup_head
            assert(views==(n!=0) && localViews==(!managed && n!=0) && !reads && polls==n);
            for (interrupt=1;interrupt<=n;++interrupt) for (unsigned fail=0;fail<=1;++fail) {
                views=reads=polls=drained=0;
                failCleanup=fail!=0;
                r=walk(n);
                assert(r.ok && r.value==(fail ? -sums[interrupt-1] : sums[n]) && !xrtGetError());
                assert(drained==1 && reads==1 && polls==(fail ? interrupt : n));
                assert(views==1u+(!fail && interrupt<n));
            }
            interrupt=0;
            failCleanup=false;
            missing=1;
            views=reads=0;
            r=walk(n);
            assert(r.ok && r.value==sums[n] && views==(n!=0) && reads==n && !xrtGetError());
            missing=0;
#endif
        }
#ifdef xlir_leaf_cleanup_head
        // Repeated interruptions cross both halves of a pair. The last
        // item never reopens a view, even if it had a pending callback.
        for (interval=1;interval<=5;++interval) {
            interrupt=views=reads=polls=drained=0;
            xlir_result_i64 r=walk(11);
            assert(r.ok && r.value==sums[11] && !xrtGetError());
            assert(polls==11 && reads==11/interval && drained==reads && views==1+10/interval);
        }
        interval=interrupt=0;
#endif
    }
#ifdef xlir_leaf_cleanup_head
    // The visible-index and multi-store loops use the ordinary scalar body.
    views=reads=polls=drained=0;
    interval=3;
    xlir_result_i64 r=xlir_fn_15(5);
    assert(r.ok && r.value==70 && drained==3 && reads==3 && polls==10 && views==5);
    interval=interrupt=0;
    // A single interrupted read must not send the whole suffix through
    // the checked getter. Cover the boundary between the two traversals.
    const unsigned positions[]={1,1024,2048,2049,4096};
    for (size_t i=0;i<sizeof(positions)/sizeof(positions[0]);++i) {
        views=reads=polls=drained=0;
        interrupt=positions[i];
        r=xlir_fn_15(2048);
        assert(r.ok && r.value==2048*2048+3*2048*2049/2 && !xrtGetError());
        assert(drained==1 && reads==1 && polls==4096 && views==2u+(interrupt%2048!=0));
    }
    interrupt=0;
#endif
}

int main(void)
{
    assert(xrtMemDebugEnable(true));
    xmemdebugsnapshot before,after;
    xrtMemDebugSnapshot(&before);
    xlir_result_i64 r=xlir_fn_1(0,INT64_MIN,0);
    assert(r.ok && !r.value && !views && !reads);
    r=xlir_fn_1(7,-7,7);
    assert(r.ok && r.value==56);
#ifdef xlir_leaf_cleanup_head
    assert(views==1 && localViews==1 && !reads && polls==14);
    // A pending read resumes with its original signed operand. Work at
    // the second poll sees the value and must not repeat the read.
    for (unsigned path=0;path<3;++path) {
        int64_t expected=path==0 ? 56 : path==1 ? 140 : 769;
        for (interrupt=1;interrupt<=14;++interrupt) {
            for (unsigned fail=0;fail<=1;++fail) {
                views=reads=polls=drained=0;
                failCleanup=fail!=0;
                r=path==0 ? xlir_fn_1(7,-7,7) : path==1 ? xlir_fn_8(7,7) : xlir_fn_5(7,7);
                assert(drained==1 && reads==(interrupt%2));
                if (fail && path==1) {
                    // The current prefix ran, but its read never contributed.
                    int64_t i=(interrupt-1)/2;
                    int64_t prefix=11*i+3*i*(i-1)/2+i+1;
                    assert(r.ok && r.value==-prefix && !xrtGetError());
                } else if (fail) {
                    assert(!r.ok && polls==interrupt && xrtErrorKind(xrtGetError())==XERR_ARGUMENT);
                    xrtClearError();
                } else assert(r.ok && r.value==expected && !xrtGetError());
            }
        }
    }
    interrupt=0;
    failCleanup=false;
    for (missing=1;missing<=2;++missing) {
        views=reads=0;
        r=xlir_fn_1(7,-7,7);
        assert(r.ok && r.value==56 && views==7 && reads==7 && !xrtGetError());
        views=reads=0;
        r=xlir_fn_6(-2,5);
        assert(r.ok && r.value==37 && views==5 && reads==5 && !xrtGetError());
    }
    missing=0;
#else
    assert(!views && reads==7);
#endif
    views=reads=polls=0;
    r=xlir_fn_8(7,INT64_MAX);
    assert(r.ok && r.value==-148 && !xrtGetError());
#ifdef xlir_leaf_cleanup_head
    assert(views==2 && !reads && polls==14);
#endif
    r=xlir_fn_5(7,INT64_MAX);
    assert(!r.ok && xrtErrorKind(xrtGetError())==XERR_RANGE);
    xrtClearError();
    r=xlir_fn_5(0,1);
    assert(!r.ok && xrtErrorKind(xrtGetError())==XERR_RANGE);
    xrtClearError();
    checkUpdates();
    checkFolds();
    for (unsigned k=0;k<6;++k) {
        int64_t index[]={INT64_MIN,INT64_MAX,-8,7,5,0};
        r=xlir_fn_1(k==5 ? 0 : 7,index[k],k==4 ? 3 : 1);
        assert(!r.ok && xrtErrorKind(xrtGetError())==XERR_RANGE);
        xrtClearError();
    }
    views=reads=0;
    r=xlir_fn_3(3);
    assert(r.ok && r.value==7 && !views && reads==4);
    r=xlir_fn_4(7);
    assert(r.ok && r.value==21 && !views && reads==11);
    localViews=0;
    r=xlir_fn_7(7,-1);
    assert(r.ok && r.value==71);
#ifdef xlir_leaf_cleanup_head
    assert(localViews==3);
#endif
    r=xlir_fn_7(7,INT64_MIN);
    assert(!r.ok && xrtErrorKind(xrtGetError())==XERR_RANGE);
    xrtClearError();
    for (unsigned mixed=0;mixed<=1;++mixed) for (unsigned point=0;;++point) {
        assert(point<32 && xrtMemDebugFailAfter(point));
        r=mixed ? xlir_fn_7(513,-1) : xlir_fn_1(513,-513,513);
        bool failed=xrtMemDebugFailTriggered();
        xrtMemDebugFailClear();
        if (!failed) {
            assert(point==2 && r.ok && r.value==(mixed ? 264709 : 263682));
            printf("%s reads balanced at %u allocation failures\n",mixed ? "Mixed" : "Indexed",point);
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
    return 0;
}
