#include "src/common/xl6_xrt.h"
#include "src/runtime/xl6_foreign_resource.h"
#include "src/runtime/xl6_foreign_view.h"
#include "src/runtime/xl6_callback_failure.h"
#include <assert.h>
#include <stdio.h>

typedef struct Trial {
    xnetpost barrier;
    xevent* done;
    uint64 creator;
    unsigned destroyed,leases;
    bool returned,fail;
} Trial;

static int acquire(void* raw)
{
    Trial* trial=raw;
    ++trial->leases;
    return 1;
}
static void release(void* raw)
{
    Trial* trial=raw;
    assert(trial->returned && trial->leases && trial->creator==xrtThreadCurrentId());
    --trial->leases;
}
static bool destroy(void* raw)
{
    Trial* trial=raw;
    assert(trial->returned && trial->creator==xrtThreadCurrentId());
    assert(!xl6ForeignCallbackActiveV1());
    ++trial->destroyed;
    if(trial->fail && trial->destroyed==1)xrtSetErrorKind(XERR_VALUE);
    return true;
}

static const XL6_ForeignViewDescriptorV1 descriptor={
    .size=sizeof(descriptor),.abiTag=XL6_FOREIGN_VIEW_V1_TAG,.family="worker.deferred",
    .watchAlignment=1,.callAlignment=1,.Destroy=destroy
};

/* This second Post shares the worker's FIFO with the resident cleanup.
 * Neither a new foreign call nor stopping the engine can mask a missed task. */
static void check(xnetworker* worker,void* raw)
{
    Trial* trial=raw;
    assert(xrtNetWorkerIsCurrent(worker) && trial->creator==xrtThreadCurrentId());
    assert(trial->destroyed==2 && trial->leases==0 && !xl6ForeignViewPendingV1(trial->creator));
    assert(xrtEventSet(trial->done));
}

static void publish(xnetworker* worker,void* raw)
{
    Trial* trial=raw;
    trial->creator=xrtThreadCurrentId();
    XL6_CodeOwner code={sizeof(code),trial,acquire,release};
    XL6_ForeignCallbackScopeV1 scope={0};
    assert(xl6ForeignCallbackEnterV1(&scope));
    for(unsigned i=0;i<2;++i){
        XL6_ForeignView* view=xl6ForeignViewCreateRootV1(trial,&descriptor,&code);
        assert(view);
        if(i)assert(xl6ForeignViewCloseV1(view));
        assert(xl6ForeignViewReleaseV1(view));
    }
    assert(xl6ForeignCallbackLeaveV1(&scope));
    assert(xl6ForeignViewPendingV1(trial->creator)==2);
    xerror* diagnostic=xrtErrorCreate(XERR_STATE,"test",0,"original");
    assert(diagnostic);
    xrtSetErrorTake(diagnostic);
    xl6ForeignNetDeferViewsV1(worker);
    xl6ForeignNetDeferViewsV1(worker);
    assert(xrtGetError()==diagnostic);
    xrtClearError();
    assert(!trial->destroyed && trial->leases==2);
    assert(xrtNetPost(worker,&trial->barrier,check,trial));
    trial->returned=true;
}

int main(void)
{
    xnetengineconfig config;
    xrtNetEngineConfigInit(&config);
    config.Workers=2;
    xnetengine* engine=xrtNetEngineCreate(&config);
    assert(engine && xrtNetEngineStart(engine));
    for(unsigned n=0;n<32;++n){
        Trial trial={.done=xrtEventCreate(false,false),.fail=n%7==0};
        assert(trial.done && xrtNetPostInit(&trial.barrier));
        assert(xrtNetEnginePost(engine,n%2,publish,&trial));
        assert(xrtEventWaitFor(trial.done,10000)==XWAIT_OK);
        assert(xrtEventDestroy(trial.done));
        xl6_error_result failure={0};
        uint64_t count=0;
        assert(xl6CallbackFailureTakeV1(&failure,&count));
        assert(count==(uint64_t)trial.fail && failure.ok!=trial.fail);
        if(trial.fail)assert(xrtErrorKind(failure.error)==XERR_VALUE);
        xrtErrorFree(failure.error);
    }
    assert(!xl6ForeignViewPendingV1(0));
    assert(xrtNetEngineStop(engine) && xrtNetEngineDestroy(engine));
    puts("foreign worker cleanup: 64 owners released before stop, 5 checked failures");
    return 0;
}
