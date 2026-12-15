/* Link this file with cgen_xlir_direct_borrow.xl for JIT or AOT.
 * With XLIR_BORROW_HOST defined, include its generated C as borrow.c
 * to count caller retains independently of explicit native retention. */
#include <assert.h>
#include <stdint.h>
#include <xrt_decl.h>
#ifdef XLIR_BORROW_HOST
#include <__xl_runtime/xl6_deferred_cleanup.h>
static unsigned drains, retains;
static bool fail_cleanup(void)
{
    ++drains;
    xrtSetErrorKind(XERR_ARGUMENT);
    return false;
}
static XL6_DeferredCleanupV1 work={.Run=fail_cleanup};
#endif

static xvalue* saved;
static int64_t number_of(const xvalue* value)
{
    int64_t result;
    assert(xrtValueGetInt(value,&result));
    return result;
}
int64_t fixture_read(xvalue* value,int64_t extra)
{
    if (extra==777) {
        assert(!saved);
        saved=xrtValueRetain(value);
        assert(saved);
    }
#ifdef XLIR_BORROW_HOST
    if (extra==888) xl6DeferredCleanupScheduleV1(&work);
#endif
    return number_of(value)+extra;
}
int64_t fixture_saved(void)
{
    int64_t result=number_of(saved);
    xrtValueRelease(saved);
    saved=NULL;
    return result;
}
int64_t fixture_pair(xvalue* left,xvalue* right)
{
    return number_of(left)+number_of(right);
}
int64_t fixture_length(xvalue* value)
{
    xbytesview view;
    assert(xrtValueGetBytes(value,&view));
    return (int64_t)view.Size;
}
int fixture_peek(const xvalue* value)
{
    return (int)number_of(value);
}
void fixture_remember(xvalue* value)
{
    assert(!saved);
    saved=xrtValueRetain(value);
    assert(saved);
}

#ifdef XLIR_BORROW_HOST
static xvalue* counted_retain(const xvalue* value)
{
    ++retains;
    return xrtValueRetain(value);
}
#define xrtValueRetain counted_retain
#include "borrow.c"
#undef xrtValueRetain
int main(void)
{
    xmemdebugsnapshot before,after;
    assert(xrtMemDebugEnable(true));
    xrtMemDebugSnapshot(&before);
    xlir_result_i64 result=xlir_fn_5(7,2);
    assert(result.ok && result.value==10 && !retains);
    result=xlir_fn_5(19,776);
    assert(result.ok && result.value==796 && fixture_saved()==19 && !retains);
    result=xlir_fn_5(7,887);
    assert(!result.ok && drains==1 && xrtErrorKind(xrtGetError())==XERR_ARGUMENT && !retains);
    xrtClearError();
    result=xlir_fn_7();
    assert(result.ok && result.value==3 && !retains);
    result=xlir_fn_12(13);
    assert(result.ok && result.value==13 && fixture_saved()==13 && !retains);
    result=xlir_fn_6(21);
    assert(result.ok && result.value==43 && retains==2);
    xrtMemDebugSnapshot(&after);
    assert(after.LiveCount==before.LiveCount && after.LiveBytes==before.LiveBytes &&
        after.AllocCount-before.AllocCount==after.FreeCount-before.FreeCount &&
        after.InvalidFreeCount==before.InvalidFreeCount && after.DoubleFreeCount==before.DoubleFreeCount &&
        after.UseAfterFreeCount==before.UseAfterFreeCount && !xrtGetError());
    return 0;
}
#endif
