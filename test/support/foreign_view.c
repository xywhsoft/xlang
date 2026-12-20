#include "foreign_view_native_fixture.h"
#include "src/runtime/xl6_foreign_view_abi.h"
#include "src/runtime/xl6_thread_exit.h"

static void views_and_scopes(void)
{
    Native* raw=native_create(); Native* child=native_child(raw);
    XL6_ForeignView* root=xl6ForeignViewCreateRootV1(raw,&rootDescriptor,&codeOwner); assert(root);
    assert(codeReferences==2);
    NativeScope native={0}; XL6_ForeignViewCallV1 call={0};
    assert(xl6ForeignViewCallBeginV1(root,&call,&native,sizeof(native)) && call.raw==raw);
    XL6_ForeignView* a=xl6ForeignViewBorrowChildV1(child,root,&childDescriptor,&codeOwner); assert(a);
    xmemdebugsnapshot before,after; xrtMemDebugSnapshot(&before);
    assert(xrtMemDebugFailAfter(0));
    XL6_ForeignView* b=xl6ForeignViewBorrowChildV1(child,root,&childDescriptor,&codeOwner); assert(a==b);
    assert(xl6ForeignViewRetainV1(a)==a); xl6ForeignViewReleaseV1(a);
    xl6ForeignViewReleaseV1(b);
    assert(xrtMemDebugFailAfter(-1)); xrtMemDebugSnapshot(&after);
    assert(before.AllocCount==after.AllocCount && before.FreeCount==after.FreeCount && before.ReallocCount==after.ReallocCount);
    XL6_ForeignViewCallV1 copied=call;
    assert(!xl6ForeignViewCallEndV1(&copied)); xrtClearError();
    assert(xl6ForeignViewCallEndV1(&call));
    assert(xl6ForeignViewCallEndV1(&call));
    xerror* recorded=xrtErrorCreate(XERR_TYPE,"test.foreign_view",0,"Callback failed before admission");
    assert(recorded);
    xl6ForeignViewRecordCallbackFailureV1(root,(xl6_error_result){false,recorded});
    assert(!xl6ForeignViewCallBeginV1(a,&call,&native,sizeof(native)));
    assert(xrtGetError()==recorded && !call.self && !call.execution.self && !raw->depth);
    xrtClearError();
    xl6ForeignViewRecordCallbackFailureV1(a,(xl6_error_result){false,NULL});
    assert(!xl6ForeignViewCallBeginV1(root,&call,&native,sizeof(native)));
    assert(!xrtGetError() && !call.self && !call.execution.self && !raw->depth);
    assert(xl6ForeignViewCallBeginV1(a,&call,&native,sizeof(native)));
    xrtMemDebugSnapshot(&before);assert(xrtMemDebugFailAfter(0));
    XL6_ForeignView* owner=xl6ForeignViewBorrowRootV1(raw,a);assert(owner==root && xl6ForeignViewReleaseV1(owner));
    assert(xrtMemDebugFailAfter(-1));xrtMemDebugSnapshot(&after);
    assert(before.AllocCount==after.AllocCount && before.FreeCount==after.FreeCount && before.ReallocCount==after.ReallocCount);
    assert(!xl6ForeignViewBorrowRootV1(child,a));xrtClearError();
    raw->failEnd=true;
    assert(!xl6ForeignViewCallEndV1(&call));
    assert(xrtErrorKind(xrtGetError())==XERR_RANGE && !raw->depth);
    xrtClearError();
    xerror* ambient=xrtErrorCreate(XERR_TYPE,"test.foreign_view",0,"Caller diagnostic");
    assert(ambient);
    xrtSetErrorTake(ambient);
    assert(xl6ForeignViewCallBeginV1(a,&call,&native,sizeof(native)));
    assert(xl6ForeignViewCallEndV1(&call) && xrtGetError()==ambient);
    xrtClearError();
    assert(xl6ForeignViewCallBeginV1(a,&call,&native,sizeof(native)) && call.raw==child);
    unsigned destroyed=childDestroyed;
    assert(xl6ForeignViewCloseV1(a));
    assert(childDestroyed==destroyed && child->closing);
    assert(xl6ForeignViewCallEndV1(&call) && childDestroyed==destroyed+1);
    assert(!xl6ForeignViewCallBeginV1(a,&call,&native,sizeof(native))); xrtClearError();
    xl6ForeignViewReleaseV1(a); xl6ForeignViewReleaseV1(root);
    assert(codeReferences==1 && xl6ForeignViewPendingV1(0)==0);
}
static void existing_root(void)
{
    Native* sourceRaw=native_create();
    Native* resultRaw=native_create();
    Native* unmanaged=native_create();
    XL6_ForeignView* source=xl6ForeignViewCreateRootV1(sourceRaw,&rootDescriptor,&codeOwner);
    XL6_ForeignView* result=xl6ForeignViewCreateRootV1(resultRaw,&rootDescriptor,&codeOwner);
    assert(source && result);
    assert(!xl6ForeignViewFindExistingRootV1(resultRaw,source,&rootDescriptor));
    assert(xrtErrorKind(xrtGetError())==XERR_STATE);xrtClearError();

    NativeScope sourceNative={0},resultNative={0};
    XL6_ForeignViewCallV1 sourceCall={0},resultCall={0};
    assert(xl6ForeignViewCallBeginV1(source,&sourceCall,&sourceNative,sizeof(sourceNative)));
    assert(xl6ForeignViewCallBeginV1(result,&resultCall,&resultNative,sizeof(resultNative)));
    XL6_ForeignViewDescriptorV1 wrong=rootDescriptor;
    wrong.family="native.test.other_root";
    assert(!xl6ForeignViewFindExistingRootV1(resultRaw,source,&wrong));
    assert(xrtErrorKind(xrtGetError())==XERR_STATE);xrtClearError();
    assert(!xl6ForeignViewFindExistingRootV1(unmanaged,source,&rootDescriptor));
    assert(xrtErrorKind(xrtGetError())==XERR_STATE);xrtClearError();

    xmemdebugsnapshot before,after;
    xrtMemDebugSnapshot(&before);
    assert(xrtMemDebugFailAfter(0));
    for(unsigned i=0;i<1000;++i){
        XL6_ForeignView* alias=xl6ForeignViewFindExistingRootV1(resultRaw,source,&rootDescriptor);
        assert(alias==result && xl6ForeignViewReleaseV1(alias));
    }
    assert(xrtMemDebugFailAfter(-1));
    xrtMemDebugSnapshot(&after);
    assert(before.AllocCount==after.AllocCount && before.FreeCount==after.FreeCount &&
        before.ReallocCount==after.ReallocCount);
    XL6_ForeignView* alias=xl6ForeignViewFindExistingRootV1(resultRaw,source,&rootDescriptor);
    assert(alias==result && xl6ForeignViewCloseV1(alias));
    assert(!xl6ForeignViewFindExistingRootV1(resultRaw,source,&rootDescriptor));
    assert(xrtErrorKind(xrtGetError())==XERR_STATE);xrtClearError();
    assert(xl6ForeignViewCallEndV1(&resultCall) && xl6ForeignViewCallEndV1(&sourceCall));
    assert(xl6ForeignViewReleaseV1(alias) && xl6ForeignViewReleaseV1(result) && xl6ForeignViewReleaseV1(source));
    assert(destroy_native(unmanaged));
}

static void native_stack_residency(void)
{
    Native* raw=native_create();
    XL6_ForeignView* root=xl6ForeignViewCreateRootV1(raw,&rootDescriptor,&codeOwner); assert(root);
    XL6_ForeignView* other=xl6ForeignViewCreateRootV1(native_create(),&rootDescriptor,NULL); assert(other);
    raw->capture=xl6ForeignViewRetainV1(root); assert(raw->capture);
    xl6ForeignViewReleaseV1(root);
    XL6_ForeignCallbackScopeV1 callback={0},nested={0};
    assert(xl6ForeignCallbackEnterV1(&callback));
    assert(xl6ForeignCallbackEnterV1(&nested));
    assert(!xl6ForeignCallbackLeaveV1(&callback)); xrtClearError();
    assert(xl6ForeignCallbackLeaveV1(&nested));
    assert(destroy_native(raw));
    assert(codeReferences==2 && xl6ForeignViewPendingV1(0)==1);
    NativeScope scope={0}; XL6_ForeignViewCallV1 call={0};
    assert(xl6ForeignViewCallBeginV1(other,&call,&scope,sizeof(scope)));
    assert(xl6ForeignViewCallEndV1(&call));
    assert(codeReferences==2 && xl6ForeignViewPendingV1(0)==1);
    assert(xl6ForeignViewDrainV1() && codeReferences==2);
    assert(xl6ForeignCallbackLeaveV1(&callback));
    assert(codeReferences==2); /* Still no drop on the native callback tail. */
    assert(xl6ForeignViewDrainV1() && codeReferences==1 && xl6ForeignViewPendingV1(0)==0);
    assert(xl6ForeignViewReleaseV1(other));
}
static void child_call_retirement(void)
{
    for (unsigned observation=0;observation<2;++observation) {
        Native* raw=native_create();
        Native* childRaw=native_child(raw);
        XL6_ForeignView* root=xl6ForeignViewCreateRootV1(raw,&rootDescriptor,&codeOwner);
        XL6_ForeignViewDescriptorV1 descriptor=childDescriptor;
        if (observation) descriptor.Destroy=NULL;
        NativeScope storage={0};XL6_ForeignViewCallV1 call={0};
        assert(root && xl6ForeignViewCallBeginV1(root,&call,&storage,sizeof(storage)));
        XL6_ForeignView* child=xl6ForeignViewBorrowChildV1(childRaw,root,&descriptor,&codeOwner);
        assert(child && xl6ForeignViewCallEndV1(&call));
        assert(xl6ForeignViewCallBeginV1(child,&call,&storage,sizeof(storage)));
        unsigned roots=nativeDestroyed,children=childDestroyed;
        assert(xl6ForeignViewReleaseV1(root) && xl6ForeignViewReleaseV1(child));
        assert(raw->depth==1 && nativeDestroyed==roots && childDestroyed==children);
        assert(codeReferences==3 && xl6ForeignViewPendingV1(0)>0);
        assert(xl6ForeignViewCallEndV1(&call));
        assert(nativeDestroyed==roots+1 && childDestroyed==children+1);
        assert(codeReferences==1 && xl6ForeignViewPendingV1(0)==0);
    }
}
static int32 drop_on_worker(void* raw)
{
    XL6_ForeignView* view=raw;
    xrtownershipref ref=xl6ForeignViewOwnershipV1(view);
    const XL6_OwnershipDomainV1* domains[]={xl6OwnershipDomainForeignViewV1Get()};
    XL6_OwnershipCatalog* catalog=xl6OwnershipCatalogCreateV1(domains,1);assert(catalog);
    xrtownershipscope freeze={0};assert(xrtOwnershipFreezeTryBegin(&freeze));
    const xrtownershipadapterv1* adapter=NULL;const xrtownershippreparationv1* prepare=NULL;
    const XL6_OwnershipFinishV1* finish=NULL;size_t count=0;
    assert(xl6OwnershipCatalogProbeV1(ref,catalog,&adapter,&prepare,&finish)==XL6_OWNERSHIP_ADMISSION_BUSY);
    assert(!adapter && !prepare && !finish && !xl6OwnershipCatalogAdmitsReadV1(ref,catalog));
    assert(!ref.Ops->Count(ref.Data,&count));
    assert(xrtOwnershipScopeEnd(&freeze));xl6OwnershipCatalogDestroyV1(catalog);
    NativeScope native={0}; XL6_ForeignViewCallV1 call={0};
    assert(!xl6ForeignViewCallBeginV1(view,&call,&native,sizeof(native))); xrtClearError();
    assert(!xl6ForeignViewCloseV1(view)); xrtClearError();
    xl6ForeignViewReleaseV1(view);
    assert(xl6ForeignViewPendingV1(0)==1);
    return 0;
}
static void affinity(void)
{
    Native* raw=native_create();
    XL6_ForeignView* root=xl6ForeignViewCreateRootV1(raw,&rootDescriptor,&codeOwner); assert(root);
    unsigned before=nativeDestroyed;
    xthread* thread=xrtThreadCreate(drop_on_worker,root,0); assert(thread);
    assert(xrtThreadWait(thread)==XWAIT_OK); xrtThreadDestroy(thread);
    assert(nativeDestroyed==before && codeReferences==2);
    assert(xl6ForeignViewPendingV1(xrtThreadCurrentId())==1);
    assert(xl6ForeignViewDrainV1() && nativeDestroyed==before+1 && codeReferences==1);
}
static int32 exit_after_callback(void* unused)
{
    (void)unused;
    unsigned before=nativeDestroyed;
    XL6_ForeignCallbackScopeV1 callback={0};
    assert(xl6ForeignCallbackEnterV1(&callback));
    Native* raw=native_create();
    XL6_ForeignView* view=xl6ForeignViewCreateRootV1(raw,&rootDescriptor,&codeOwner);
    assert(view && xl6ForeignViewCloseV1(view) && xl6ForeignViewReleaseV1(view));
    assert(xl6ForeignCallbackLeaveV1(&callback));
    assert(nativeDestroyed==before && xl6ForeignViewPendingV1(xrtThreadCurrentId())==1);
    assert(xl6ThreadExitCurrentV1());
    assert(nativeDestroyed==before+1 && !xl6ForeignViewPendingV1(xrtThreadCurrentId()));
    assert(xl6ThreadExitCurrentV1() && nativeDestroyed==before+1);
    return 0;
}
static void worker_exit(void)
{
    unsigned before=nativeDestroyed;
    xthread* thread=xrtThreadCreate(exit_after_callback,NULL,0); assert(thread);
    assert(xrtThreadWait(thread)==XWAIT_OK); xrtThreadDestroy(thread);
    assert(nativeDestroyed==before+1 && codeReferences==1);
}
static void checked_retry(void)
{
    Native* raw=native_create();
    XL6_ForeignView* root=xl6ForeignViewCreateRootV1(raw,&rootDescriptor,&codeOwner); assert(root);
    raw->failures=1;
    assert(!xl6ForeignViewCloseV1(root) && raw->watch && !raw->closing);
    assert(xrtErrorKind(xrtGetError())==XERR_VALUE); xrtClearError();
    assert(xl6ForeignViewPendingV1(0)==1 && xl6ForeignViewDrainV1());
    xl6ForeignViewReleaseV1(root); assert(codeReferences==1);
    raw=native_create(); root=xl6ForeignViewCreateRootV1(raw,&rootDescriptor,&codeOwner); assert(root);
    raw->failures=1; raw->failWithoutDiagnostic=true; raw->failEnd=true;
    assert(!xl6ForeignViewCloseV1(root));
    assert(!xrtGetError()); /* First NULL-diagnostic failure beats later RangeError. */
    assert(xl6ForeignViewDrainV1()); xl6ForeignViewReleaseV1(root);
    assert(codeReferences==1);
    raw=native_create(); root=xl6ForeignViewCreateRootV1(raw,&rootDescriptor,&codeOwner); assert(root);
    raw->failures=1; raw->failWithoutDiagnostic=true;
    assert(!xl6ForeignViewReleaseV1(root) && !xrtGetError());
    assert(codeReferences==2 && xl6ForeignViewPendingV1(0)==1);
    assert(xl6ForeignViewDrainV1() && codeReferences==1);
}
static bool discover_views(XL6_ModuleOwnershipVisit visit,void* context,void* catalog)
{ (void)catalog; return xl6ForeignViewDiscoverV1(NULL,visit,context); }
static void graph_cycle_case(bool child_capture)
{
    Native* raw=native_create();
    XL6_ForeignView* root=xl6ForeignViewCreateRootV1(raw,&rootDescriptor,NULL); assert(root);
    if (child_capture) {
        Native* child=native_child(raw);
        NativeScope native={0}; XL6_ForeignViewCallV1 call={0};
        assert(xl6ForeignViewCallBeginV1(root,&call,&native,sizeof(native)));
        XL6_ForeignView* view=xl6ForeignViewBorrowChildV1(child,root,&childDescriptor,NULL); assert(view);
        raw->capture=xl6ForeignViewRetainV1(view); assert(raw->capture);
        assert(xl6ForeignViewCallEndV1(&call)); assert(xl6ForeignViewReleaseV1(view));
    } else { raw->capture=xl6ForeignViewRetainV1(root); assert(raw->capture); }
    xl6ForeignViewReleaseV1(root); /* Only the real binding and captured self remain. */
    const XL6_OwnershipDomainV1* domains[]={xl6OwnershipDomainForeignViewV1Get()};
    XL6_OwnershipCatalog* catalog=xl6OwnershipCatalogCreateV1(domains,1); assert(catalog);
    XL6_OwnershipPlan* plan=NULL;
    XL6_OwnershipPlanResult ready=xl6OwnershipPlanTryCreateV6(xl6ForeignViewOwnershipV1(root),
        xl6OwnershipCatalogProbeV1,discover_views,true,catalog,&plan);
    if (ready<=0 || !plan) fprintf(stderr,"view graph admission: result=%d error=%d\n",ready,xrtErrorKind(xrtGetError()));
    assert(ready>0 && plan);
    assert(xl6OwnershipPlanPrepare(plan)==XL6_OWNERSHIP_STEP_READY);
    XL6_OwnershipStepResult finalized=XL6_OWNERSHIP_STEP_BUSY;
    for (unsigned attempt=0;attempt<8 && finalized==XL6_OWNERSHIP_STEP_BUSY;++attempt)
        finalized=xl6OwnershipPlanFinalizeV2(plan);
    assert(finalized==XL6_OWNERSHIP_STEP_READY);
    assert(xl6OwnershipPlanTryCommit(plan)==XL6_OWNERSHIP_PLAN_READY);
    assert(xl6OwnershipPlanFinishV2(plan)==XL6_OWNERSHIP_STEP_READY);
    assert(xl6OwnershipPlanTryDestroy(plan)>0);
    xl6OwnershipCatalogDestroyV1(catalog);
    assert(xl6ForeignViewPendingV1(0)==0);
}
static void graph_cycle(void)
{ graph_cycle_case(false); graph_cycle_case(true); }
static void allocation_rollback(void)
{
    unsigned failures=0;
    for (int64 fail=0;fail<12;++fail) {
        Native* raw=native_create();
        xmemdebugsnapshot before,after; xrtMemDebugSnapshot(&before);
        assert(xrtMemDebugFailAfter(fail));
        XL6_ForeignView* root=xl6ForeignViewCreateRootV1(raw,&rootDescriptor,&codeOwner);
        assert(xrtMemDebugFailAfter(-1)); xrtClearError();
        if (root) { xl6ForeignViewReleaseV1(root); break; }
        ++failures; assert(!raw->watch && codeReferences==1);
        xrtMemDebugSnapshot(&after);
        assert(before.LiveCount==after.LiveCount && before.LiveBytes==after.LiveBytes);
        assert(destroy_native(raw));
    }
    assert(failures>=2);
    for (int64 fail=0;fail<16;++fail) {
        Native* raw=native_create(); Native* child=native_child(raw);
        XL6_ForeignView* root=xl6ForeignViewCreateRootV1(raw,&rootDescriptor,&codeOwner); assert(root);
        NativeScope native={0}; XL6_ForeignViewCallV1 call={0};
        assert(xl6ForeignViewCallBeginV1(root,&call,&native,sizeof(native)));
        xmemdebugsnapshot before,after; xrtMemDebugSnapshot(&before);
        assert(xrtMemDebugFailAfter(fail));
        XL6_ForeignView* view=xl6ForeignViewBorrowChildV1(child,root,&childDescriptor,&codeOwner);
        assert(xrtMemDebugFailAfter(-1)); xrtClearError();
        if (view) xl6ForeignViewReleaseV1(view);
        else {
            assert(!child->watch && codeReferences==2);
            xrtMemDebugSnapshot(&after);
            assert(before.LiveCount==after.LiveCount && before.LiveBytes==after.LiveBytes);
        }
        assert(xl6ForeignViewCallEndV1(&call)); xl6ForeignViewReleaseV1(root);
        if (view) break;
        ++failures;
    }
    printf("foreign view allocation rollback: %u failure prefixes\n",failures);
}
static void exclusive_root(void)
{
    XL6_ForeignViewDescriptorV1 d=rootDescriptor;
    d.watchBytes=0; d.watchAlignment=1; d.Watch=NULL; d.Unwatch=NULL;
    d.callBytes=0; d.callAlignment=1; d.CallBegin=NULL; d.CallEnd=NULL;
    Native* raw=native_create();
    XL6_ForeignView* root=xl6ForeignViewCreateRootV1(raw,&d,&codeOwner); assert(root);
    XL6_ForeignViewCallV1 outer={0},call={0};
    assert(xl6ForeignViewCallBeginV1(root,&outer,NULL,0));
    assert(xl6ForeignViewCallBeginV1(root,&call,NULL,0));
    unsigned before=nativeDestroyed;
    assert(xl6ForeignViewCloseV1(root) && nativeDestroyed==before);
    assert(xl6ForeignViewCallEndV1(&call) && nativeDestroyed==before);
    assert(xl6ForeignViewPendingV1(0)==1);
    assert(xl6ForeignViewCallEndV1(&outer) && nativeDestroyed==before+1);
    xl6ForeignViewReleaseV1(root); assert(codeReferences==1);
}
static bool deferred_destroy(void* raw)
{Native* n=raw;return n->depth>1 ? false:destroy_native(raw);}
static void deferred_active_close(void)
{
    Native* raw=native_create();
    XL6_ForeignViewDescriptorV1 descriptor=rootDescriptor;
    descriptor.flags=XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY;descriptor.Destroy=deferred_destroy;
    descriptor.Watch=NULL;descriptor.Unwatch=NULL;descriptor.watchBytes=0;descriptor.watchAlignment=1;
    XL6_ForeignResultProbeV1 probe={0};
    assert(xl6ForeignResultProbeReserveRootV1(&probe,&descriptor,NULL,&codeOwner,0,1,0));
    assert(probe.descriptor.flags==descriptor.flags && xl6ForeignResultProbeObserveV1(&probe,raw));
    XL6_ForeignView* root=xl6ForeignViewCreateRootProbedV1(raw,&probe,&codeOwner);assert(root);
    assert(xl6ForeignResultProbeEndV1(&probe));
    NativeScope native={0};XL6_ForeignViewCallV1 call={0};
    assert(xl6ForeignViewCallBeginV1(root,&call,&native,sizeof(native)));
    unsigned before=nativeDestroyed;
    assert(xrtMemDebugFailAfter(0));
    assert(xl6ForeignViewCloseV1(root) && !raw->closing && raw->depth==1);
    assert(!xrtMemDebugFailTriggered());xrtMemDebugFailClear();
    /* Model a native child pass which outlives the resident input scope. Its
     * real Busy signal keeps the queued native owner and code lease readable. */
    NativeScope child={0};assert(scope_begin(raw,&child));
    assert(!xl6ForeignViewCallEndV1(&call) && !xrtGetError() && !raw->closing && raw->depth==1);
    assert(nativeDestroyed==before && codeReferences==2 && xl6ForeignViewPendingV1(0)==1);
    assert(!xl6ForeignViewReleaseV1(root) && !xrtGetError() && nativeDestroyed==before);
    assert(!xl6ForeignViewDrainV1() && !xrtGetError() && nativeDestroyed==before);
    assert(scope_end(&child));
    assert(xl6ForeignViewDrainV1() && nativeDestroyed==before+1 && codeReferences==1);
}
static void metadata_and_admission(void)
{
    for (unsigned fault=0;fault<8;++fault) {
        Native* raw=native_create(); XL6_ForeignViewDescriptorV1 d=rootDescriptor;
        if (fault==0) d.size--;
        if (fault==1) d.abiTag=0;
        if (fault==2) d.watchAlignment=3;
        if (fault==3) d.Unwatch=NULL;
        if (fault==4) { d.CallBegin=NULL; d.CallEnd=NULL; d.callBytes=0; d.callAlignment=1; }
        if (fault==5) d.Busy=NULL;
        if (fault==6) d.flags=UINT64_C(16);
        if (fault==7) {d.flags=XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY;d.CallBegin=NULL;d.CallEnd=NULL;d.callBytes=0;d.callAlignment=1;}
        assert(!xl6ForeignViewCreateRootV1(raw,&d,&codeOwner));
        assert(!raw->watch && codeReferences==1); xrtClearError(); assert(destroy_native(raw));
    }
    Native* raw=native_create(); Native* child=native_child(raw);
    XL6_ForeignView* root=xl6ForeignViewCreateRootV1(raw,&rootDescriptor,&codeOwner); assert(root);
    assert(!xl6ForeignViewBorrowChildV1(child,root,&childDescriptor,&codeOwner)); xrtClearError();
    NativeScope native={0}; XL6_ForeignViewCallV1 call={0};
    assert(!xl6ForeignViewCallBeginV1(root,&call,&native,sizeof(native)-1)); xrtClearError();
    _Alignas(NativeScope) unsigned char misaligned[sizeof(NativeScope)+1]={0};
    assert(!xl6ForeignViewCallBeginV1(root,&call,misaligned+1,sizeof(native)));
    assert(xrtErrorKind(xrtGetError())==XERR_STATE && !call.self && !call.execution.self && !raw->depth);
    xrtClearError();
    assert(xl6ForeignViewCallBeginV1(root,&call,&native,sizeof(native)));
    XL6_ForeignView* view=xl6ForeignViewBorrowChildV1(child,root,&childDescriptor,&codeOwner); assert(view);
    XL6_ForeignViewDescriptorV1 other=childDescriptor; other.family="wrong.family";
    assert(!xl6ForeignViewBorrowChildV1(child,root,&other,&codeOwner)); xrtClearError();
    const XL6_OwnershipDomainV1* domains[]={xl6OwnershipDomainForeignViewV1Get()};
    XL6_OwnershipCatalog* catalog=xl6OwnershipCatalogCreateV1(domains,1); assert(catalog);
    const xrtownershipadapterv1* adapter=NULL; const xrtownershippreparationv1* prepare=NULL;
    const XL6_OwnershipFinishV1* finish=NULL;
    assert(xl6OwnershipCatalogProbeV1(xl6ForeignViewOwnershipV1(root),catalog,&adapter,&prepare,&finish)==XL6_OWNERSHIP_ADMISSION_BUSY);
    assert(!adapter && !prepare && !finish);
    assert(xl6ForeignViewCallEndV1(&call));
    /* External native C activity is not in the resident view's active list. */
    assert(scope_begin(raw,&native));
    assert(xl6OwnershipCatalogProbeV1(xl6ForeignViewOwnershipV1(root),catalog,&adapter,&prepare,&finish)==XL6_OWNERSHIP_ADMISSION_BUSY);
    assert(!xl6OwnershipCatalogAdmitsReadV1(xl6ForeignViewOwnershipV1(root),catalog));
    assert(scope_end(&native));
    xl6OwnershipCatalogDestroyV1(catalog);
    xl6ForeignViewReleaseV1(view); xl6ForeignViewReleaseV1(root);
    assert(codeReferences==1);
}
int main(int argc,char** argv)
{
    assert(xrtMemDebugEnable(true));
    xmemdebugsnapshot before,after; xrtMemDebugSnapshot(&before);
    const struct { const char* name; void (*run)(void); } cases[]={
        {"views",views_and_scopes},{"existing-root",existing_root},{"residency",native_stack_residency},
        {"child-retirement",child_call_retirement},{"affinity",affinity},{"worker-exit",worker_exit},
        {"retry",checked_retry},{"graph",graph_cycle},{"allocation",allocation_rollback},
        {"exclusive",exclusive_root},{"admission",metadata_and_admission},{"deferred",deferred_active_close}};
    bool found=argc==1;
    for (size_t i=0;i<sizeof(cases)/sizeof(cases[0]);++i)
        if (argc==1 || !strcmp(argv[1],cases[i].name)) { found=true; cases[i].run(); }
    assert(found && argc<=2);
    xrtClearError(); xrtMemDebugSnapshot(&after);
    assert(codeReferences==1 && xl6ForeignViewPendingV1(0)==0);
    assert(before.LiveCount==after.LiveCount && before.LiveBytes==after.LiveBytes);
    assert(before.InvalidFreeCount==after.InvalidFreeCount && before.DoubleFreeCount==after.DoubleFreeCount);
    puts("foreign view: identity, invalidation, native-stack residency, affinity, retry, graph and rollback passed");
    return 0;
}
