/* Compile with the directory containing "cgen_xlir_array_i64_write.c"
 * (xl cgen of the matching .xl fixture) on the include path. */
#include <assert.h>
#include <stdio.h>
#include <__xl_runtime/xrt_decl.h>
#include <__xl_runtime/xruntime_decl.h>
#include <__xl_runtime/xl6_array.h>
#include <__xl_runtime/xl6_deferred_cleanup.h>

static enum { NORMAL, BUSY, DEFER_PUSH, DEFER_SET, BOTH } mode;
static unsigned pushes, sets, drained;
static bool deferred_failure(void)
{
    ++drained;
    xrtSetErrorKind(XERR_ARGUMENT);
    return false;
}
static XL6_DeferredCleanupV1 work={.Run=deferred_failure};

#define PARAMS const xvalue* source,uint64_t id,uint64_t element,unsigned transfer,size_t size,const xrttype* type
#define ARGS source,id,element,transfer,size,type
static bool push_checked(PARAMS,const void* item)
{
    ++pushes;
    if (mode==BUSY || mode==BOTH) {
        XL6_SequenceReadPinV1 pin={0};
        assert(xl6SequenceReadPinBeginV1(ARGS,&pin));
        assert(!xl6ArrayPushV1(ARGS,item) && xrtErrorKind(xrtGetError())==XERR_STATE);
        assert(xl6SequenceReadPinEndV1(&pin));
        if (mode==BOTH) xl6DeferredCleanupScheduleV1(&work);
        return false;
    }
    bool ok=xl6ArrayPushV1(ARGS,item);
    if (mode==DEFER_PUSH) xl6DeferredCleanupScheduleV1(&work);
    return ok;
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
#define xl6ArraySetV1 set_checked
#include "cgen_xlir_array_i64_write.c"
#undef xl6ArraySetV1
#undef xl6ArrayPushV1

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
    xlir_result_i64 result=xlir_fn_1(513);
    assert(result.ok && result.value==INT64_C(4294959108) && pushes==513 && sets==1);
    balanced(before);
    for (mode=BUSY;mode<=BOTH;++mode) {
        drained=pushes=sets=0;
        result=xlir_fn_1(16);
        assert(!result.ok && xrtGetError());
        assert(xrtErrorKind(xrtGetError())==((mode==BUSY || mode==BOTH) ? XERR_STATE : XERR_ARGUMENT));
        assert(drained==(mode!=BUSY) && sets==(mode==DEFER_SET) && pushes==(mode==DEFER_SET ? 16u : 1u));
        xrtClearError();
        balanced(before);
    }
    mode=NORMAL;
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
    printf("Typed writes, deferred errors, wire alias and %u allocation failures balanced\n",point);
    return 0;
}
