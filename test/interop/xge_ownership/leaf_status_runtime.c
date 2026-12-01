#include "src/common/xl6_xrt.h"
#include "src/runtime/xl6_deferred_cleanup.h"
#include "src/runtime/xl6_foreign_view_abi.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned destroyed;
static unsigned cleanupCalls;
static bool cleanupSucceeds;

static bool destroy(void* raw)
{
    assert(raw);
    ++destroyed;
    return true;
}

static bool runCleanup(void)
{
    ++cleanupCalls;
    return cleanupSucceeds;
}

static void beginRead(XL6_ForeignView* view, XL6_ForeignViewCallV1* call)
{
    xl6_error_scope errors={0};
    assert(xl6ForeignCallBegin(&errors));
    assert(xl6ForeignViewCallBeginV1(view,call,NULL,0));
    xl6_error_result initial=xl6ForeignViewReadLoopStepV1(call,&errors);
    assert(initial.ok && !initial.error && call->self==call);
}

int main(void)
{
    static const XL6_ForeignViewDescriptorV1 policy={
        .size=sizeof(policy), .abiTag=XL6_FOREIGN_VIEW_V1_TAG, .family="test.leaf",
        .watchAlignment=1, .Destroy=destroy, .callAlignment=1,
    };
    static XL6_DeferredCleanupV1 cleanup={.Run=runCleanup};
    XL6_ForeignView* view=xl6ForeignViewCreateRootV1(&destroyed,&policy,NULL);
    XL6_ForeignViewCallV1 call={0};
    XL6_ForeignReadLoopQueuesV1 queues={0};
    xl6ForeignViewReadLoopQueuesV1(&queues);
    xerror* ambient=xrtErrorCreate(XERR_STATE,"fixture",0,"previous diagnostic");
    assert(view && ambient);
    xrtSetErrorTake(ambient);

    beginRead(view,&call);
    assert(!xl6ForeignViewReadLoopPendingInlineV1(&queues) && xrtGetError()==ambient);
    cleanupSucceeds=true;
    xl6DeferredCleanupScheduleV1(&cleanup);
    assert(xl6ForeignViewReadLoopPendingInlineV1(&queues));
    xl6_error_result result=xl6ForeignViewReadLoopFinishV2(&call,0,false,"fixture_leaf");
    assert(result.ok && !result.error && !call.self && cleanupCalls==1);
    assert(xrtGetError()==ambient && !xl6ForeignViewReadLoopPendingV2());

    beginRead(view,&call);
    cleanupSucceeds=false;
    xl6DeferredCleanupScheduleV1(&cleanup);
    result=xl6ForeignViewReadLoopFinishV2(&call,37,true,"fixture_leaf");
    assert(!result.ok && result.error && !call.self && cleanupCalls==2);
    assert(xrtErrorCode(result.error)==37 && !strcmp(xrtErrorOperation(result.error),"fixture_leaf"));
    assert(xrtGetError()==ambient && !xl6ForeignViewReadLoopPendingV2());
    xrtErrorFree(result.error);

    beginRead(view,&call);
    xl6DeferredCleanupScheduleV1(&cleanup);
    result=xl6ForeignViewReadLoopFinishV2(&call,0,false,"fixture_leaf");
    assert(!result.ok && !result.error && !call.self && cleanupCalls==3);
    assert(xrtGetError()==ambient && !xl6ForeignViewReadLoopPendingV2());

    /* Simulate a view retirement already queued at the call boundary. */
    beginRead(view,&call);
    assert(xl6ForeignViewCloseV1(view) && !destroyed);
    assert(xl6ForeignViewReadLoopPendingInlineV1(&queues));
    result=xl6ForeignViewReadLoopFinishV2(&call,0,false,"fixture_leaf");
    assert(result.ok && !result.error && !call.self && destroyed==1);
    assert(xrtGetError()==ambient && !xl6ForeignViewReadLoopPendingV2());

    /* A uniquely owned raw receiver has no pin to release. */
    xl6DeferredCleanupScheduleV1(&cleanup);
    assert(xl6ForeignViewReadLoopPendingInlineV1(&queues));
    result=xl6ForeignViewReadLoopFinishV2(NULL,41,true,"fixture_raw_leaf");
    assert(!result.ok && result.error && xrtErrorCode(result.error)==41 && cleanupCalls==4);
    assert(xrtGetError()==ambient && !xl6ForeignViewReadLoopPendingInlineV1(&queues));
    xrtErrorFree(result.error);

    /* A local destructor has no diagnostic effects. Its safe point still
     * services the queue under the original first-error rules. */
    assert(xl6ErrorScopeCompleteLeafCleanupV1() && xrtGetError()==ambient && cleanupCalls==4);
    cleanupSucceeds=true;
    xl6DeferredCleanupScheduleV1(&cleanup);
    assert(xl6ErrorScopeCompleteLeafCleanupV1() && xrtGetError()==ambient && cleanupCalls==5);
    cleanupSucceeds=false;
    xl6DeferredCleanupScheduleV1(&cleanup);
    assert(!xl6ErrorScopeCompleteLeafCleanupV1() && !xrtGetError() && cleanupCalls==6);
    assert(!xl6DeferredCleanupPendingV1());

    xrtClearError();
    assert(xl6ForeignViewReleaseV1(view) && destroyed==1 && !xrtGetError());
    puts("leaf status and deferred cleanup preserve the first failure and ambient diagnostic");
    return 0;
}
