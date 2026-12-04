#include "foreign_view_native_fixture.h"
#include "src/runtime/xl6_foreign_context.h"
#include "src/runtime/xl6_foreign_view_abi.h"
#if defined(_WIN32)
#include <windows.h>
#endif
static bool retry_call_begin(void* raw,void* storage)
{
    Native* native=raw;
    if (!native->failures) return scope_begin(raw,storage);
    --native->failures;
    return false;
}
static void scopes(void)
{
    assert(xl6ForeignContextReadyV1() && !xl6ForeignCallbackActiveV1());
    XL6_ForeignCallbackScopeV1 a={0},b={0};
    assert(xl6ForeignCallbackEnterV1(&a) && xl6ForeignCallbackEnterV1(&b));
    assert(!xl6ForeignCallbackLeaveV1(&a));xrtClearError();
    XL6_ForeignCallbackScopeV1 copied=b;assert(!xl6ForeignCallbackLeaveV1(&copied));xrtClearError();
    assert(xl6ForeignCallbackLeaveV1(&b) && xl6ForeignCallbackLeaveV1(&a));
    assert(!xl6ForeignCallbackActiveV1());
    XL6_ForeignCallContextV1 x={0},y={0},z={0};
    assert(xl6ForeignContextCallEnterV1(&x,&x) && xl6ForeignContextCallEnterV1(&y,NULL) && xl6ForeignContextCallEnterV1(&z,NULL));
    assert(xl6ForeignContextCallOwnsV1(&x) && !xl6ForeignContextCallOwnsV1(&y));
    assert(xl6ForeignContextCallContainsV1(&x) && xl6ForeignContextCallContainsV1(&y));
    XL6_ForeignCallContextV1 bad=y;assert(!xl6ForeignContextCallContainsV1(&bad));
    xl6ForeignContextCallLeaveV1(&y);xl6ForeignContextCallLeaveV1(&x);xl6ForeignContextCallLeaveV1(&z);
    assert(!xl6ForeignContextGetV1(XL6_FOREIGN_CONTEXT_VIEW_CALLS_V1));
    Native* raw=native_create();XL6_ForeignView* root=xl6ForeignViewCreateRootV1(raw,&rootDescriptor,NULL);assert(root);
    NativeScope nx={0},ny={0};XL6_ForeignViewCallV1 cx={0},cy={0};
    assert(xl6ForeignViewCallBeginV1(root,&cx,&nx,sizeof(nx)) && xl6ForeignViewCallBeginV1(root,&cy,&ny,sizeof(ny)));
    XL6_ForeignViewDescriptorV1 rejecting=rootDescriptor;
    rejecting.CallBegin=retry_call_begin;
    Native* rejectedRaw=native_create();rejectedRaw->failures=1;
    XL6_ForeignView* rejected=xl6ForeignViewCreateRootV1(rejectedRaw,&rejecting,NULL);
    NativeScope rejectedStorage={0};XL6_ForeignViewCallV1 rejectedCall={0};
    assert(rejected && !xl6ForeignViewCallBeginV1(rejected,&rejectedCall,&rejectedStorage,sizeof(rejectedStorage)));
    assert(!rejectedCall.self && !rejectedCall.execution.self && xrtErrorKind(xrtGetError())==XERR_STATE);
    assert(xl6ForeignContextGetV1(XL6_FOREIGN_CONTEXT_VIEW_CALLS_V1)==&cy.execution);
    xrtClearError();
    assert(raw->depth==2 && xl6ForeignViewCallEndV1(&cx) && raw->depth==1);
    assert(xl6ForeignViewCallEndV1(&cy) && !raw->depth && xl6ForeignViewReleaseV1(root));
    assert(xl6ForeignViewReleaseV1(rejected) && !xl6ForeignViewPendingV1(0));

    const XL6_ForeignViewDescriptorV1 plain={
        .size=sizeof(plain),.abiTag=XL6_FOREIGN_VIEW_V1_TAG,.family="native.test.plain",
        .Destroy=destroy_native,.watchAlignment=1,.callAlignment=1
    };
    root=xl6ForeignViewCreateRootV1(native_create(),&plain,NULL);assert(root);
    XL6_ForeignViewCallV1 cz={0};
    assert(xl6ForeignViewCallBeginV1(root,&cx,NULL,0));
    assert(xl6ForeignViewCallBeginV1(root,&cy,NULL,0));
    assert(xl6ForeignViewCallBeginV1(root,&cz,NULL,0));
    assert(xl6ForeignViewCallEndV1(&cy));
    assert(cx.execution.newer==&cz.execution && cz.execution.older==&cx.execution);
    assert(xl6ForeignViewCallEndV1(&cz));
    assert(xl6ForeignContextGetV1(XL6_FOREIGN_CONTEXT_VIEW_CALLS_V1)==&cx.execution);
    assert(xl6ForeignViewCallEndV1(&cx));
    assert(!xl6ForeignContextGetV1(XL6_FOREIGN_CONTEXT_VIEW_CALLS_V1));
    assert(xl6ForeignViewReleaseV1(root));
}

static bool read_scope_begin(void* raw,void* storage)
{
    NativeScope* scope=storage;
    assert(!scope->self && !scope->root);
    *scope=(NativeScope){scope,raw};
    return true;
}

static bool read_scope_end(void* storage)
{
    NativeScope* scope=storage;
    if (scope->self!=scope || !scope->root) return false;
    *scope=(NativeScope){0};
    return true;
}

static void child_read_scope(void)
{
    XL6_ForeignViewDescriptorV1 descriptor={
        .size=sizeof(descriptor),.abiTag=XL6_FOREIGN_VIEW_V1_TAG,.family="native.test.read_root",
        .watchAlignment=1,.Destroy=destroy_native,.callBytes=sizeof(NativeScope),
        .callAlignment=_Alignof(NativeScope),.CallBegin=read_scope_begin,.CallEnd=read_scope_end,
        .flags=XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY
    };
    XL6_ForeignViewDescriptorV1 childPolicy=childDescriptor;
    childPolicy.Destroy=NULL;
    for (unsigned optIn=0;optIn<2;++optIn) {
        if (optIn) descriptor.flags|=XL6_FOREIGN_VIEW_RETAINABLE_READ_SCOPE;
        Native* raw=native_create();Native* rawChild=native_child(raw);
        XL6_ForeignView* root=xl6ForeignViewCreateRootV1(raw,&descriptor,NULL);
        XL6_ForeignViewCallV1 call={0};NativeScope storage={0};
        assert(root && xl6ForeignViewCallBeginV1(root,&call,&storage,sizeof(storage)));
        XL6_ForeignView* child=xl6ForeignViewBorrowChildV1(rawChild,root,&childPolicy,NULL);
        assert(child && xl6ForeignViewCallEndV1(&call) && !storage.self);

        xl6_error_scope errors={0};
        assert(xl6ErrorScopeBegin(&errors));
        assert(xl6ForeignViewCallBeginV1(child,&call,&storage,sizeof(storage)));
        xl6_error_result result=xl6ForeignViewReadLoopStepV1(&call,&errors);
        assert(result.ok && !result.error && !!call.self==(bool)optIn);
        if (optIn) {
            assert(call.nativeStorage==&storage && storage.self==&storage && call.raw==rawChild);
            xl6ForeignViewReadLoopLeaveV1(&call);

            assert(xl6ErrorScopeBegin(&errors));
            assert(xl6ForeignViewCallBeginV1(child,&call,&storage,sizeof(storage)));
            result=xl6ForeignViewReadLoopStepV1(&call,&errors);
            assert(result.ok && call.self);
            result=xl6ForeignViewReadLoopFinishV2(&call,-7,true,"read_child");
            assert(!result.ok && result.error && !call.self && !storage.self);
            xrtErrorFree(result.error);
        }
        assert(!call.self && !storage.self);

        /* Existing diagnostics keep their checked restoration boundary. */
        xrtSetErrorKind(XERR_VALUE);
        assert(xl6ErrorScopeBegin(&errors));
        assert(xl6ForeignViewCallBeginV1(child,&call,&storage,sizeof(storage)));
        result=xl6ForeignViewReadLoopStepV1(&call,&errors);
        assert(result.ok && !result.error && !call.self && !storage.self);
        assert(xrtErrorKind(xrtGetError())==XERR_VALUE);xrtClearError();

        assert(xl6ForeignViewCallBeginV1(child,&call,&storage,sizeof(storage)));
        xrtSetErrorKind(XERR_RANGE);
        assert(xl6ForeignViewCallEndV1(&call) && !call.self && !storage.self);
        assert(xrtErrorKind(xrtGetError())==XERR_RANGE);xrtClearError();

        /* A malformed native scope still reports its hook failure once. */
        assert(xl6ForeignViewCallBeginV1(child,&call,&storage,sizeof(storage)));
        storage=(NativeScope){0};
        assert(!xl6ForeignViewCallEndV1(&call) && !call.self && !xrtGetError());

        assert(xl6ErrorScopeBegin(&errors));
        assert(xl6ForeignViewCallBeginV1(child,&call,&storage,sizeof(storage)));
        assert(xl6ForeignViewCloseV1(root) && xl6ForeignViewReadLoopPendingV2());
        result=xl6ForeignViewReadLoopStepV1(&call,&errors);
        assert(result.ok && !result.error && !call.self && !storage.self);
        assert(!xl6ForeignViewCallBeginV1(child,&call,&storage,sizeof(storage)));
        assert(xrtErrorKind(xrtGetError())==XERR_STATE);xrtClearError();
        assert(xl6ForeignViewReleaseV1(child) && xl6ForeignViewReleaseV1(root));

        /* Active native storage stays valid after both language owners drop. */
        unsigned priorNative=nativeDestroyed,priorChild=childDestroyed;
        raw=native_create();rawChild=native_child(raw);
        root=xl6ForeignViewCreateRootV1(raw,&descriptor,NULL);
        assert(root && xl6ForeignViewCallBeginV1(root,&call,&storage,sizeof(storage)));
        child=xl6ForeignViewBorrowChildV1(rawChild,root,&childPolicy,NULL);
        assert(child && xl6ForeignViewCallEndV1(&call));
        assert(xl6ForeignCallBegin(&errors));
        assert(xl6ForeignViewCallBeginV1(child,&call,&storage,sizeof(storage)));
        assert(xl6ForeignViewReleaseV1(child) && xl6ForeignViewReleaseV1(root));
        assert(storage.self==&storage && priorNative==nativeDestroyed && priorChild==childDestroyed);
        assert(xl6ForeignViewCallEndV1(&call) && !storage.self);
        assert(nativeDestroyed==priorNative+1 && childDestroyed==priorChild+1);
        result=xl6ForeignCallEnd(&errors);
        assert(result.ok && !result.error && !xl6ForeignViewReadLoopPendingV2());
    }
}
typedef struct WorkerScopes {
    XL6_ForeignCallbackScopeV1* callback;
    XL6_ForeignViewCallV1* call;
} WorkerScopes;
static int32 worker(void* raw)
{
    const WorkerScopes* outer=raw;
    assert(!xl6ForeignCallbackActiveV1() && !xl6ForeignContextGetV1(XL6_FOREIGN_CONTEXT_VIEW_CALLS_V1));
    assert(!xl6ForeignCallbackLeaveV1(outer->callback));xrtClearError();
    assert(!xl6ForeignViewCallEndV1(outer->call));
    assert(xrtErrorKind(xrtGetError())==XERR_STATE);xrtClearError();
    for(unsigned i=0;i<1000;++i){
        XL6_ForeignCallbackScopeV1 callback={0};XL6_ForeignCallContextV1 call={0};
        assert(xl6ForeignCallbackEnterV1(&callback) && xl6ForeignContextCallEnterV1(&call,NULL));
        assert(xl6ForeignCallbackActiveV1() && xl6ForeignContextCallContainsV1(&call));
        xl6ForeignContextCallLeaveV1(&call);assert(xl6ForeignCallbackLeaveV1(&callback));
    }
    return 0;
}
static void threads(void)
{
    XL6_ForeignCallbackScopeV1 callback={0};XL6_ForeignCallContextV1 call={0};
    assert(xl6ForeignCallbackEnterV1(&callback) && xl6ForeignContextCallEnterV1(&call,NULL));
    Native* raw=native_create();
    XL6_ForeignView* root=xl6ForeignViewCreateRootV1(raw,&rootDescriptor,NULL);
    XL6_ForeignViewCallV1 active={0};NativeScope storage={0};
    assert(root && xl6ForeignViewCallBeginV1(root,&active,&storage,sizeof(storage)));
    WorkerScopes scopes={&callback,&active};
    xthread* workers[4];for(unsigned i=0;i<4;++i){workers[i]=xrtThreadCreate(worker,&scopes,0);assert(workers[i]);}
    for(unsigned i=0;i<4;++i){assert(xrtThreadWait(workers[i])==XWAIT_OK);xrtThreadDestroy(workers[i]);}
    assert(xl6ForeignCallbackActiveV1() && xl6ForeignContextCallContainsV1(&call));
    assert(raw->depth==1 && xl6ForeignViewCallEndV1(&active) && raw->depth==0);
    xl6ForeignContextCallLeaveV1(&call);assert(xl6ForeignCallbackLeaveV1(&callback));
    assert(xl6ForeignViewReleaseV1(root));
}
#if defined(_WIN32)
typedef struct FiberState {
    void* mainFiber;Native* native;XL6_ForeignView* view;
    XL6_ForeignViewCallV1 call;NativeScope nativeCall;XL6_ForeignCallbackScopeV1 callback;
    bool ran;
} FiberState;
static VOID WINAPI other_fiber(void* data)
{
    FiberState* state=data;
    assert(!xl6ForeignCallbackActiveV1() && !xl6ForeignContextGetV1(XL6_FOREIGN_CONTEXT_VIEW_CALLS_V1));
    assert(!xl6ForeignContextCallContainsV1(&state->call.execution));
    assert(!xl6ForeignViewBorrowChildV1(state->native->children,state->view,&childDescriptor,NULL));xrtClearError();
    assert(!xl6ForeignCallbackLeaveV1(&state->callback));xrtClearError();
    assert(!xl6ForeignViewCallEndV1(&state->call) && state->native->depth==1);xrtClearError();
    NativeScope native={0};XL6_ForeignViewCallV1 call={0};
    assert(xl6ForeignViewCallBeginV1(state->view,&call,&native,sizeof(native)) && state->native->depth==2);
    assert(xl6ForeignViewCallEndV1(&call) && state->native->depth==1);
    assert(xl6ForeignViewDrainV1());state->ran=true;SwitchToFiber(state->mainFiber);abort();
}
#endif
static void fibers(void)
{
#if defined(_WIN32)
    FiberState state={0};state.mainFiber=ConvertThreadToFiber(NULL);assert(state.mainFiber);
    state.native=native_create();native_child(state.native);
    state.view=xl6ForeignViewCreateRootV1(state.native,&rootDescriptor,NULL);assert(state.view);
    assert(xl6ForeignViewCallBeginV1(state.view,&state.call,&state.nativeCall,sizeof(state.nativeCall)));
    assert(xl6ForeignCallbackEnterV1(&state.callback));
    void* fiber=CreateFiber(65536,other_fiber,&state);assert(fiber);SwitchToFiber(fiber);assert(state.ran);
    assert(xl6ForeignCallbackActiveV1() && state.native->depth==1);
    assert(xl6ForeignCallbackLeaveV1(&state.callback) && xl6ForeignViewCallEndV1(&state.call));
    DeleteFiber(fiber);assert(xl6ForeignViewReleaseV1(state.view));assert(ConvertFiberToThread());
    puts("distinct Windows fibers preserve callback/native-call stacks and reject cross-fiber End");
#else
    puts("POSIX uses the thread execution context; Windows fiber case is platform specific");
#endif
}
static void allocation(void)
{
    XL6_ForeignCallbackScopeV1 callback={0};XL6_ForeignCallContextV1 call={0};
    /* Prime OS slots before measuring steady-state language allocator costs. */
    assert(xl6ForeignCallbackEnterV1(&callback) && xl6ForeignContextCallEnterV1(&call,NULL));
    xl6ForeignContextCallLeaveV1(&call);assert(xl6ForeignCallbackLeaveV1(&callback));
    xmemdebugsnapshot before,after;xrtMemDebugSnapshot(&before);
    for(unsigned i=0;i<1000;++i){
        assert(xl6ForeignCallbackEnterV1(&callback) && xl6ForeignContextCallEnterV1(&call,NULL));
        xl6ForeignContextCallLeaveV1(&call);assert(xl6ForeignCallbackLeaveV1(&callback));
    }
    xrtMemDebugSnapshot(&after);
    assert(before.AllocCount==after.AllocCount && before.FreeCount==after.FreeCount && before.ReallocCount==after.ReallocCount);
}
int main(int argc,char** argv)
{
    assert(xrtMemDebugEnabled() || xrtMemDebugEnable(true));xmemdebugsnapshot before,after;xrtMemDebugSnapshot(&before);
    const struct{const char* name;void(*run)(void);} cases[]={ {"scopes",scopes},{"child_read_scope",child_read_scope},
        {"threads",threads},{"fibers",fibers},{"allocation",allocation} };
    bool found=argc==1;
    for(size_t i=0;i<sizeof(cases)/sizeof(cases[0]);++i)if(argc==1 || !strcmp(argv[1],cases[i].name)){found=true;cases[i].run();}
    assert(found && argc<=2);assert(xl6ForeignViewDrainV1());xrtClearError();xrtMemDebugSnapshot(&after);
    assert(before.LiveCount==after.LiveCount && before.LiveBytes==after.LiveBytes);
    assert(before.InvalidFreeCount==after.InvalidFreeCount && before.DoubleFreeCount==after.DoubleFreeCount);
    puts("foreign execution contexts: scope identity, thread/fiber isolation and steady-state allocations passed");return 0;
}
