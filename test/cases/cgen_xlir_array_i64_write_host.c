/* Compile with the directory containing "cgen_xlir_array_i64_write.c"
 * (xl cgen of the matching .xl fixture) on the include path. */
#include <assert.h>
#include <stdio.h>
#include <__xl_runtime/xrt_decl.h>
#include <__xl_runtime/xruntime_decl.h>
#include <__xl_runtime/xl6_array.h>
#include <__xl_runtime/xl6_deferred_cleanup.h>
#include <__xl_runtime/xl_foreign_error.h>

static enum { NORMAL, BUSY, DEFER_PUSH, DEFER_SET, BOTH, RESUME_PUSH, DEFER_OVERWRITE,
    DIAGNOSTIC, SHORT_DESTINATION, RESUME_STORE, FAIL_STORE,
    RESUME_PASSES, FAIL_PASSES, RESUME_DIAGNOSTIC, SHRINK_PASSES, STORE_DIAGNOSTIC, RESUME_ROWS,
    APPEND_DIAGNOSTIC, APPEND_NULL, RESUME_TAIL, FAIL_TAIL, RESUME_SIZED,
    STORE_NULL, STORE_NULL_DIAGNOSTIC } mode;
static unsigned pushes, sets, drained, pins, drops, polls, interrupt_at;
static unsigned push_calls, spans, appends_seen;
static bool appending;
static const int64_t* writing;
static const xvalue* observed;
static uint64_t identity, element_id;
static bool deferred_failure(void)
{
    ++drained;
    if (mode==RESUME_SIZED) {
        XL6_SequenceReadPinV1 pin={0};
        assert(!writing && polls==interrupt_at);
        assert(xl6SequenceReadPinBeginV1(observed,identity,element_id,1,sizeof(int64_t),xrtTypeInt64(),&pin));
        assert(pin.count==19);
        for (size_t i=0;i<pin.count;++i) {
            const int64_t* item=xl6SequenceReadPinSlotV1(&pin,i);
            assert(item && *item==(i<interrupt_at ? 100+(int64_t)i : 0));
        }
        assert(xl6SequenceReadPinEndV1(&pin));
        return xl6ArrayReserveV1(observed,identity,element_id,1,sizeof(int64_t),xrtTypeInt64(),4096);
    }
    if (mode==RESUME_TAIL || mode==FAIL_TAIL) {
        XL6_SequenceReadPinV1 pin={0};
        assert(!appending && pushes==interrupt_at);
        assert(xl6SequenceReadPinBeginV1(observed,identity,element_id,1,sizeof(int64_t),xrtTypeInt64(),&pin));
        assert(pin.count==interrupt_at);
        for (size_t i=0;i<pin.count;++i) {
            const int64_t* item=xl6SequenceReadPinSlotV1(&pin,i);
            assert(item && *item==(int64_t)i-8193);
        }
        assert(xl6SequenceReadPinEndV1(&pin));
        if (mode==RESUME_TAIL) {
            /* The next append must reacquire data after a relocation. */
            assert(xl6ArrayReserveV1(observed,identity,element_id,1,sizeof(int64_t),xrtTypeInt64(),4096));
            return true;
        }
    }
    if (mode==RESUME_DIAGNOSTIC) return true;
    if (mode==SHRINK_PASSES || mode==RESUME_ROWS) {
        /* A successful callback may change both the data address and
         * the number of available slots before the next write. */
        assert(!writing && pushes==7);
        assert(xl6ArrayReserveV1(observed,identity,element_id,1,sizeof(int64_t),xrtTypeInt64(),4096));
        if (mode==SHRINK_PASSES)
            assert(xl6ArrayResizeV1(observed,identity,element_id,1,sizeof(int64_t),xrtTypeInt64(),3));
        return true;
    }
    if (mode==RESUME_STORE || mode==FAIL_STORE || mode==RESUME_PASSES || mode==FAIL_PASSES) {
        XL6_SequenceReadPinV1 pin={0};
        assert(!writing && polls==interrupt_at);
        assert(xl6SequenceReadPinBeginV1(observed,identity,element_id,1,sizeof(int64_t),xrtTypeInt64(),&pin));
        assert(pin.count==pushes);
        for (size_t i=0;i<pin.count;++i) {
            const int64_t* item=xl6SequenceReadPinSlotV1(&pin,i);
            int64_t expected=-1;
            if (i<interrupt_at) {
                size_t pass=(mode==RESUME_PASSES || mode==FAIL_PASSES) ? (interrupt_at-1-i)/pin.count : 1u;
                expected=100*(int64_t)pass+(int64_t)i;
            }
            assert(item && *item==expected);
        }
        assert(xl6SequenceReadPinEndV1(&pin));
        if (mode==RESUME_STORE || mode==RESUME_PASSES) return true;
    }
    if (mode==DEFER_PUSH || mode==RESUME_PUSH || mode==DEFER_OVERWRITE) {
        /* Acquiring a new read pin proves that BUSY was dropped before
         * reentry. The failing or successful drain sees the committed item. */
        XL6_SequenceReadPinV1 pin={0};
        assert(xl6SequenceReadPinBeginV1(observed,identity,element_id,1,sizeof(int64_t),xrtTypeInt64(),&pin));
        assert(pin.count==(mode==DEFER_OVERWRITE ? 17u : 3u));
        const int64_t* item=xl6SequenceReadPinSlotV1(&pin,pin.count-1);
        assert(item && *item==(mode==DEFER_OVERWRITE ? 0 : -8191));
        assert(xl6SequenceReadPinEndV1(&pin));
        if (mode==RESUME_PUSH) return true;
    }
    xrtSetErrorKind(XERR_ARGUMENT);
    return false;
}
static XL6_DeferredCleanupV1 work={.Run=deferred_failure};

/* Inject between method completion and the lowering temporary's cleanup.
 * Dropping a redundant receiver retain must not skip the latter safe point. */
static unsigned retains, inject_after, completed;
static xvalue* count_retain(const xvalue* value)
{
    ++retains;
    return xrtValueRetain(value);
}
static xl6_foreign_error_result checked_call_end(xl6_foreign_error_scope* scope)
{
    xl6_foreign_error_result result=xl6ForeignCallEnd(scope);
    if (inject_after && ++completed==inject_after) {
        assert(result.ok);
        xl6DeferredCleanupScheduleV1(&work);
    }
    return result;
}

#define PARAMS const xvalue* source,uint64_t id,uint64_t element,unsigned transfer,size_t size,const xrttype* type
#define ARGS source,id,element,transfer,size,type
static bool push_checked(PARAMS,const void* item)
{
    ++pushes;
    return xl6ArrayPushV1(ARGS,item);
}
static XL6_Sequence* begin_checked(const xvalue* source,XL6_SequenceRoleV1 role,
    uint64_t id,uint64_t element,unsigned transfer,size_t size,const xrttype* type)
{
    ++pins;
    observed=source;
    identity=id;
    element_id=element;
    if (mode==BUSY || mode==BOTH) {
        XL6_SequenceReadPinV1 pin={0};
        assert(xl6SequenceReadPinBeginV1(ARGS,&pin));
        assert(!xl6SequenceBeginRoleV1(source,role,id,element,transfer,size,type));
        assert(xrtErrorKind(xrtGetError())==XERR_STATE);
        assert(xl6SequenceReadPinEndV1(&pin));
        if (mode==BOTH) xl6DeferredCleanupScheduleV1(&work);
        return NULL;
    }
    return xl6SequenceBeginRoleV1(source,role,id,element,transfer,size,type);
}
static void end_checked(XL6_Sequence* owner)
{
    appending=false;
    if (writing && (mode==SHORT_DESTINATION || (mode==RESUME_STORE && drained)))
        for (unsigned i=0;i<pushes;++i) assert(writing[i]==100+(int64_t)i);
    if (writing && mode==SHRINK_PASSES && drained)
        for (unsigned i=0;i<3;++i) assert(writing[i]==(interrupt_at==7 ? 100 : 0)+(int64_t)i);
    writing=NULL;
    ++drops;
    xl6SequenceEndV1(owner);
}
static bool storage_push(xtypedarray* storage,const void* item)
{
    appending=true;
    ++push_calls;
    ++pushes;
    bool ok=xrtTypedArrayPush(storage,item);
#if !defined(__x86_64__) || defined(__TINYC__) || !(defined(__GNUC__) || defined(__clang__))
    if ((mode==DEFER_PUSH || mode==RESUME_PUSH) && pushes==3) xl6DeferredCleanupScheduleV1(&work);
    if (mode==RESUME_ROWS && pushes==7) xl6DeferredCleanupScheduleV1(&work);
#endif
    if (mode==DIAGNOSTIC && pushes==3) xrtSetErrorKind(XERR_STATE);
    return ok;
}
static size_t storage_capacity(xtypedarray* storage)
{
    /* Exercise a successful push that leaves a diagnostic at item three. */
    if (mode==DIAGNOSTIC) return xrtTypedArrayCount(storage);
#if !defined(__x86_64__) || defined(__TINYC__) || !(defined(__GNUC__) || defined(__clang__))
    if (mode==DEFER_PUSH || mode==RESUME_PUSH || mode==RESUME_ROWS) return xrtTypedArrayCount(storage);
#endif
    return xrtTypedArrayCapacity(storage);
}
static bool storage_resize(xtypedarray* storage,size_t count)
{
    /* Count the logical prefix, including rollback before reentry. */
    size_t old=xrtTypedArrayCount(storage);
    assert(appending && count<=xrtTypedArrayCapacity(storage));
    if (!xrtTypedArrayResize(storage,count)) return false;
    if (count>old) {
        ++spans;
        pushes+=(unsigned)(count-old);
    } else pushes-=(unsigned)(old-count);
    return true;
}
static void* storage_data(xtypedarray* storage)
{
    if (appending) {
        if (mode==APPEND_DIAGNOSTIC) xrtSetErrorKind(XERR_ARGUMENT);
        if (mode==APPEND_NULL) return NULL;
        return xrtTypedArrayData(storage);
    }
    if (mode==DEFER_OVERWRITE) xl6DeferredCleanupScheduleV1(&work);
    if (mode==STORE_NULL_DIAGNOSTIC) xrtSetErrorKind(XERR_ARGUMENT);
    if (mode==STORE_NULL || mode==STORE_NULL_DIAGNOSTIC) return NULL;
    void* data=xrtTypedArrayData(storage);
    if (mode==STORE_DIAGNOSTIC || (mode==RESUME_DIAGNOSTIC && drained)) xrtSetErrorKind(XERR_STATE);
    if (mode>=SHORT_DESTINATION) writing=data;
    return data;
}
static bool set_checked(PARAMS,int64_t index,const void* item)
{
    ++sets;
    bool ok=xl6ArraySetV1(ARGS,index,item);
    if (mode==DEFER_SET) xl6DeferredCleanupScheduleV1(&work);
    return ok;
}
#undef ARGS
#undef PARAMS

#define xl6ArrayPushV1 push_checked
#define xrtValueRetain count_retain
#define xl6ForeignCallEnd checked_call_end
#define xl6ArraySetV1 set_checked
#define xl6SequenceBeginRoleV1 begin_checked
#define xl6SequenceEndV1 end_checked
#define xrtTypedArrayPush storage_push
#define xrtTypedArrayCapacity storage_capacity
#define xrtTypedArrayResize storage_resize
#define xrtTypedArrayData storage_data
#if defined(__x86_64__) && !defined(__TINYC__) && (defined(__GNUC__) || defined(__clang__))
/* Inject work at a chosen cleanup poll while the write pin is held.
 * Keep the generated acquire load and avoid any production test hook. */
static void on_poll(void)
{
    if (appending) {
        ++appends_seen;
        if (((mode==DEFER_PUSH || mode==RESUME_PUSH) && appends_seen==3) ||
            (mode==RESUME_ROWS && appends_seen==7) ||
            ((mode==RESUME_TAIL || mode==FAIL_TAIL) && appends_seen==interrupt_at))
            xl6DeferredCleanupScheduleV1(&work);
    }
    if (writing && ++polls==interrupt_at && ((mode>=RESUME_STORE && mode<=SHRINK_PASSES) || mode==RESUME_SIZED))
        xl6DeferredCleanupScheduleV1(&work);
}
#define __atomic_load_n(p,order) (on_poll(),__atomic_load_n((p),(order)))
#endif
#include "cgen_xlir_array_i64_write.c"
#undef __atomic_load_n
#undef xrtTypedArrayData
#undef xrtTypedArrayResize
#undef xrtTypedArrayCapacity
#undef xrtTypedArrayPush
#undef xl6SequenceEndV1
#undef xl6SequenceBeginRoleV1
#undef xl6ArraySetV1
#undef xl6ArrayPushV1
#undef xl6ForeignCallEnd
#undef xrtValueRetain

static void balanced(xmemdebugsnapshot before)
{
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    assert(after.LiveCount==before.LiveCount && after.LiveBytes==before.LiveBytes &&
        after.AllocCount-before.AllocCount==after.FreeCount-before.FreeCount &&
        after.InvalidFreeCount==before.InvalidFreeCount && after.DoubleFreeCount==before.DoubleFreeCount &&
        after.UseAfterFreeCount==before.UseAfterFreeCount && !xrtGetError());
}

int main(void)
{
    assert(xrtMemDebugEnable(true));
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    xlir_result_i64 result=xlir_fn_1(0);
    assert(result.ok && result.value==0 && !pins && !pushes && !drops);
    result=xlir_fn_1(513);
    assert(result.ok && result.value==INT64_C(4294959108) && pushes==513 && sets==1);
#ifdef xlir_leaf_cleanup_head
    assert(pins==1 && drops==1);
    assert(spans && push_calls<pushes);
    for (mode=APPEND_DIAGNOSTIC;mode<=APPEND_NULL;++mode) {
        pins=drops=pushes=sets=0;
        result=xlir_fn_1(65);
        assert(!result.ok && pins==1 && drops==1 && pushes==1 && !sets);
        assert(xrtErrorKind(xrtGetError())==(mode==APPEND_DIAGNOSTIC ? XERR_ARGUMENT : XERR_STATE));
        xrtClearError();
        balanced(before);
    }
#if !defined(__TINYC__) && (defined(__GNUC__) || defined(__clang__))
    for (interrupt_at=1;interrupt_at<=65;++interrupt_at) {
        for (mode=RESUME_TAIL;mode<=FAIL_TAIL;++mode) {
            appends_seen=drained=pushes=sets=pins=drops=0;
            result=xlir_fn_1(65);
            assert(drained==1 && !appending && pins==drops);
            if (mode==RESUME_TAIL) {
                assert(result.ok && result.value==INT64_C(4294959108) && sets==1);
                assert(pushes==65 && appends_seen==65 && pins==(interrupt_at<65 ? 2u : 1u));
            } else {
                assert(!result.ok && xrtErrorKind(xrtGetError())==XERR_ARGUMENT && !sets);
                assert(pushes==interrupt_at && appends_seen==interrupt_at && pins==1);
                xrtClearError();
            }
            balanced(before);
        }
    }
#endif
    mode=NORMAL;
    pins=drops=pushes=sets=0;
    result=xlir_fn_4(17,3);
    assert(result.ok && result.value==416 && pushes==17 && sets==0 && pins==2 && drops==2);
    pins=drops=pushes=0;
    result=xlir_fn_14(0,5,0);
    assert(result.ok && result.value==0 && !pins && !drops);
    result=xlir_fn_14(7,6,3);
    assert(result.ok && result.value==206 && pins==2 && drops==2 && pushes==7);
    pins=drops=pushes=0;
    result=xlir_fn_15(3,0);
    assert(result.ok && result.value==0 && !pins && !drops);
    result=xlir_fn_15(3,7);
    assert(result.ok && result.value==21206 && pins==1 && drops==1 && pushes==21);
    pins=drops=pushes=0;
    result=xlir_fn_16(7,3);
    assert(result.ok && result.value==21 && pins==3 && drops==3 && pushes==21);
    pins=drops=pushes=0;
    result=xlir_fn_16(7,1);
    assert(!result.ok && xrtGetError() && pins==1 && drops==1 && pushes==7);
    xrtClearError();
    balanced(before);
    pins=drops=pushes=0;
    result=xlir_fn_5(3,0);
    assert(!result.ok && xrtErrorKind(xrtGetError())==XERR_RANGE && pins==2 && drops==2);
    xrtClearError();
    pins=drops=pushes=0;
    result=xlir_fn_6(17);
    assert(result.ok && result.value==17 && !pins && pushes==17);
    result=xlir_fn_7(17);
    assert(result.ok && result.value==34 && !pins && pushes==51);
    balanced(before);
    for (mode=BUSY;mode<=BOTH;++mode) {
        appends_seen=drained=pushes=sets=pins=drops=0;
        result=xlir_fn_1(16);
        assert(!result.ok && xrtGetError());
        assert(xrtErrorKind(xrtGetError())==((mode==BUSY || mode==BOTH) ? XERR_STATE : XERR_ARGUMENT));
        assert(drained==(mode!=BUSY) && sets==(mode==DEFER_SET) && pins==1);
        assert(pushes==(mode==DEFER_SET ? 16u : mode==DEFER_PUSH ? 3u : 0u));
        assert(drops==(mode==DEFER_SET || mode==DEFER_PUSH));
        xrtClearError();
        balanced(before);
    }
    mode=RESUME_PUSH;
    appends_seen=drained=pushes=sets=pins=drops=0;
    result=xlir_fn_1(513);
    assert(result.ok && result.value==INT64_C(4294959108));
    assert(drained==1 && pins==2 && drops==2 && pushes==513 && sets==1);
    balanced(before);
    mode=DEFER_OVERWRITE;
    drained=pushes=sets=pins=drops=0;
    result=xlir_fn_4(17,3);
    assert(!result.ok && xrtErrorKind(xrtGetError())==XERR_ARGUMENT);
    assert(drained==1 && pins==2 && drops==2 && pushes==17 && !sets);
    xrtClearError();
    balanced(before);
    mode=DIAGNOSTIC;
    pushes=pins=drops=0;
    result=xlir_fn_1(16);
    assert(!result.ok && xrtErrorKind(xrtGetError())==XERR_STATE && pushes==3 && pins==1 && drops==1);
    xrtClearError();
    balanced(before);
    mode=SHORT_DESTINATION;
    polls=pushes=pins=drops=0;
    result=xlir_fn_10(0,1,100);
    assert(!result.ok && xrtErrorKind(xrtGetError())==XERR_RANGE);
    assert(pins==1 && drops==1 && !pushes && !polls);
    xrtClearError();
    balanced(before);
    /* Exercise the first item, every position in a group, and
     * every possible tail. A cleanup on the last item needs no new pin. */
    for (unsigned n=1;n<=20;++n) {
        mode=SHORT_DESTINATION;
        polls=pushes=pins=drops=0;
        result=xlir_fn_10(n,INT64_MAX,100);
        assert(!result.ok && xrtErrorKind(xrtGetError())==XERR_RANGE && pins==2 && drops==2 && pushes==n);
        xrtClearError();
        balanced(before);
#if !defined(__TINYC__) && (defined(__GNUC__) || defined(__clang__))
        assert(polls==n);
        for (interrupt_at=1;interrupt_at<=n;++interrupt_at) {
            for (mode=RESUME_STORE;mode<=FAIL_STORE;++mode) {
                polls=drained=pushes=sets=pins=drops=0;
                result=xlir_fn_10(n,n,100);
                assert(drained==1 && !writing && pins==drops && pushes==n && !sets);
                if (mode==RESUME_STORE) {
                    assert(result.ok && result.value==199+(int64_t)n && polls==n);
                    assert(pins==(interrupt_at<n ? 3u : 2u));
                } else {
                    assert(!result.ok && xrtErrorKind(xrtGetError())==XERR_ARGUMENT && pins==2 && polls==interrupt_at);
                    xrtClearError();
                }
                balanced(before);
            }
        }
#endif
    }
    /* The first pass fits. The second overwrites all three entries before
     * failing, with no leaked owner and no delayed third pass. */
    mode=SHORT_DESTINATION;
    polls=pushes=pins=drops=0;
    result=xlir_fn_14(3,3,-1);
    assert(!result.ok && xrtErrorKind(xrtGetError())==XERR_RANGE && pins==2 && drops==2);
    xrtClearError();
    balanced(before);
    mode=RESUME_ROWS;
    appends_seen=pins=drops=pushes=drained=0;
    result=xlir_fn_15(3,7);
    assert(result.ok && result.value==21206 && drained==1 && pushes==21 && pins==2 && drops==2);
    balanced(before);
    mode=STORE_DIAGNOSTIC;
    polls=pushes=pins=drops=0;
    result=xlir_fn_14(7,3,0);
    assert(!result.ok && xrtErrorKind(xrtGetError())==XERR_STATE && pins==2 && drops==2);
    xrtClearError();
    balanced(before);
#if !defined(__TINYC__) && (defined(__GNUC__) || defined(__clang__))
    assert(polls==7);
    /* A fresh pin can report a diagnostic even if the previous one was
     * clean. Finish this pass, then propagate it before the next pass. */
    mode=RESUME_DIAGNOSTIC;
    polls=drained=pushes=pins=drops=0;
    interrupt_at=4;
    result=xlir_fn_14(7,3,0);
    assert(!result.ok && xrtErrorKind(xrtGetError())==XERR_STATE);
    assert(drained==1 && pins==3 && drops==3 && polls==7);
    xrtClearError();
    balanced(before);
    mode=SHRINK_PASSES;
    /* Resume before, at or beyond the new end, or on the next pass. */
    for (interrupt_at=1;interrupt_at<=7;++interrupt_at) {
        polls=drained=pushes=pins=drops=0;
        result=xlir_fn_14(7,3,0);
        assert(!result.ok && xrtErrorKind(xrtGetError())==XERR_RANGE);
        assert(drained==1 && pins==3 && drops==3);
        assert(polls==(interrupt_at==7 ? 10u : interrupt_at<3 ? 3u : interrupt_at));
        xrtClearError();
        balanced(before);
    }
    for (interrupt_at=1;interrupt_at<=21;++interrupt_at) {
        for (mode=RESUME_PASSES;mode<=FAIL_PASSES;++mode) {
            polls=drained=pushes=sets=pins=drops=0;
            result=xlir_fn_14(7,3,0);
            assert(drained==1 && !writing && pins==drops && pushes==7 && !sets);
            if (mode==RESUME_PASSES) {
                assert(result.ok && result.value==406 && polls==21 && pins==(interrupt_at<21 ? 3u : 2u));
            } else {
                assert(!result.ok && xrtErrorKind(xrtGetError())==XERR_ARGUMENT && pins==2 && polls==interrupt_at);
                xrtClearError();
            }
            balanced(before);
        }
    }
#endif
#else
    assert(!pins && !drops);
    result=xlir_fn_4(17,3);
    assert(result.ok && result.value==416 && sets==52);
    result=xlir_fn_10(17,17,100);
    assert(result.ok && result.value==216 && sets==69);
    balanced(before);
#endif
    mode=NORMAL;
    for (inject_after=1;inject_after<=2;++inject_after) {
        drained=retains=completed=pins=sets=0;
        result=xlir_fn_19(19,19);
        assert(!result.ok && xrtErrorKind(xrtGetError())==XERR_ARGUMENT);
        assert(!retains && !pins && !sets && drained==1 && completed==inject_after);
        xrtClearError();
        balanced(before);
    }
    inject_after=0;
    retains=0;
    result=xlir_fn_20(0);
    assert(result.ok && !result.value && !retains);
    xvalue* bytes=xrtValueBytes((xbytesview){(const unsigned char*)"abc",3});
    assert(bytes);
    result=xlir_fn_23(bytes);
    /* The bytes parameter may retain its own owner on entry. */
    assert(result.ok && result.value>=3 && retains<=1);
    xrtValueRelease(bytes);
    balanced(before);
    pins=drops=sets=pushes=push_calls=spans=0;
    result=xlir_fn_21(23);
    assert(result.ok && result.value==122 && !pins && !drops && sets==23);
    result=xlir_fn_22(23);
    assert(result.ok && result.value==-47 && !pins && !drops && pushes==23);
    result=xlir_fn_19(-1,0);
    assert(!result.ok && xrtErrorKind(xrtGetError())==XERR_RANGE && !pins);
    xrtClearError();
    balanced(before);
    result=xlir_fn_19(0,0);
    assert(result.ok && !result.value && !pins);
    result=xlir_fn_20(0);
    assert(result.ok && !result.value && !pins);
    sets=pushes=0;
    result=xlir_fn_19(19,20);
    assert(!result.ok && xrtErrorKind(xrtGetError())==XERR_RANGE);
    xrtClearError();
    balanced(before);
    result=xlir_fn_20(513);
    assert(result.ok && result.value==-15874 && pushes==513);
#ifdef xlir_leaf_cleanup_head
    assert(pins==2 && drops==2 && !sets && push_calls==1 && spans==1);
    /* Failed data acquisition drops the pin exactly once, preserving any
     * storage diagnostic ahead of the synthesized missing-data error. */
    for (mode=STORE_NULL;mode<=STORE_NULL_DIAGNOSTIC;++mode) {
        pins=drops=0;
        result=xlir_fn_19(19,19);
        assert(!result.ok && pins==1 && drops==1 && !sets);
        assert(xrtErrorKind(xrtGetError())==(mode==STORE_NULL ? XERR_STATE : XERR_ARGUMENT));
        xrtClearError();
        balanced(before);
    }
    mode=NORMAL;
#if !defined(__TINYC__) && (defined(__GNUC__) || defined(__clang__))
    mode=RESUME_SIZED;
    for (interrupt_at=1;interrupt_at<=19;++interrupt_at) {
        polls=drained=pins=drops=0;
        result=xlir_fn_19(19,19);
        assert(result.ok && result.value==218 && drained==1 && polls==19);
        assert(!writing && pins==drops && pins==(interrupt_at<19 ? 2u : 1u));
        balanced(before);
    }
    mode=NORMAL;
#endif
#else
    assert(!pins && !drops && sets==20);
#endif
    /* Both the explicit allocation and its error cleanup remain in place. */
    for (unsigned reserve=0;reserve<2;++reserve) {
        for (unsigned n=0;;++n) {
            assert(n<128 && xrtMemDebugFailAfter(n));
            result=reserve ? xlir_fn_20(513) : xlir_fn_19(513,513);
            bool failed=xrtMemDebugFailTriggered();
            xrtMemDebugFailClear();
            if (!failed) {
                assert(n && result.ok && result.value==(reserve ? -15874 : 712));
                balanced(before);
                break;
            }
            assert(!result.ok && xrtErrorKind(xrtGetError())==XERR_MEMORY);
            xrtClearError();
            balanced(before);
        }
    }
    unsigned point=0;
    for (;;++point) {
        assert(point<128 && xrtMemDebugFailAfter(point));
        result=xlir_fn_1(513);
        bool hit=xrtMemDebugFailTriggered();
        xrtMemDebugFailClear();
        if (!hit) break;
        assert(!result.ok && xrtGetError() && xrtErrorKind(xrtGetError())==XERR_MEMORY);
        xrtClearError();
        balanced(before);
    }
    assert(point && result.ok && result.value==INT64_C(4294959108));
    balanced(before);
    /* The parameter has no local constructor proof. A standard wire array
     * must still receive boxed values through the very same function. */
    xvalue* wire=xrtValueArray();
    assert(wire && xrtValueArrayAppendNew(wire,xrtValueInt(0)));
    assert(xlir_fn_2(wire,9217).ok && xrtValueCount(wire)==2);
    int64_t first,last;
    assert(xrtValueGetInt(xrtValueArrayAt(wire,0),&first) && first==-9217);
    assert(xrtValueGetInt(xrtValueArrayAt(wire,1),&last) && last==9217);
    xrtValueRelease(wire);
    balanced(before);
    printf("Pinned writes, deferred reentry, published and wire arrays, %u allocation failures balanced\n",point);
    return 0;
}
