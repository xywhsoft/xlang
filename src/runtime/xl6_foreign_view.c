#include "src/common/xl6_xrt.h"
#include "xl6_foreign_view.h"
#include "xl6_foreign_view_abi.h"
#include "xl6_foreign_scope_view.h"
#include "xl6_foreign_context.h"
#include "xl6_ownership_finalization.h"
#include "xl6_deferred_cleanup.h"
#include "xl6_thread_exit.h"
#include "src/api/xl_foreign_error.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <windows.h>
/* The pinned Windows XRT uses this same OS identifier. */
#define VIEW_THREAD_ID() ((uint64)GetCurrentThreadId())
#else
#define VIEW_THREAD_ID() xrtThreadCurrentId()
#endif

/* Native binding pins are actual owning slots, separate from language value
 * references and temporary physical pins. The root directory is nonowning;
 * its intrusive child list owns one binding pin per still-attached child. */
struct XL6_ForeignView {
    xatomic64 references;
    xatomic64 external;
    xatomic32 closing;
    xatomic32 active;
    xatomic32 nativeLive;
    xatomic32 callbackFailed;
    uint64_t callbackFailures;
    xerror* callbackError;
    uint64 thread;
    const void* claim;
    bool prepared, cleared, binding, watched, unadopted, closeRequested, closeRequesting;
    bool retainableRead; /* Immutable after the root or child is published. */
    void* raw;
    void* identity;
    XL6_ForeignView* owner;
    XL6_ForeignView* children;
    XL6_ForeignView* next;
    XL6_ForeignView** previous;
    XL6_ForeignView* rootsNext;
    XL6_ForeignView** rootsPrevious;
    XL6_ForeignView* workNext;
    unsigned work;
    uint64 attempted;
    XL6_CodeLease* code;
    const XL6_OwnershipDomainV1* nativeDomain;
    XL6_ForeignViewDescriptorV1 descriptor;
    xmap directory;
    void* watchStorage;
    void* closeStorage;
};
enum { VIEW_CLOSE = 1u, VIEW_DETACH = 2u, VIEW_AUTO_CLOSE = 4u };
static xatomic32 viewLock;
static XL6_ForeignView* viewRoots;
static XL6_ForeignView* viewWork;
static XL6_ForeignView** viewWorkTail = &viewWork;
static size_t viewCount;
static xatomic64 viewEpoch;
static xatomic64 viewQueued;

/* These resident fields are aligned and live for the entire pin operation.
 * On x86-64, ordinary loads provide relaxed/acquire ordering and locked
 * updates preserve the ordering of the XRT operations they replace. */
#if defined(__TINYC__) && defined(__x86_64__)
_Static_assert(_Alignof(xatomic32)>=sizeof(uint32),"view status must be aligned");
_Static_assert(_Alignof(xatomic64)>=sizeof(uint64),"view count must be aligned");
#define VIEW_LOAD32(field,order) __extension__ ({ \
    uint32 view_loaded_; \
    __asm__ __volatile__("movl (%1), %0" : "=r"(view_loaded_) : "r"(&(field)->Value) : "memory"); \
    view_loaded_; \
})
#define VIEW_LOAD64(field,order) __extension__ ({ \
    uint64 view_loaded_; \
    __asm__ __volatile__("movq (%1), %0" : "=r"(view_loaded_) : "r"(&(field)->Value) : "memory"); \
    view_loaded_; \
})
#define VIEW_COMPARE_EXCHANGE64(field,expected,value,success,failure) __extension__ ({ \
    uint64* view_expected_=(expected); \
    uint64 view_before_=*view_expected_, view_observed_; \
    __asm__ __volatile__("lock; cmpxchgq %2, (%1)" : "=a"(view_observed_) \
        : "r"(&(field)->Value), "r"((uint64)(value)), "0"(view_before_) : "cc", "memory"); \
    *view_expected_=view_observed_; \
    view_observed_==view_before_; \
})
#define VIEW_FETCH_ADD32(field,value,order) __extension__ ({ \
    uint32 view_before_=(uint32)(value); \
    __asm__ __volatile__("lock; xaddl %0, (%1)" : "+r"(view_before_) \
        : "r"(&(field)->Value) : "cc", "memory"); \
    view_before_; \
})
#define VIEW_FETCH_SUB32(field,value,order) VIEW_FETCH_ADD32(field,0u-(uint32)(value),order)
#elif defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
#define VIEW_XMEMORY_ACQUIRE __ATOMIC_ACQUIRE
#define VIEW_XMEMORY_ACQ_REL __ATOMIC_ACQ_REL
#define VIEW_XMEMORY_RELAXED __ATOMIC_RELAXED
#define VIEW_LOAD32(field,order) __atomic_load_n(&(field)->Value,VIEW_##order)
#define VIEW_LOAD64(field,order) __atomic_load_n(&(field)->Value,VIEW_##order)
#define VIEW_COMPARE_EXCHANGE64(field,expected,value,success,failure) \
    __atomic_compare_exchange_n(&(field)->Value,expected,value,false,VIEW_##success,VIEW_##failure)
#define VIEW_FETCH_ADD32(field,value,order) __atomic_fetch_add(&(field)->Value,value,VIEW_##order)
#define VIEW_FETCH_SUB32(field,value,order) __atomic_fetch_sub(&(field)->Value,value,VIEW_##order)
#else
#define VIEW_LOAD32(field,order) xrtAtomic32Load(field,order)
#define VIEW_LOAD64(field,order) xrtAtomic64Load(field,order)
#define VIEW_COMPARE_EXCHANGE64(field,expected,value,success,failure) \
    xrtAtomic64CompareExchange(field,expected,value,success,failure)
#define VIEW_FETCH_ADD32(field,value,order) xrtAtomic32FetchAdd(field,value,order)
#define VIEW_FETCH_SUB32(field,value,order) xrtAtomic32FetchSub(field,value,order)
#endif

static bool viewDeferredDrain(void);
static XL6_DeferredCleanupV1 viewDeferredCleanup={.Run=viewDeferredDrain};
static bool viewCalls(void)
{ return xl6ForeignContextGetV1(XL6_FOREIGN_CONTEXT_VIEW_CALLS_V1)!=NULL; }
static bool viewIsDraining(void)
{ return xl6ForeignContextGetV1(XL6_FOREIGN_CONTEXT_VIEW_DRAINING_V1)!=NULL; }

#define VIEW_MUTATION_BEGIN(scope) do { if (!xrtOwnershipMutationBegin(scope)) abort(); } while (0)
#define VIEW_MUTATION_END(scope) do { if (!xrtOwnershipScopeEnd(scope)) abort(); } while (0)
static void viewMutationBegin(xrtownershipscope* scope)
{ VIEW_MUTATION_BEGIN(scope); }
static void viewMutationEnd(xrtownershipscope* scope)
{ VIEW_MUTATION_END(scope); }
static void viewLockEnter(void)
{ while (xrtAtomic32Exchange(&viewLock,1,XMEMORY_ACQUIRE)) xrtThreadYield(); }
static void viewLockLeave(void)
{ xrtAtomic32Store(&viewLock,0,XMEMORY_RELEASE); }
static XL6_ForeignView* viewRoot(XL6_ForeignView* view)
{ return view->owner ? view->owner : view; }
static bool viewThreadAdmits(const XL6_ForeignView* root)
{ return !root->thread || root->thread==VIEW_THREAD_ID(); }
static bool viewThreadNeutral(const XL6_ForeignViewDescriptorV1* d)
{ return d && (d->flags&XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF)!=0; }
static bool viewObservationOnly(const XL6_ForeignView* view)
{ return !view->descriptor.Destroy; }
static bool viewHold(const void* raw)
{
    XL6_ForeignView* view=(XL6_ForeignView*)raw;
    if (!view) return false;
    uint64 refs=VIEW_LOAD64(&view->references,XMEMORY_RELAXED);
    do { if (!refs || refs==UINT64_MAX) return false; }
    while (!VIEW_COMPARE_EXCHANGE64(&view->references,&refs,refs+1,XMEMORY_RELAXED,XMEMORY_RELAXED));
    return true;
}
static void viewDrop(const void*,XL6_ForeignView**);
static bool viewPublish(xl6_error_result);
static bool viewRequestClose(XL6_ForeignView*,bool,bool*);
static bool viewReleaseRequested(XL6_ForeignView*,XL6_ForeignView*);

/* Caller already holds a mutation and a real reference to the record. */
static void viewEnqueue(XL6_ForeignView* view,unsigned flags)
{
    /* The global safe-point batch can be detached by a different thread.
     * Check the actual work list on thread exit, independent of that batch. */
    static bool exitRegistered;
    viewLockEnter();
    if (!exitRegistered) {
        if (!xl6ThreadExitRegisterViewsV1(xl6ForeignViewDrainV1)) abort();
        exitRegistered=true;
    }
    if (!view->work) {
        if (!viewHold(view)) abort();
        view->workNext=NULL; *viewWorkTail=view; viewWorkTail=&view->workNext;
        (void)xrtAtomic64FetchAdd(&viewQueued,1,XMEMORY_RELEASE);
    }
    view->work|=flags;
    xl6DeferredCleanupScheduleV1(&viewDeferredCleanup);
    viewLockLeave();
}
static xbytesview viewKey(void* const* raw)
{ return (xbytesview){(const uint8*)raw,sizeof(*raw)}; }

static void viewInvalidate(void* raw)
{
    XL6_ForeignView* view=raw;
    xerror* prior=xrtTakeError();
    xrtownershipscope mutation={0}; viewMutationBegin(&mutation);
    if (view->raw) {
        if (view->owner) (void)xrtMapRemove(&view->owner->directory,viewKey(&view->identity));
        view->raw=NULL;view->watched=false;
        xrtAtomic32Store(&view->nativeLive,0,XMEMORY_RELEASE);
        xrtAtomic32Store(&view->closing,1,XMEMORY_RELEASE);
        if (view->binding) viewEnqueue(view,VIEW_DETACH);
    }
    viewMutationEnd(&mutation);
    xrtClearError(); xrtSetErrorTake(prior);
    /* No record/code release while the native notifier remains on stack. */
}
static void viewStopObserving(XL6_ForeignView* view)
{
    if (!view->raw) return;
    if (view->watched) view->descriptor.Unwatch(view->watchStorage);
    viewInvalidate(view);
}
static void viewOwnerConsumed(XL6_ForeignView* view)
{
    if (!view->owner) {
        /* Consuming this owner's reference can leave a shared payload alive.
         * Its other owners keep observing it, but this directory must retire. */
        for (XL6_ForeignView* child=view->children;child;child=child->next)
            if (viewObservationOnly(child)) viewStopObserving(child);
    }
    if (!view->watched) viewInvalidate(view);
}
static bool viewAlignment(size_t bytes,size_t alignment)
{
    return alignment && !(alignment&(alignment-1)) && alignment<=_Alignof(max_align_t) &&
        _Alignof(max_align_t)%alignment==0 && (!bytes || bytes%alignment==0);
}
static bool viewDescriptorValid(const XL6_ForeignViewDescriptorV1* d,bool root)
{
    if (!d || d->size!=sizeof(*d) || d->abiTag!=XL6_FOREIGN_VIEW_V1_TAG ||
        !d->family || !*d->family || (!d->Destroy && (root || d->DestroyUnadopted)) || !!d->Watch!=!!d->Unwatch ||
        (d->flags&~(XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY|XL6_FOREIGN_VIEW_RELIABLE_OWNED_WATCH|XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE|XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE|XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE|XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF|XL6_FOREIGN_VIEW_RETAINABLE_READ_SCOPE)) ||
        (viewThreadNeutral(d) && (!root || d->flags!=XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF ||
          d->Watch || d->CallBegin || d->TraceRaw || d->Busy || d->RequestClose)) ||
        ((d->flags&XL6_FOREIGN_VIEW_RETAINABLE_READ_SCOPE) && (!root ||
          d->flags!=(XL6_FOREIGN_VIEW_RETAINABLE_READ_SCOPE|XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY) ||
          d->Watch || d->TraceRaw || d->Busy || d->RequestClose)) ||
        ((d->flags&XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE) && (!root || !d->Busy || !d->CallBegin)) ||
        ((d->flags&XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE) && !root) ||
        ((d->flags&XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE) &&
         (!root || !(d->flags&XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE))) ||
        (d->RequestClose && !root) ||
        ((d->flags&XL6_FOREIGN_VIEW_RELIABLE_OWNED_WATCH) && (!root || !d->Watch)) ||
        ((d->flags&XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY) && (!root || !d->CallBegin || !d->CallEnd)) ||
        !viewAlignment(d->watchBytes,d->watchAlignment) ||
        (d->Watch ? !d->watchBytes : d->watchBytes!=0) ||
        !!d->CallBegin!=!!d->CallEnd || !viewAlignment(d->callBytes,d->callAlignment) ||
        (d->CallBegin ? !d->callBytes : d->callBytes!=0)) return false;
    if (root) return !d->Watch || (d->CallBegin && d->Busy);
    return d->Watch && !d->CallBegin && !d->TraceRaw && !d->Busy;
}
static bool viewAppendStorage(size_t* bytes,size_t size,size_t alignment,size_t* offset)
{
    size_t padding=(alignment-(*bytes%alignment))%alignment;
    if (padding>SIZE_MAX-*bytes || size>SIZE_MAX-*bytes-padding) return false;
    *offset=*bytes+padding; *bytes=*offset+size; return true;
}
/* The caller has validated the descriptor before any native ownership transfer. */
static XL6_ForeignView* viewAllocateReserved(const XL6_ForeignViewDescriptorV1* d,
    const XL6_CodeOwner* codeOwner,bool root)
{
    size_t bytes=sizeof(XL6_ForeignView),watchOffset,callOffset;
    if (!viewAppendStorage(&bytes,d->watchBytes,d->watchAlignment,&watchOffset) ||
        !viewAppendStorage(&bytes,root ? d->callBytes : 0,d->callAlignment,&callOffset)) {
        xrtSetErrorKind(XERR_RANGE); return NULL;
    }
    XL6_ForeignView* view=xrtCalloc(1,bytes);
    if (!view) return NULL;
    view->descriptor=*d;
    view->watchStorage=d->watchBytes ? (char*)view+watchOffset : NULL;
    view->closeStorage=root && d->callBytes ? (char*)view+callOffset : NULL;
    XL6_CodeLeaseAdmission admission=xl6CodeLeaseAcquireScoped(codeOwner,&view->code);
    if (admission!=XL6_CODE_LEASE_ACQUIRED) {
        xrtFree(view);
        if (admission!=XL6_CODE_LEASE_RESOURCE_FAILURE) xrtSetErrorKind(XERR_STATE);
        return NULL;
    }
    view->thread=viewThreadNeutral(d) ? 0 : xrtThreadCurrentId();
    xrtAtomic64Init(&view->references,1); xrtAtomic64Init(&view->external,0);
    xrtAtomic32Init(&view->closing,0); xrtAtomic32Init(&view->active,0);
    xrtAtomic32Init(&view->nativeLive,0);
    xrtAtomic32Init(&view->callbackFailed,0);
    return view;
}
static XL6_ForeignView* viewAllocate(void* raw,const XL6_ForeignViewDescriptorV1* d,
    const XL6_CodeOwner* codeOwner,bool root)
{
    if(!raw || !viewDescriptorValid(d,root)){xrtSetErrorKind(XERR_ARGUMENT);return NULL;}
    XL6_ForeignView* view=viewAllocateReserved(d,codeOwner,root);
    if(view){view->raw=raw;view->identity=raw;xrtAtomic32Store(&view->nativeLive,1,XMEMORY_RELEASE);}
    return view;
}
static bool viewDomainValid(const XL6_OwnershipDomainV1* domain)
{return !domain || (xl6OwnershipDomainValidV1(domain) && !domain->Load && domain->Resolve && domain->AdmitsRead);}
/* No allocation or user operation: publish the one actual native-owner pin. */
static void viewPublishReservedRoot(XL6_ForeignView* view,void* raw)
{
    const XL6_ForeignViewDescriptorV1* descriptor=&view->descriptor;
    view->retainableRead=view->thread && !view->nativeDomain && !descriptor->flags &&
        !descriptor->CallBegin && !descriptor->CallEnd && !descriptor->Watch && !descriptor->RequestClose;
    xrtownershipscope mutation={0};viewMutationBegin(&mutation);
    view->raw=raw;view->identity=raw;xrtAtomic32Store(&view->nativeLive,1,XMEMORY_RELEASE);
    if(!viewHold(view))abort();
    view->binding=true;
    viewLockEnter();view->rootsNext=viewRoots;view->rootsPrevious=&viewRoots;
    if(viewRoots)viewRoots->rootsPrevious=&view->rootsNext;
    viewRoots=view;++viewCount;viewLockLeave();viewMutationEnd(&mutation);
}
/* Watch's bool reports physical attachment. Its independent checked failure
 * may reject ordinary admission without discarding the now-observed owner. */
static bool viewObserveReservedRoot(XL6_ForeignView* view)
{
    if (!view->descriptor.Watch && view->raw && !xrtGetError()) return true;
    xl6_error_scope errors={0};if(!xl6ErrorScopeBegin(&errors))return false;
    bool watched=!view->descriptor.Watch || view->descriptor.Watch(view->raw,view->watchStorage,viewInvalidate,view);
    if(watched && view->descriptor.Watch && view->raw)view->watched=true;
    if(!watched || !view->raw || xrtGetError())xl6ErrorScopeCaptureFailure(&errors);
    return viewPublish(xl6ErrorScopeEnd(&errors));
}
static void viewFreeReserved(XL6_ForeignView* view)
{
    XL6_CodeLease* code=view->code;
    xrtFree(view); xl6CodeLeaseRelease(code);
}
static void viewDiscardUnpublished(XL6_ForeignView* view)
{
    if (!view) return;
    if (!view->owner) xrtMapUnit(&view->directory);
    viewFreeReserved(view);
}
static void viewDiscardUnpublishedChild(XL6_ForeignView* view)
{
    xerror* failure=xrtTakeError();
    if (view->watched) view->descriptor.Unwatch(view->watchStorage);
    viewFreeReserved(view);
    if (failure) {
        xrtClearError();
        xrtSetErrorTake(failure);
    }
}
static XL6_ForeignView* viewAcceptRoot(XL6_ForeignView* view,void* raw,const XL6_ForeignViewDescriptorV1* d,
    const XL6_OwnershipDomainV1* domain,const XL6_ForeignResultProbeV1* probe)
{
    if (!view->thread && domain) { viewDiscardUnpublished(view); xrtSetErrorKind(XERR_ARGUMENT); return NULL; }
    view->nativeDomain=domain;
    if (!xrtMapInit(&view->directory,sizeof(XL6_ForeignView*))) { viewDiscardUnpublished(view); return NULL; }
    /* Lease admission can invoke host code. The factory observer must still
     * identify a live output before any native Watch dereferences its address. */
    if(probe && !xl6ForeignResultProbeAliveV1(probe)) {
        xrtSetErrorKind(XERR_STATE);viewDiscardUnpublished(view);return NULL;
    }
    /* There is no observer to invoke for an unpublished watchless root.
     * Route an ambient diagnostic through the original restore operation. */
    if (d->Watch || xrtGetError()) {
        xl6_error_scope observation={0};
        if(!xl6ErrorScopeBegin(&observation)){viewDiscardUnpublished(view);return NULL;}
        bool watched=!d->Watch || d->Watch(raw,view->watchStorage,viewInvalidate,view);
        if(!watched || !view->raw || xrtGetError())xl6ErrorScopeCaptureFailure(&observation);
        xl6_error_result observed=xl6ErrorScopeEnd(&observation);
        if(!observed.ok){
            if(watched && d->Unwatch)d->Unwatch(view->watchStorage);
            viewDiscardUnpublished(view);(void)viewPublish(observed);return NULL;
        }
        view->watched=d->Watch!=NULL;
    }
    /* These direct host APIs transfer their caller's native owner only after
     * successful observation. Factory APIs use a pre-existing reservation. */
    viewPublishReservedRoot(view,raw);
    xrtAtomic64Store(&view->external,1,XMEMORY_RELEASE);
    return view;
}
static XL6_ForeignView* viewCreateRoot(void* raw,const XL6_ForeignViewDescriptorV1* d,
    const XL6_OwnershipDomainV1* domain,const XL6_CodeOwner* codeOwner,const XL6_ForeignResultProbeV1* probe)
{
    if(!viewDomainValid(domain)){
        xrtSetErrorKind(XERR_ARGUMENT);return NULL;
    }
    if(!xl6ForeignContextReadyV1())return NULL;
    XL6_ForeignView* view=viewAllocate(raw,d,codeOwner,true);
    return view ? viewAcceptRoot(view,raw,d,domain,probe) : NULL;
}
XL6_ForeignView* xl6ForeignViewCreateRootV1(const void* raw,const XL6_ForeignViewDescriptorV1* descriptor,
    const XL6_CodeOwner* codeOwner)
{return viewCreateRoot((void*)raw,descriptor,NULL,codeOwner,NULL);}
XL6_ForeignView* xl6ForeignViewCreateRootWithDomainV1(const void* raw,const XL6_ForeignViewDescriptorV1* descriptor,
    const XL6_OwnershipDomainV1* domain,const XL6_CodeOwner* codeOwner)
{return viewCreateRoot((void*)raw,descriptor,domain,codeOwner,NULL);}
XL6_ForeignView* xl6ForeignViewCreateRootFromLeaseV1(const void* raw,const XL6_ForeignViewDescriptorV1* descriptor,
    const XL6_OwnershipDomainV1* domain,XL6_CodeLease* parent)
{
    if(!viewDomainValid(domain)){
        xrtSetErrorKind(XERR_ARGUMENT);return NULL;
    }
    if(!xl6ForeignContextReadyV1())return NULL;
    /* A real accepted capability may be continued after root admission closes.
     * Retain it before observation; never reacquire its host or call user code
     * to rediscover residency. NULL is an explicit externally-resident promise. */
    XL6_ForeignView* view=viewAllocate((void*)raw,descriptor,NULL,true);
    if(!view)return NULL;
    view->code=xl6CodeLeaseRetain(parent);
    return viewAcceptRoot(view,(void*)raw,descriptor,domain,NULL);
}
XL6_ForeignView* xl6ForeignViewCreateRootProbedV1(const void* raw,XL6_ForeignResultProbeV1* probe,const XL6_CodeOwner* owner)
{
    (void)owner;
    if(!probe || !probe->reservedRoot || probe->identity!=raw){xrtSetErrorKind(XERR_STATE);return NULL;}
    return xl6ForeignResultProbeMaterializeRootV1(probe);
}
XL6_ForeignView* xl6ForeignViewCreateRootWithDomainProbedV1(const void* raw,XL6_ForeignResultProbeV1* probe,
    const XL6_OwnershipDomainV1* domain,const XL6_CodeOwner* owner)
{
    (void)owner;
    if(!probe || !probe->reservedRoot || probe->identity!=raw || probe->reservedRoot->nativeDomain!=domain){xrtSetErrorKind(XERR_STATE);return NULL;}
    return xl6ForeignResultProbeMaterializeRootV1(probe);
}
/* Copy only an existing language reference. Do not revive native-only pins. */
static inline bool viewRetainExternal(XL6_ForeignView* view,XL6_ForeignView* root,bool* range)
{
    uint64 external=xrtAtomic64Load(&root->external,XMEMORY_RELAXED);
    while(external){
        if(external==UINT64_MAX){*range=true;break;}
        if(xrtAtomic64CompareExchange(&root->external,&external,external+1,XMEMORY_RELAXED,XMEMORY_RELAXED)){
            if(viewHold(view))return true;
            xrtAtomic64FetchSub(&root->external,1,XMEMORY_RELAXED);
            *range=true;
            break;
        }
    }
    return false;
}

XL6_ForeignView* xl6ForeignViewRetainV1(XL6_ForeignView* view)
{
    if (!view) return NULL;
    XL6_ForeignView* root=viewRoot(view);
    xrtownershipscope mutation={0}; viewMutationBegin(&mutation);
    bool range=false;
    bool ok=viewRetainExternal(view,root,&range);
    if(!ok && !range){
        /* A physical native pin may promote an unrequested automatic close.
         * Serialize zero-to-one promotion with request acceptance; copying a
         * genuinely held language reference keeps the ordinary atomic path. */
        viewLockEnter();uint64 external=xrtAtomic64Load(&root->external,XMEMORY_RELAXED);
        for(;;){
            if(!external && (root->closeRequesting || view->closeRequesting ||
               xrtAtomic32Load(&root->closing,XMEMORY_ACQUIRE) || xrtAtomic32Load(&view->closing,XMEMORY_ACQUIRE)))break;
            if(external==UINT64_MAX){range=true;break;}
            if(xrtAtomic64CompareExchange(&root->external,&external,external+1,XMEMORY_RELAXED,XMEMORY_RELAXED)){
                ok=viewHold(view);
                if(!ok){xrtAtomic64FetchSub(&root->external,1,XMEMORY_RELAXED);range=true;}
                break;
            }
        }
        viewLockLeave();
    }
    if (ok && viewObservationOnly(view) &&
        xrtAtomic64FetchAdd(&view->external,1,XMEMORY_RELAXED)==UINT64_MAX) abort();
    viewMutationEnd(&mutation);
    if(!ok)xrtSetErrorKind(range ? XERR_RANGE:XERR_STATE);
    return ok ? view:NULL;
}
static bool viewChildOwnerOpen(const XL6_ForeignView* root)
{
    return root->raw && !xrtAtomic32Load(&root->closing,XMEMORY_ACQUIRE);
}
static XL6_ForeignView* viewRetainPublishedChild(XL6_ForeignView* found,
    const XL6_ForeignViewDescriptorV1* descriptor)
{
    if (strcmp(found->descriptor.family,descriptor->family) ||
        viewObservationOnly(found)!=(descriptor->Destroy==NULL)) {
        xrtSetErrorKind(XERR_TYPE);
        return NULL;
    }
    if (viewObservationOnly(found) && !viewChildOwnerOpen(found)) {
        xrtSetErrorKind(XERR_STATE);
        return NULL;
    }
    return xl6ForeignViewRetainV1(found);
}
XL6_ForeignView* xl6ForeignViewBorrowChildV1(const void* identity,XL6_ForeignView* owner,
    const XL6_ForeignViewDescriptorV1* d,const XL6_CodeOwner* codeOwner)
{
    void* raw=(void*)identity;
    if (!raw || !owner || !viewDescriptorValid(d,false)) { xrtSetErrorKind(XERR_ARGUMENT); return NULL; }
    XL6_ForeignView* root=viewRoot(owner);
    if (!root->descriptor.CallBegin) { xrtSetErrorKind(XERR_TYPE); return NULL; }
    if (root->thread!=xrtThreadCurrentId() || !xl6ForeignContextCallOwnsV1(root) || !xrtAtomic32Load(&root->active,XMEMORY_ACQUIRE) ||
        !viewChildOwnerOpen(root)) {
        xrtSetErrorKind(XERR_STATE); return NULL;
    }
    XL6_ForeignView* const* found=xrtMapConstGet(&root->directory,viewKey(&raw));
    if (found) return viewRetainPublishedChild(*found,d);
    bool observationOnly=d->Destroy==NULL;
    XL6_ForeignView* view=viewAllocate(raw,d,observationOnly ? NULL : codeOwner,false);
    if (!view) return NULL;
    if (!viewChildOwnerOpen(root)) {
        xrtSetErrorKind(XERR_STATE);viewDiscardUnpublishedChild(view);return NULL;
    }
    if (!observationOnly) {
        /* A lease callback may already have published the same native child. */
        found=xrtMapConstGet(&root->directory,viewKey(&raw));
        if (found) {
            XL6_ForeignView* existing=viewRetainPublishedChild(*found,d);
            viewDiscardUnpublishedChild(view);
            return existing;
        }
    }
    bool watched=d->Watch(raw,view->watchStorage,viewInvalidate,view);
    if (watched && view->raw) view->watched=true;
    if (!watched || !view->raw || xrtGetError()) {
        if (!xrtGetError()) xrtSetErrorKind(XERR_STATE);
        viewDiscardUnpublishedChild(view);return NULL;
    }
    if (observationOnly && codeOwner) {
        /* A live document can replace its contents from host lease callbacks.
         * The unpublished watcher sees invalidation without touching the directory. */
        XL6_CodeLeaseAdmission admission=xl6CodeLeaseAcquireScoped(codeOwner,&view->code);
        if (admission!=XL6_CODE_LEASE_ACQUIRED || !view->raw || !viewChildOwnerOpen(root) || xrtGetError()) {
            if (!xrtGetError()) xrtSetErrorKind(XERR_STATE);
            viewDiscardUnpublishedChild(view);return NULL;
        }
        found=xrtMapConstGet(&root->directory,viewKey(&raw));
        if (found) {
            XL6_ForeignView* existing=viewRetainPublishedChild(*found,d);
            viewDiscardUnpublishedChild(view);
            if (existing && (!viewChildOwnerOpen(existing) || !viewChildOwnerOpen(root) || xrtGetError())) {
                if (!xrtGetError()) xrtSetErrorKind(XERR_STATE);
                (void)xl6ForeignViewReleaseV1(existing);
                return NULL;
            }
            return existing;
        }
    }
    view->owner=root;
    view->retainableRead=observationOnly && root->thread && !root->nativeDomain &&
        (root->descriptor.flags&XL6_FOREIGN_VIEW_RETAINABLE_READ_SCOPE);
    xrtownershipscope mutation={0}; viewMutationBegin(&mutation);
    bool added=xrtMapSet(&root->directory,viewKey(&raw),&view);
    viewMutationEnd(&mutation);
    if (!added) {
        viewDiscardUnpublishedChild(view);return NULL;
    }
    viewMutationBegin(&mutation);
    if (!viewHold(root) || !viewHold(view)) abort();
    view->binding=true;
    view->next=root->children; view->previous=&root->children;
    if (view->next) view->next->previous=&view->next;
    root->children=view;
    if (observationOnly) xrtAtomic64Store(&view->external,1,XMEMORY_RELAXED);
    uint64 external=xrtAtomic64FetchAdd(&root->external,1,XMEMORY_RELAXED);
    if (external==UINT64_MAX) abort();
    viewLockEnter(); ++viewCount; viewLockLeave();
    viewMutationEnd(&mutation);
    return view;
}
XL6_ForeignView* xl6ForeignViewBorrowRootV1(const void* raw,XL6_ForeignView* source)
{
    if(!raw || !source){xrtSetErrorKind(XERR_ARGUMENT);return NULL;}
    XL6_ForeignView* root=viewRoot(source);
    if(!viewThreadAdmits(root) || !xl6ForeignContextCallOwnsV1(root) ||
        !root->raw || raw!=root->raw || root->claim || root->cleared ||
        xrtAtomic32Load(&root->closing,XMEMORY_ACQUIRE)){
        xrtSetErrorKind(XERR_STATE);return NULL;
    }
    return xl6ForeignViewRetainV1(root);
}
static bool viewSameRootPolicy(const XL6_ForeignViewDescriptorV1* a,const XL6_ForeignViewDescriptorV1* b)
{
    return a->Destroy==b->Destroy && a->Watch==b->Watch && a->Unwatch==b->Unwatch &&
        a->CallBegin==b->CallBegin && a->CallEnd==b->CallEnd && a->TraceRaw==b->TraceRaw &&
        a->Busy==b->Busy && a->RequestClose==b->RequestClose && a->DestroyUnadopted==b->DestroyUnadopted &&
        a->flags==b->flags && a->watchBytes==b->watchBytes && a->watchAlignment==b->watchAlignment &&
        a->callBytes==b->callBytes && a->callAlignment==b->callAlignment && !strcmp(a->family,b->family);
}

XL6_ForeignView* xl6ForeignViewFindExistingRootV1(const void* raw,XL6_ForeignView* source,
    const XL6_ForeignViewDescriptorV1* descriptor)
{
    if(!raw || !source || !viewDescriptorValid(descriptor,true) || !descriptor->Watch){
        xrtSetErrorKind(XERR_ARGUMENT);
        return NULL;
    }
    uint64 thread=xrtThreadCurrentId();
    if(source->owner || source->thread!=thread || !source->descriptor.CallBegin ||
        !xl6ForeignContextCallOwnsV1(source)){
        xrtSetErrorKind(XERR_STATE);
        return NULL;
    }
    XL6_ForeignView* match=NULL;
    bool range=false;
    xrtownershipscope mutation={0};
    viewMutationBegin(&mutation);
    viewLockEnter();
    for(XL6_ForeignView* root=viewRoots;root;root=root->rootsNext){
        if(root->thread!=thread || root->raw!=raw || !root->watched || root->unadopted ||
            root->claim || root->cleared || root->closeRequesting ||
            xrtAtomic32Load(&root->closing,XMEMORY_ACQUIRE) || !viewSameRootPolicy(&root->descriptor,descriptor))continue;
        if(match){match=NULL;break;}
        match=root;
    }
    if(match && !viewRetainExternal(match,match,&range))match=NULL;
    viewLockLeave();
    viewMutationEnd(&mutation);
    if(!match)xrtSetErrorKind(range ? XERR_RANGE:XERR_STATE);
    return match;
}

/* A final call pin can carry the record's existing owner reference through
 * code release and drop it at the end of the physical call. */
static void viewDrop(const void* raw,XL6_ForeignView** retainedOwner)
{
    XL6_ForeignView* view=(XL6_ForeignView*)raw;
    if (!view) return;
    xrtownershipscope mutation={0}; viewMutationBegin(&mutation);
    uint64 refs=xrtAtomic64FetchSub(&view->references,1,XMEMORY_ACQ_REL);
    if (!refs) abort();
    if (refs!=1) { viewMutationEnd(&mutation); return; }
    if (view->binding || view->work || view->children || view->raw) abort();
    XL6_ForeignView* owner=view->owner;
    XL6_CodeLease* code=view->code;
    viewLockEnter();
    bool callbackFailed=xrtAtomic32Load(&view->callbackFailed,XMEMORY_RELAXED)!=0;
    xerror* callbackError=view->callbackError;view->callbackError=NULL;
    xrtAtomic32Store(&view->callbackFailed,0,XMEMORY_RELEASE);
    if (view->rootsPrevious) {
        *view->rootsPrevious=view->rootsNext;
        if (view->rootsNext) view->rootsNext->rootsPrevious=view->rootsPrevious;
    }
    if (!viewCount) abort();
    --viewCount;
    viewLockLeave(); viewMutationEnd(&mutation);
    if(callbackFailed)xl6ErrorScopePropagateFailure((xl6_error_result){false,callbackError});
    if (!owner) xrtMapUnit(&view->directory);
    xrtFree(view);
    if (!retainedOwner) viewDrop(owner,NULL);
    xl6CodeLeaseRelease(code);
    if (retainedOwner) *retainedOwner=owner;
}
XL6_ForeignView* xl6ForeignViewNativePinV1(XL6_ForeignView* view)
{
    if(!view){xrtSetErrorKind(XERR_ARGUMENT);return NULL;}
    XL6_ForeignView* root=viewRoot(view);
    xrtownershipscope mutation={0};viewMutationBegin(&mutation);
    bool ok=viewThreadAdmits(root) && !root->claim && !root->cleared &&
        !xrtAtomic32Load(&root->closing,XMEMORY_ACQUIRE) &&
        xrtAtomic32Load(&root->nativeLive,XMEMORY_ACQUIRE) && viewHold(root);
    viewMutationEnd(&mutation);
    if(!ok)xrtSetErrorKind(XERR_STATE);
    return ok?root:NULL;
}
bool xl6ForeignViewRetainCodeLeaseV1(XL6_ForeignView* view,XL6_CodeLease** output)
{
    if(!output){xrtSetErrorKind(XERR_ARGUMENT);return false;}
    *output=NULL;
    if(!view){xrtSetErrorKind(XERR_ARGUMENT);return false;}
    xrtownershipscope mutation={0};viewMutationBegin(&mutation);
    /* Only the exact owning root qualifies. A child's own code is not a
     * substitute for its parent's complete transitive resource capability. */
    bool ok=!view->owner && viewThreadAdmits(view) &&
        !view->claim && !view->cleared && !view->unadopted &&
        !xrtAtomic32Load(&view->closing,XMEMORY_ACQUIRE) &&
        xrtAtomic32Load(&view->nativeLive,XMEMORY_ACQUIRE);
    if(ok)*output=xl6CodeLeaseRetain(view->code);
    viewMutationEnd(&mutation);
    if(!ok)xrtSetErrorKind(XERR_STATE);
    return ok;
}
void xl6ForeignViewNativeUnpinV1(XL6_ForeignView* root)
{ viewDrop(root,NULL); }
bool xl6ForeignViewReleaseV1(XL6_ForeignView* view)
{
    if (!view) return true;
    XL6_ForeignView* root=viewRoot(view);
    xrtownershipscope mutation={0}; viewMutationBegin(&mutation);
    uint64 external=xrtAtomic64FetchSub(&root->external,1,XMEMORY_ACQ_REL);
    if (!external) abort();
    if (viewObservationOnly(view)) {
        uint64 aliases=xrtAtomic64FetchSub(&view->external,1,XMEMORY_ACQ_REL);
        if (!aliases) abort();
        if (aliases==1 && xrtAtomic32Load(&view->nativeLive,XMEMORY_ACQUIRE))
            viewEnqueue(view,VIEW_AUTO_CLOSE);
    }
    bool request=external==1 && xrtAtomic32Load(&root->nativeLive,XMEMORY_ACQUIRE);
    if(request){
        if(root->descriptor.RequestClose && !root->unadopted && !xrtAtomic32Load(&root->closing,XMEMORY_ACQUIRE))
            viewEnqueue(root,VIEW_AUTO_CLOSE);
        else{xrtAtomic32Store(&root->closing,1,XMEMORY_RELEASE);viewEnqueue(root,VIEW_CLOSE);}
    }
    viewMutationEnd(&mutation);
    if(request && root->descriptor.RequestClose && !root->unadopted && root->thread==xrtThreadCurrentId())
        return viewReleaseRequested(view,root);
    viewDrop(view,NULL);
    return xl6ForeignViewDrainV1();
}

/* The caller holds a pin and has entered an ownership mutation. A final
 * release or a concurrent reference change stays on the checked path. */
static bool viewTryDropNonfinal(XL6_ForeignView* view)
{
    uint64 refs=VIEW_LOAD64(&view->references,XMEMORY_RELAXED);
    return refs>1 && VIEW_COMPARE_EXCHANGE64(&view->references,&refs,refs-1,
        XMEMORY_ACQ_REL,XMEMORY_RELAXED);
}

static void viewDropCallPin(XL6_ForeignView* view)
{
    XL6_ForeignView* owner=NULL;
    viewDrop(view,&owner);
    if (owner) viewDrop(owner,NULL);
}

static bool viewEndPinnedCall(XL6_ForeignView* view,XL6_ForeignView* root,
    XL6_ForeignCallContextV1* execution)
{
    if (!xl6ForeignContextCallContainsV1(execution)) abort();
    xrtownershipscope mutation={0}; VIEW_MUTATION_BEGIN(&mutation);
    if (!VIEW_FETCH_SUB32(&root->active,1,XMEMORY_ACQ_REL)) abort();
    bool released=viewTryDropNonfinal(view);
    VIEW_MUTATION_END(&mutation);
    if (!released) viewDropCallPin(view);
    bool nested=execution->older || execution->newer;
    /* Only a checked release can have run code since verifying membership. */
    if (released) xl6ForeignContextCallUnlinkV1(execution);
    else xl6ForeignContextCallLeaveV1(execution);
    return nested;
}

/* A published failure may have been consumed before we acquire the lock. */
static bool viewCheckPendingCallbackFailure(XL6_ForeignView* root)
{
    xrtownershipscope mutation={0};viewMutationBegin(&mutation);viewLockEnter();
    bool failed=xrtAtomic32Load(&root->callbackFailed,XMEMORY_RELAXED)!=0;
    xerror* error=root->callbackError;root->callbackError=NULL;
    xrtAtomic32Store(&root->callbackFailed,0,XMEMORY_RELEASE);
    viewLockLeave();viewMutationEnd(&mutation);
    if(failed)xrtSetErrorTake(error);
    return !failed;
}

bool xl6ForeignViewCallBeginV1(XL6_ForeignView* view,XL6_ForeignViewCallV1* scope,
    void* storage,size_t bytes)
{
    if (!view || !scope || scope->self || scope->view || scope->root || scope->raw || scope->nativeStorage ||
        scope->execution.self || scope->execution.older || scope->execution.newer || scope->execution.owner) {
        xrtSetErrorKind(XERR_ARGUMENT); return false;
    }
    XL6_ForeignView* root=view->owner;
    if (!root) root=view;
    const XL6_ForeignViewDescriptorV1* d=&root->descriptor;
    uint64 thread=root->thread;
    /* Descriptor admission verifies a nonzero power-of-two alignment. */
    if ((thread && thread!=VIEW_THREAD_ID()) || bytes!=d->callBytes ||
        (d->CallBegin ? !storage || ((uintptr_t)storage & (d->callAlignment-1)) : storage!=NULL)) {
        xrtSetErrorKind(XERR_STATE); return false;
    }
    if(VIEW_LOAD32(&root->callbackFailed,XMEMORY_ACQUIRE) && !viewCheckPendingCallbackFailure(root))return false;
    if(!xl6ForeignContextCallEnterV1(&scope->execution,root))return false;
    bool separateRoot=root!=view;
    xrtownershipscope mutation={0}; VIEW_MUTATION_BEGIN(&mutation);
    if (!thread) viewLockEnter();
    bool ok=!root->unadopted && !root->closeRequesting && !root->claim && !root->prepared && root->raw &&
        !view->cleared && !VIEW_LOAD32(&root->closing,XMEMORY_ACQUIRE) &&
        (!separateRoot || (!view->closeRequesting && !view->claim && view->raw &&
            !VIEW_LOAD32(&view->closing,XMEMORY_ACQUIRE))) &&
        VIEW_LOAD32(&root->active,XMEMORY_RELAXED)!=UINT32_MAX;
    if (ok) {
        /* A published child owns its root until the child record is freed. */
        ok=viewHold(view);
        if (ok) VIEW_FETCH_ADD32(&root->active,1,XMEMORY_RELAXED);
    }
    if (!thread) viewLockLeave();
    VIEW_MUTATION_END(&mutation);
    if (!ok) { xl6ForeignContextCallLeaveV1(&scope->execution);xrtSetErrorKind(XERR_STATE); return false; }
    if (d->CallBegin && !d->CallBegin(root->raw,storage)) {
        viewEndPinnedCall(view,root,&scope->execution);
        if (!xrtGetError()) xrtSetErrorKind(XERR_STATE);
        return false;
    }
    scope->self=scope; scope->view=view; scope->root=root;
    scope->raw=view->raw; scope->nativeStorage=storage;
    return true;
}
void xl6ForeignViewRecordCallbackFailureV1(XL6_ForeignView* view,xl6_error_result failure)
{
    if(!view || failure.ok)abort();
    XL6_ForeignView* root=viewRoot(view);xerror* discard=NULL;
    xrtownershipscope mutation={0};viewMutationBegin(&mutation);viewLockEnter();
    if(root->callbackFailures!=UINT64_MAX)++root->callbackFailures;
    if(!xrtAtomic32Load(&root->callbackFailed,XMEMORY_RELAXED)) {
        root->callbackError=failure.error;xrtAtomic32Store(&root->callbackFailed,1,XMEMORY_RELEASE);
    } else discard=failure.error;
    viewLockLeave();viewMutationEnd(&mutation);xrtErrorFree(discard);
}
bool xl6ForeignViewThrowIfCallbackFailedV1(XL6_ForeignView* view)
{
    if(!view){xrtSetErrorKind(XERR_ARGUMENT);return false;}
    XL6_ForeignView* root=viewRoot(view);
    return !xrtAtomic32Load(&root->callbackFailed,XMEMORY_ACQUIRE) || viewCheckPendingCallbackFailure(root);
}
bool xl6ForeignViewCallbackFailureCountV1(XL6_ForeignView* view,uint64_t* output)
{
    if(!view || !output || (uintptr_t)output%_Alignof(uint64_t)){xrtSetErrorKind(XERR_ARGUMENT);return false;}
    XL6_ForeignView* root=viewRoot(view);
    xrtownershipscope mutation={0};viewMutationBegin(&mutation);viewLockEnter();
    uint64_t count=root->callbackFailures;viewLockLeave();viewMutationEnd(&mutation);
    *output=count;return true;
}
static bool viewPublish(xl6_error_result result)
{
    if (!result.ok) xrtSetErrorTake(result.error);
    return result.ok;
}
static bool viewRequestClose(XL6_ForeignView* view,bool autoOnly,bool* cancelled)
{
    if(cancelled)*cancelled=false;
    if(!view->raw || view->unadopted || !view->descriptor.RequestClose || view->closeRequested)return true;
    if(view->closeRequesting){xrtSetErrorKind(XERR_STATE);return false;}
    if(!viewHold(view)){xrtSetErrorKind(XERR_RANGE);return false;}
    XL6_ForeignView* root=viewRoot(view);XL6_ForeignCallContextV1 execution={0};
    if(!xl6ForeignContextCallEnterV1(&execution,root)){viewDrop(view,NULL);return false;}
    xrtownershipscope mutation={0};viewMutationBegin(&mutation);viewLockEnter();
    if(autoOnly && !view->closeRequested && !xrtAtomic32Load(&view->closing,XMEMORY_ACQUIRE) &&
       xrtAtomic64Load(&root->external,XMEMORY_ACQUIRE)){
        if(cancelled)*cancelled=true;
        viewLockLeave();viewMutationEnd(&mutation);xl6ForeignContextCallLeaveV1(&execution);viewDrop(view,NULL);return true;
    }
    view->closeRequesting=true;xrtAtomic32FetchAdd(&root->active,1,XMEMORY_RELAXED);
    viewLockLeave();viewMutationEnd(&mutation);
    xl6_error_scope errors={0};if(!xl6ErrorScopeBegin(&errors))abort();
    bool accepted=view->descriptor.RequestClose(view->raw);
    if(!accepted || xrtGetError())xl6ErrorScopeCaptureFailure(&errors);
    xl6_error_result result=xl6ErrorScopeEnd(&errors);
    viewMutationBegin(&mutation);viewLockEnter();
    /* Acceptance and diagnostic success are independent, just like native
     * owner consumption. A rejected request leaves the original view usable. */
    view->closeRequested=accepted;view->closeRequesting=false;
    if(accepted && view->raw)xrtAtomic32Store(&view->closing,1,XMEMORY_RELEASE);
    if(!xrtAtomic32FetchSub(&root->active,1,XMEMORY_ACQ_REL))abort();
    viewLockLeave();viewMutationEnd(&mutation);xl6ForeignContextCallLeaveV1(&execution);viewDrop(view,NULL);
    return viewPublish(result);
}
static bool viewReleaseRequested(XL6_ForeignView* view,XL6_ForeignView* root)
{
    xl6_error_scope errors={0};if(!xl6ErrorScopeBegin(&errors))abort();
    (void)root;
    viewDrop(view,NULL);if(xrtGetError())xl6ErrorScopeCaptureFailure(&errors);
    if(!xl6ForeignViewDrainV1())xl6ErrorScopeCaptureFailure(&errors);
    return viewPublish(xl6ErrorScopeEnd(&errors));
}

/* Retire the active call before releasing its pin. A nonfinal decrement
 * shares this mutation admission. If the pin might be final, leave it
 * in place for viewDrop under the checked teardown scope. */
static bool viewCallEndPin(XL6_ForeignView* view,XL6_ForeignView* root)
{
    xrtownershipscope mutation={0};
    VIEW_MUTATION_BEGIN(&mutation);
    if (!VIEW_FETCH_SUB32(&root->active,1,XMEMORY_ACQ_REL)) abort();
    /* Keep the ordinary pin epilogue inline for TinyCC. */
    uint64 refs=VIEW_LOAD64(&view->references,XMEMORY_RELAXED);
    bool released=refs>1 && VIEW_COMPARE_EXCHANGE64(&view->references,&refs,refs-1,
        XMEMORY_ACQ_REL,XMEMORY_RELAXED);
    VIEW_MUTATION_END(&mutation);
    return released;
}

bool xl6ForeignViewCallEndV1(XL6_ForeignViewCallV1* scope)
{
    if (!scope) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    if (!scope->self && !scope->view && !scope->root && !scope->raw && !scope->nativeStorage &&
        !scope->execution.self && !scope->execution.older && !scope->execution.newer && !scope->execution.owner) return true;
    XL6_ForeignView* root=scope->root;
    if (scope->self!=scope || !scope->view || !root ||
        (root->thread && root->thread!=VIEW_THREAD_ID()) || !xl6ForeignContextCallContainsV1(&scope->execution)) {
        xrtSetErrorKind(XERR_STATE); return false;
    }
    xl6ForeignScopeExpireOwnerV2(scope);
    XL6_ForeignView* view=scope->view;
    void* storage=scope->nativeStorage;
    scope->self=NULL;scope->view=NULL;scope->root=NULL;scope->raw=NULL;scope->nativeStorage=NULL;
    bool (*callEnd)(void*)=root->descriptor.CallEnd;
    bool rootOnly=view==root && !callEnd;
    /* An audited hook only clears its scope storage. It can run before the
     * checked retirement transaction because it preserves diagnostics and
     * cannot enter user code. Keep its separate failure result. */
    bool neutralHook=callEnd && (root->descriptor.flags&XL6_FOREIGN_VIEW_RETAINABLE_READ_SCOPE);
    bool hookFailed=neutralHook && !callEnd(storage);
    bool direct=rootOnly || neutralHook;
    bool released=direct && viewCallEndPin(view,root);
    bool nested=false;
    if (released) {
        /* Scope expiry and a nonfinal pin decrement do not run native code. */
        nested=scope->execution.older || scope->execution.newer;
        xl6ForeignContextCallUnlinkV1(&scope->execution);
        /* Restoring an existing diagnostic can notify the XRT error handler. */
        if (!hookFailed && (nested || !VIEW_LOAD64(&viewQueued,XMEMORY_ACQUIRE)) && !xrtGetError()) return true;
        nested=false;
    }
    xl6_error_scope errors={0}; if (!xl6ErrorScopeBegin(&errors)) abort();
    if (hookFailed) xl6ErrorScopeCaptureFailure(&errors);
    if (!direct) {
        if (callEnd && (!callEnd(storage) || xrtGetError()))
            xl6ErrorScopeCaptureFailure(&errors);
        nested=viewEndPinnedCall(view,root,&scope->execution);
    } else if (!released) {
        viewDropCallPin(view);
        /* An enclosing call keeps retirement deferred after this unlink. */
        nested=scope->execution.older || scope->execution.newer;
        xl6ForeignContextCallLeaveV1(&scope->execution);
    }
    /* Without retirement or an already latched failure, End can take the
     * current diagnostic itself. The checked path still latches before
     * native teardown and discards superseded diagnostics in this scope. */
    if (!errors.failed && (nested || !VIEW_LOAD64(&viewQueued,XMEMORY_ACQUIRE)))
        return viewPublish(xl6ErrorScopeEnd(&errors));
    if (xrtGetError()) {
        xl6ErrorScopeCaptureFailure(&errors);
        /* Releasing a superseded diagnostic can run code. Check again. */
        nested=false;
    }
    if (!nested && !xl6ForeignViewDrainV1()) xl6ErrorScopeCaptureFailure(&errors);
    return viewPublish(xl6ErrorScopeEnd(&errors));
}

/* The resident queue head stays aligned and live. Use the same acquire
 * ordering as the generated read loop. TinyCC does not inline C functions. */
#if defined(__TINYC__) && defined(__x86_64__)
#define VIEW_DEFERRED_PENDING() __extension__ ({ \
    void* head; \
    __asm__ __volatile__("movq (%1), %0" \
        : "=r"(head) : "r"(xl6DeferredCleanupHeadV1) : "memory"); \
    head!=NULL; \
})
#elif (defined(__GNUC__) || defined(__clang__)) && !defined(__TINYC__)
#define VIEW_DEFERRED_PENDING() (__atomic_load_n(xl6DeferredCleanupHeadV1,__ATOMIC_ACQUIRE)!=NULL)
#else
#define VIEW_DEFERRED_PENDING() xl6DeferredCleanupPendingV1()
#endif

#define VIEW_READ_LOOP_PENDING() (VIEW_LOAD64(&viewQueued,XMEMORY_ACQUIRE) || VIEW_DEFERRED_PENDING())

bool xl6ForeignViewReadLoopPendingV2(void)
{
    return VIEW_READ_LOOP_PENDING();
}

void xl6ForeignViewReadLoopQueuesV1(XL6_ForeignReadLoopQueuesV1* queues)
{
    queues->retirement=&viewQueued.Value;
    queues->deferred=xl6DeferredCleanupPendingAddressV1();
}

static xl6_error_result viewReadLoopFinish(XL6_ForeignViewCallV1* scope,xl6_error_scope* errors)
{
    if (scope && scope->self && !xl6ForeignViewCallEndV1(scope)) xl6ErrorScopeCaptureFailure(errors);
    return xl6ForeignCallEnd(errors);
}

xl6_error_result xl6ForeignViewReadLoopStepV1(XL6_ForeignViewCallV1* scope,xl6_error_scope* errors)
{
    /* Restoring an incoming diagnostic can run a handler at this boundary.
     * Finish the pin first so the handler can invalidate it normally. */
    if (scope->self && !errors->failed && !errors->previous_diagnostic && !xrtGetError() &&
        scope->view->retainableRead && (scope->view==scope->root ||
        (scope->view->watched && scope->raw==scope->view->raw)) && !VIEW_READ_LOOP_PENDING())
        return xl6ErrorScopeEnd(errors);

    return viewReadLoopFinish(scope,errors);
}

xl6_error_result xl6ForeignViewReadLoopFinishV2(XL6_ForeignViewCallV1* scope,int status,bool failed,const char* operation)
{
    xl6_error_scope errors={0};
    if (!xl6ForeignCallBegin(&errors)) return (xl6_error_result){false,xrtTakeError()};
    if (failed) {
        xl6ForeignStatusFailureV1(status,operation);
        xl6ErrorScopeCaptureFailure(&errors);
    }
    return viewReadLoopFinish(scope,&errors);
}

void xl6ForeignViewReadLoopLeaveV1(XL6_ForeignViewCallV1* scope)
{
    if (!scope->self) return;
    if (scope->self!=scope || !scope->view->retainableRead) abort();
    /* The last call already polled both safe-point queues. Only the compiler's
     * own pin remains. Its external owner is live until after this edge. */
    XL6_ForeignView* root=scope->root;
    if (root->descriptor.CallEnd && (!xl6ForeignContextCallContainsV1(&scope->execution) ||
        !root->descriptor.CallEnd(scope->nativeStorage))) abort();
    viewEndPinnedCall(scope->view,root,&scope->execution);
    *scope=(XL6_ForeignViewCallV1){0};
}

static bool viewCloseBody(XL6_ForeignView* view)
{
    if (!view) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    XL6_ForeignView* root=viewRoot(view);
    if (!viewThreadAdmits(root)) { xrtSetErrorKind(XERR_STATE); return false; }
    if (!root->thread) {
        xrtownershipscope mutation={0};viewMutationBegin(&mutation);
        if (xrtAtomic32Load(&root->nativeLive,XMEMORY_ACQUIRE)) {
            xrtAtomic32Store(&root->closing,1,XMEMORY_RELEASE);
            viewEnqueue(root,VIEW_CLOSE);
        }
        viewMutationEnd(&mutation);
        return xl6ForeignViewDrainV1();
    }
    bool requested=viewRequestClose(view,false,NULL);
    if(!requested && !view->closeRequested)return false;
    xrtownershipscope mutation={0};viewMutationBegin(&mutation);
    if(view->raw){
        xrtAtomic32Store(&view->closing,1,XMEMORY_RELEASE);
        viewEnqueue(view,VIEW_CLOSE);
    }
    viewMutationEnd(&mutation);
    if(!requested)return false;
    if(view->owner && (root->descriptor.flags&XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE) &&
       xrtAtomic32Load(&root->closing,XMEMORY_ACQUIRE))return xl6ForeignViewDrainV1();
    /* An existing native scope already protects the whole C stack. Deliver
     * logical close now; native physical free still waits for its last End.
     * Resources opting into deferred active close retain their true native
     * owner in the queue until idle, as do resources without native scopes. */
    if (view->raw && !viewObservationOnly(view) && root->descriptor.CallBegin &&
        !(view->descriptor.flags&XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY) &&
        xrtAtomic32Load(&root->active,XMEMORY_ACQUIRE)) {
        xl6_error_scope errors={0}; if (!xl6ErrorScopeBegin(&errors)) abort();
        bool destroyed=view->descriptor.Destroy(view->raw);
        if(destroyed)viewOwnerConsumed(view);
        if ((!destroyed && !(view->descriptor.flags&XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE)) || xrtGetError())
            xl6ErrorScopeCaptureFailure(&errors);
        return viewPublish(xl6ErrorScopeEnd(&errors));
    }
    return xl6ForeignViewDrainV1();
}
bool xl6ForeignViewCloseV1(XL6_ForeignView* view)
{
    xl6_error_scope errors={0};if(!xl6ErrorScopeBegin(&errors))return false;
    if(!xl6ForeignViewThrowIfCallbackFailedV1(view))xl6ErrorScopeCaptureFailure(&errors);
    if(!viewCloseBody(view) || xrtGetError())xl6ErrorScopeCaptureFailure(&errors);
    return viewPublish(xl6ErrorScopeEnd(&errors));
}
static bool viewDestroyThreadNeutral(XL6_ForeignView* view)
{
    XL6_ForeignCallContextV1 execution={0};
    if (!xl6ForeignContextCallEnterV1(&execution,view)) return false;
    xrtownershipscope mutation={0}; viewMutationBegin(&mutation); viewLockEnter();
    /* A different worker may have selected newer queued work for this root.
     * Pin the payload before dropping the lock or calling its destructor. */
    void* raw=xrtAtomic32Load(&view->active,XMEMORY_ACQUIRE) ? NULL : view->raw;
    if (raw) xrtAtomic32Store(&view->active,1,XMEMORY_RELAXED);
    viewLockLeave(); viewMutationEnd(&mutation);
    if (!raw) { xl6ForeignContextCallLeaveV1(&execution); return true; }

    xl6_error_scope errors={0}; if (!xl6ErrorScopeBegin(&errors)) abort();
    bool consumed=view->unadopted ? view->descriptor.DestroyUnadopted(raw) : view->descriptor.Destroy(raw);
    if (!consumed || xrtGetError()) xl6ErrorScopeCaptureFailure(&errors);
    viewMutationBegin(&mutation); viewLockEnter();
    bool detach=consumed && view->binding;
    if (consumed) {
        view->raw=NULL;
        view->binding=false;
        xrtAtomic32Store(&view->nativeLive,0,XMEMORY_RELEASE);
    }
    if (xrtAtomic32FetchSub(&view->active,1,XMEMORY_ACQ_REL)!=1) abort();
    viewLockLeave(); viewMutationEnd(&mutation);
    if (detach) viewDrop(view,NULL);
    xl6ForeignContextCallLeaveV1(&execution);
    return viewPublish(xl6ErrorScopeEnd(&errors));
}

static bool viewDestroyNative(XL6_ForeignView* view,bool autoOnly,bool* cancelled)
{
    *cancelled=false;
    if (!view->thread) return viewDestroyThreadNeutral(view);
    XL6_ForeignView* root=viewRoot(view);
    if (!view->raw) return true;
    if (viewObservationOnly(view)) {
        if (autoOnly && xrtAtomic64Load(&view->external,XMEMORY_ACQUIRE)) {
            *cancelled=true;
            return true;
        }
        viewStopObserving(view);
        return true;
    }
    if (!root->raw || xrtAtomic32Load(&root->active,XMEMORY_ACQUIRE)) {
        xrtSetErrorKind(XERR_STATE); return false;
    }
    const XL6_ForeignViewDescriptorV1* d=&root->descriptor;
    bool ownScope=(view->descriptor.flags&XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE)!=0;
    if(view->owner && (d->flags&XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE) &&
       xrtAtomic32Load(&root->closing,XMEMORY_ACQUIRE))return true;
    if(!viewRequestClose(view,autoOnly,cancelled))return false;
    if(*cancelled)return true;
    /* Native scope owners perform their own activity/cache preparation.
     * Graph Busy is deliberately stricter: an idle destructor must still
     * be allowed to consume independent ready caches and make progress. */
    XL6_ForeignCallContextV1 execution={0};
    if(!xl6ForeignContextCallEnterV1(&execution,root))return false;
    xrtownershipscope mutation={0}; viewMutationBegin(&mutation);
    xrtAtomic32FetchAdd(&root->active,1,XMEMORY_RELAXED);
    viewMutationEnd(&mutation);
    xl6_error_scope errors={0}; if (!xl6ErrorScopeBegin(&errors)) abort();
    bool unadopted=view->unadopted;
    bool begun=unadopted || ownScope || !d->CallBegin || d->CallBegin(root->raw,root->closeStorage);
    if (!begun || xrtGetError()) xl6ErrorScopeCaptureFailure(&errors);
    if (begun) {
        bool ok=unadopted ? view->descriptor.DestroyUnadopted(view->raw):view->descriptor.Destroy(view->raw);
        if (ok) viewOwnerConsumed(view);
        bool independent=ownScope || (view->descriptor.flags&XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE);
        if ((!ok && (!independent || unadopted)) || xrtGetError())xl6ErrorScopeCaptureFailure(&errors);
        if (!unadopted && !ownScope && d->CallEnd && (!d->CallEnd(root->closeStorage) || xrtGetError()))
            xl6ErrorScopeCaptureFailure(&errors);
    }
    viewMutationBegin(&mutation);
    if (!xrtAtomic32FetchSub(&root->active,1,XMEMORY_ACQ_REL)) abort();
    viewMutationEnd(&mutation);
    xl6ForeignContextCallLeaveV1(&execution);
    return viewPublish(xl6ErrorScopeEnd(&errors));
}
static void viewDetach(XL6_ForeignView* view)
{
    xrtownershipscope mutation={0}; viewMutationBegin(&mutation);
    bool release=view->binding;
    if (release) {
        if (view->raw) abort();
        view->binding=false;
        if (view->previous) {
            *view->previous=view->next;
            if (view->next) view->next->previous=view->previous;
            view->previous=NULL; view->next=NULL;
        }
    }
    viewMutationEnd(&mutation);
    if (release) viewDrop(view,NULL);
}
bool xl6ForeignViewDrainV1(void)
{
    /* Callers can reach this safe point even inside a call or callback.
     * Empty queues need no execution-context lookup. Queue publication and
     * removal update this counter under viewLock. */
    if (!VIEW_LOAD64(&viewQueued,XMEMORY_ACQUIRE)) return true;
    if(!xl6ForeignContextReadyV1())return false;
    if (viewIsDraining() || viewCalls() || xl6ForeignCallbackActiveV1()) return true;
    if(!xl6ForeignContextSetV1(XL6_FOREIGN_CONTEXT_VIEW_DRAINING_V1,(void*)(uintptr_t)1))return false;
    uint64 epoch=xrtAtomic64FetchAdd(&viewEpoch,1,XMEMORY_RELAXED)+1;
    if(!epoch)abort(); /* Exhausting distinct traversal epochs is an invariant failure. */
    uint64 thread=xrtThreadCurrentId();
    xl6_error_scope errors={0}; if (!xl6ErrorScopeBegin(&errors)) abort();
    xrtownershipscope mutation={0}; viewMutationBegin(&mutation);
    viewLockEnter();
    size_t budget=viewCount<=SIZE_MAX/2 ? viewCount*2 : SIZE_MAX;
    viewLockLeave(); viewMutationEnd(&mutation);
    /* Bounded by the initial physical population. New user-created work and
     * failed closes remain real owned records for a subsequent checked pass. */
    while (budget--) {
        viewMutationBegin(&mutation); viewLockEnter();
        XL6_ForeignView** slot=&viewWork;
        while (*slot) {
            XL6_ForeignView* item=*slot;
            if ((!item->thread || item->thread==thread) && !xrtAtomic32Load(&viewRoot(item)->active,XMEMORY_ACQUIRE) &&
                ((item->work&VIEW_DETACH) || item->attempted!=epoch)) break;
            slot=&item->workNext;
        }
        XL6_ForeignView* view=*slot;
        unsigned work=0;
        if (view) {
            *slot=view->workNext;
            if (!view->workNext) viewWorkTail=slot;
            view->workNext=NULL; work=view->work; view->work=0;
            if (work&(VIEW_CLOSE|VIEW_AUTO_CLOSE)) view->attempted=epoch;
            if (!xrtAtomic64FetchSub(&viewQueued,1,XMEMORY_ACQ_REL)) abort();
        }
        viewLockLeave(); viewMutationEnd(&mutation);
        if (!view) break;
        if(work&(VIEW_CLOSE|VIEW_AUTO_CLOSE)){
            bool cancelled=false;
            bool autoOnly=(work&VIEW_AUTO_CLOSE) && !(work&VIEW_CLOSE);
            bool closed=viewDestroyNative(view,autoOnly,&cancelled);
            if (!closed || xrtGetError()) xl6ErrorScopeCaptureFailure(&errors);
            if(xrtAtomic32Load(&view->nativeLive,XMEMORY_ACQUIRE) && !cancelled){
                viewMutationBegin(&mutation);viewEnqueue(view,autoOnly ? VIEW_AUTO_CLOSE:VIEW_CLOSE);viewMutationEnd(&mutation);
            }
        }
        if (work&VIEW_DETACH) viewDetach(view);
        viewDrop(view,NULL); /* Drop the actual work-queue reference after C returns. */
        if (xrtGetError()) xl6ErrorScopeCaptureFailure(&errors);
    }
    if(!xl6ForeignContextSetV1(XL6_FOREIGN_CONTEXT_VIEW_DRAINING_V1,NULL))abort();
    return viewPublish(xl6ErrorScopeEnd(&errors));
}

size_t xl6ForeignViewPendingV1(uint64_t thread)
{
    if (!VIEW_LOAD64(&viewQueued,XMEMORY_ACQUIRE)) return 0;
    size_t count=0;
    xrtownershipscope mutation={0}; viewMutationBegin(&mutation); viewLockEnter();
    for (XL6_ForeignView* item=viewWork; item; item=item->workNext)
        if (!thread || item->thread==thread) ++count;
    viewLockLeave(); viewMutationEnd(&mutation); return count;
}

static bool viewDeferredDrain(void)
{
    bool ok=xl6ForeignViewDrainV1();
    if (xrtAtomic64Load(&viewQueued,XMEMORY_ACQUIRE))
        xl6DeferredCleanupScheduleV1(&viewDeferredCleanup);
    return ok;
}

static bool viewBusy(const void* raw)
{
    const XL6_ForeignView* root=viewRoot((XL6_ForeignView*)raw);
    /* Freeze excludes resident mutations, not arbitrary native UI writes.
     * Creator-affine raw payloads may only be inspected on their thread. */
    return root->unadopted || !viewThreadAdmits(root) ||
        xrtAtomic32Load(&root->active,XMEMORY_ACQUIRE)!=0 ||
        (root->descriptor.Busy && root->raw && root->descriptor.Busy(root->raw));
}
static bool viewReadCount(const void* raw,size_t* count)
{
    const XL6_ForeignView* view=raw;
    if (!view || !count || view->cleared || viewBusy(view)) return false;
    uint64 refs=xrtAtomic64Load(&view->references,XMEMORY_ACQUIRE);
    if (!refs || refs>SIZE_MAX) return false;
    *count=(size_t)refs; return true;
}
static const xrtownershipops viewOps;
xrtownershipref xl6ForeignViewOwnershipV1(const XL6_ForeignView* view)
{ return (xrtownershipref){view,&viewOps}; }
static bool viewTrace(const void* raw,xrtownershipvisitor visit,void* context)
{
    const XL6_ForeignView* view=raw; size_t count;
    if (!visit || !viewReadCount(view,&count)) return false;
    if (view->code && !visit(xl6CodeLeaseOwnership(view->code),context)) return false;
    if (view->callbackError && !visit(xrtErrorOwnership(view->callbackError),context)) return false;
    if (view->owner) return visit(xl6ForeignViewOwnershipV1(view->owner),context);
    if (view->binding && !visit(xl6ForeignViewOwnershipV1(view),context)) return false;
    for (const XL6_ForeignView* child=view->children; child; child=child->next)
        if (!visit(xl6ForeignViewOwnershipV1(child),context)) return false;
    return !view->raw || !view->descriptor.TraceRaw || view->descriptor.TraceRaw(view->raw,visit,context);
}
static const xrtownershipops viewOps={viewReadCount,viewTrace};
static bool viewClaim(const void* raw,const void* token)
{
    XL6_ForeignView* view=(XL6_ForeignView*)raw;
    if (!token || view->cleared || viewBusy(view) || (view->claim && view->claim!=token)) return false;
    view->claim=token; return true;
}
static void viewRestore(const void* raw,const void* token)
{
    XL6_ForeignView* view=(XL6_ForeignView*)raw;
    if (view->claim==token && !view->cleared) view->claim=NULL;
}
static bool viewReady(const void* raw)
{
    const XL6_ForeignView* view=raw;
    return !viewBusy(view) && view->prepared;
}
static xrtownershipprepareresult viewPrepare(const void* raw,const void* token)
{
    XL6_ForeignView* view=(XL6_ForeignView*)raw;
    if (!token || view->claim!=token || view->cleared) return XRT_OWNERSHIP_PREPARE_FAILED;
    if (viewBusy(view)) return XRT_OWNERSHIP_PREPARE_BUSY;
    xrtownershipscope mutation={0}; viewMutationBegin(&mutation);
    view->prepared=true;
    xrtAtomic32Store(&view->closing,1,XMEMORY_RELEASE);
    viewMutationEnd(&mutation);
    return XRT_OWNERSHIP_PREPARE_READY;
}
static bool viewFinalize(const void* raw,const void* token)
{
    XL6_ForeignView* view=(XL6_ForeignView*)raw;
    if (!token || view->claim!=token || view->cleared || !viewReady(view)) return false;
    /* Borrowed children do not independently consume a root-owned C payload. */
    if(view->owner)return true;
    if(!view->thread)return xl6ForeignViewCloseV1(view) && !xrtAtomic32Load(&view->nativeLive,XMEMORY_ACQUIRE);
    if(!view->raw && !view->binding)return xl6ForeignViewThrowIfCallbackFailedV1(view);
    /* Logical acceptance is not owner consumption. A deferred destructor
     * must never authorize Clear while its actual native payload is alive. */
    return xl6ForeignViewCloseV1(view) && !view->raw;
}
static void viewClear(const void* raw,const void* token)
{
    XL6_ForeignView* view=(XL6_ForeignView*)raw;
    if (!token || view->claim!=token || view->raw || view->binding || viewBusy(view)) abort();
    view->cleared=true;
}
static bool viewFinish(const void* raw,const void* token)
{
    const XL6_ForeignView* view=raw;
    return token && view->claim==token && view->cleared && !view->raw && !view->binding;
}
/* Remove only this already consumed owner's queued bookkeeping. The plan
 * still owns its physical pin; callbacks for unrelated queued peers must not
 * run as a side effect of one semantic Step. */
static void viewFinalizationDetach(XL6_ForeignView* view)
{
    if(view->raw)return;
    xrtownershipscope mutation={0};viewMutationBegin(&mutation);viewLockEnter();
    bool queued=false;
    if(view->work){
        XL6_ForeignView** slot=&viewWork;
        while(*slot && *slot!=view)slot=&(*slot)->workNext;
        if(*slot!=view)abort();
        *slot=view->workNext;if(!view->workNext)viewWorkTail=slot;
        view->workNext=NULL;view->work=0;queued=true;
        if(!xrtAtomic64FetchSub(&viewQueued,1,XMEMORY_ACQ_REL))abort();
    }
    viewLockLeave();viewMutationEnd(&mutation);
    viewDetach(view);if(queued)viewDrop(view,NULL);
}
static bool viewFinalizationCanStep(const void* raw,const void* token)
{
    const XL6_ForeignView* view=raw;
    return view && token && view->thread==xrtThreadCurrentId() &&
        view->claim==token && !view->cleared && view->prepared &&
        !view->owner && !view->unadopted && !xrtAtomic32Load(&view->active,XMEMORY_ACQUIRE);
}
static bool viewFinalizationStep(const void* raw,const void* token,bool* complete)
{
    XL6_ForeignView* view=(XL6_ForeignView*)raw;
    if(!complete){xrtSetErrorKind(XERR_ARGUMENT);return false;}*complete=false;
    if(!viewFinalizationCanStep(view,token)){xrtSetErrorKind(XERR_STATE);return false;}
    xl6_error_scope errors={0};if(!xl6ErrorScopeBegin(&errors))return false;
    if(!xl6ForeignViewThrowIfCallbackFailedV1(view))xl6ErrorScopeCaptureFailure(&errors);
    bool cancelled=false;
    if(!viewDestroyNative(view,false,&cancelled) || xrtGetError())xl6ErrorScopeCaptureFailure(&errors);
    *complete=view->raw==NULL;
    if(*complete){
        /* Native owner consumption also physically invalidates its borrowed
         * children. Balance their detached binding/queue references without
         * invoking another semantic destructor or draining unrelated roots. */
        for(;;){
            xrtownershipscope mutation={0};viewMutationBegin(&mutation);
            XL6_ForeignView* child=view->children;
            while(child && child->raw)child=child->next;
            if(child && (child->owner!=view || !viewHold(child)))abort();
            viewMutationEnd(&mutation);
            if(!child)break;
            viewFinalizationDetach(child);viewDrop(child,NULL);
            /* A final code-lease Drop may reenter cleanup. Rescan the actual
             * live directory; no cached unpinned next pointer crosses it. */
        }
        viewFinalizationDetach(view);
    }
    if(xrtGetError())xl6ErrorScopeCaptureFailure(&errors);
    return viewPublish(xl6ErrorScopeEnd(&errors));
}
/* Legacy planners must fail closed before doing any resumable semantic work.
 * The distinct immutable adapter prevents capability erasure by V1 consumers. */
static bool viewFinalizationLegacyReject(const void* raw,const void* token)
{(void)raw;(void)token;return false;}
static void viewAdapterDrop(const void* raw)
{ viewDrop(raw,NULL); }
static const xrtownershipadapterv1 viewContinuationAdapter={sizeof(viewContinuationAdapter),viewHold,viewAdapterDrop,
    viewClaim,viewRestore,viewFinalizationLegacyReject,viewClear,viewFinish};
static const xrtownershippreparationv1 viewContinuationPreparation={sizeof(viewContinuationPreparation),
    &viewContinuationAdapter,viewReady,viewPrepare};
static const xrtownershipfinalizationv1 viewFinalization={sizeof(viewFinalization),
    XRT_OWNERSHIP_FINALIZATION_V1_TAG,&viewContinuationAdapter,viewFinalizationCanStep,viewFinalizationStep};
static const xrtownershipadapterv1 viewAdapter={sizeof(viewAdapter),viewHold,viewAdapterDrop,
    viewClaim,viewRestore,viewFinalize,viewClear,viewFinish};
static const xrtownershippreparationv1 viewPreparation={sizeof(viewPreparation),&viewAdapter,viewReady,viewPrepare};
static const xrtownershipquiescencev1 viewQuiescence={sizeof(viewQuiescence),&viewOps,viewBusy};
static bool viewDomainDiscover(XL6_ModuleOwnershipVisit visit,void* user,void* context)
{(void)context;return xl6ForeignViewDiscoverV1(NULL,visit,user);}
static bool viewDomainLoad(XL6_OwnershipCatalog* catalog)
{
    static const XL6_OwnershipDiscoveryV1 discovery={sizeof(discovery),viewDomainDiscover,NULL};
    return xl6OwnershipCatalogAddQuiescenceV1(catalog,&viewQuiescence) &&
        xl6OwnershipCatalogAddDiscoveryV1(catalog,&discovery) &&
        xl6OwnershipCatalogAddFinalizationV1(catalog,&viewFinalization);
}
/* Freeze-only query of leased native capabilities. Failure also stays
 * allocation-free: the caller's snapshot/checked boundary owns diagnostics. */
static bool viewNativeDomainQuery(xrtownershipref ref,bool read,
    const xrtownershipadapterv1** adapter,const xrtownershippreparationv1** preparation,
    const XL6_OwnershipFinishV1** finish)
{
    const xrtownershipadapterv1* selected=NULL;
    const xrtownershippreparationv1* pending=NULL;
    const XL6_OwnershipFinishV1* completion=NULL;
    /* Root links and descriptor leases cannot disappear during Freeze. Plan
     * physical pins preserve code through all Finish/Drop callbacks. Query
     * every distinct capability, with no first-match or Ops spelling guesses. */
    for(const XL6_ForeignView* root=viewRoots;root;root=root->rootsNext){
        const XL6_OwnershipDomainV1* domain=root->nativeDomain;
        if(!domain)continue;
        bool duplicate=false;
        for(const XL6_ForeignView* earlier=viewRoots;earlier!=root;earlier=earlier->rootsNext)
            if(earlier->nativeDomain==domain){duplicate=true;break;}
        if(duplicate)continue;
        const xrtownershipadapterv1* current=NULL;
        const xrtownershippreparationv1* ready=NULL;
        const XL6_OwnershipFinishV1* step=NULL;
        bool known=domain->Resolve(ref,NULL,&current,&ready,&step);
        bool readable=read && domain->AdmitsRead(ref);
        if((!known && (current || ready || step || readable)) ||
            (known && (!current || (read && !readable))) ||
            (known && selected && (selected!=current || pending!=ready || completion!=step)))return false;
        if(known){selected=current;pending=ready;completion=step;}
    }
    if(!selected)return false;
    *adapter=selected;*preparation=pending;*finish=completion;return true;
}
static bool viewDomainResolve(xrtownershipref ref,const XL6_OwnershipPoliciesV1* policies,
    const xrtownershipadapterv1** adapter,const xrtownershippreparationv1** preparation,
    const XL6_OwnershipFinishV1** finish)
{
    (void)policies;
    if(!ref.Data || !ref.Ops)return false;
    if(ref.Ops==&viewOps){
        const XL6_ForeignView* view=ref.Data;
        bool continuation=(view->descriptor.flags&XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE)!=0;
        *adapter=continuation?&viewContinuationAdapter:&viewAdapter;
        *preparation=continuation?&viewContinuationPreparation:&viewPreparation;*finish=NULL;return true;
    }
    return viewNativeDomainQuery(ref,false,adapter,preparation,finish);
}
static bool viewDomainAdmitsRead(xrtownershipref ref)
{
    if(!ref.Data || !ref.Ops)return false;
    if(ref.Ops==&viewOps)return !viewBusy(ref.Data);
    const xrtownershipadapterv1* adapter=NULL;
    const xrtownershippreparationv1* preparation=NULL;
    const XL6_OwnershipFinishV1* finish=NULL;
    return viewNativeDomainQuery(ref,true,&adapter,&preparation,&finish);
}
static bool viewDomainFinalization(xrtownershipref ref,const xrtownershipadapterv1* adapter,
    const xrtownershipfinalizationv1** output)
{
    if(!output)return false;
    *output=NULL;
    const xrtownershipfinalizationv1* selected=NULL;
    /* As with lifecycle admission, query every distinct leased capability.
     * An unrelated domain may return true+NULL; malformed or conflicting
     * metadata refuses the whole plan rather than selecting the first hit. */
    for(const XL6_ForeignView* root=viewRoots;root;root=root->rootsNext){
        const XL6_OwnershipDomainV1* domain=root->nativeDomain;
        if(!domain || domain->size!=sizeof(XL6_OwnershipDomainV2))continue;
        bool duplicate=false;
        for(const XL6_ForeignView* earlier=viewRoots;earlier!=root;earlier=earlier->rootsNext)
            if(earlier->nativeDomain==domain){duplicate=true;break;}
        if(duplicate)continue;
        const XL6_OwnershipDomainV2* extended=(const XL6_OwnershipDomainV2*)domain;
        const xrtownershipfinalizationv1* current=NULL;
        if(!extended->ResolveFinalization(ref,adapter,&current) ||
           !xl6OwnershipFinalizationValidV1(current,adapter))return false;
        if(current && selected && selected!=current)return false;
        if(current)selected=current;
    }
    *output=selected;return true;
}
const XL6_OwnershipDomainV1* xl6OwnershipDomainForeignViewV1Get(void)
{
    static const XL6_OwnershipDomainV2 domain={{sizeof(domain),viewDomainLoad,viewDomainResolve,viewDomainAdmitsRead},
        XL6_OWNERSHIP_DOMAIN_V2_TAG,viewDomainFinalization};
    return &domain.V1;
}
bool xl6ForeignViewDiscoverV1(const XL6_CodeOwner* owner,XL6_ModuleOwnershipVisit visit,void* context)
{
    (void)owner;
    if (!visit) return false;
    /* A root may retain a closure from a different artifact. Include physical
     * anchors rather than inferring incoming edges from a descriptor's code
     * owner. The catalog must admit each discovered node independently. */
    for (const XL6_ForeignView* root=viewRoots; root; root=root->rootsNext)
        if (!visit(xl6ForeignViewOwnershipV1(root),context)) return false;
    return true;
}

bool xl6ForeignViewCopyValueV1(XL6_ForeignView* input,XL6_ForeignView** output)
{
    if(!output || (uintptr_t)output%_Alignof(XL6_ForeignView*) || *output){
        xrtSetErrorKind(XERR_ARGUMENT);return false;
    }
    XL6_ForeignView* copy=xl6ForeignViewRetainV1(input);
    if(input && !copy)return false;
    *output=copy;return true;
}
void xl6ForeignViewDropValueV1(XL6_ForeignView* input)
{
    if(!xl6ForeignViewReleaseV1(input))
        xl6ErrorScopePropagateFailure((xl6_error_result){false,xrtTakeError()});
}
bool xl6ForeignViewEqualValueV1(XL6_ForeignView* left,XL6_ForeignView* right)
{
    return left==right;
}
static void resultProbeInvalidate(void* raw)
{
    XL6_ForeignResultProbeV1* probe=raw;
    probe->live=false;
}
bool xl6ForeignResultProbePrepareV1(XL6_ForeignResultProbeV1* probe,
    const XL6_ForeignViewDescriptorV1* descriptor,bool root,void* storage,size_t bytes)
{
    if(!probe || probe->self || probe->thread || probe->storage || probe->identity || probe->root || probe->live || probe->observed || probe->reservedRoot || probe->failed ||
        !viewDescriptorValid(descriptor,root) || bytes!=descriptor->watchBytes ||
        (bytes ? !storage || (uintptr_t)storage%descriptor->watchAlignment : storage!=NULL)){
        xrtSetErrorKind(XERR_ARGUMENT);return false;
    }
    probe->descriptor=*descriptor;probe->storage=storage;probe->root=root;probe->thread=xrtThreadCurrentId();
    probe->self=probe;return true;
}
static bool resultProbePrepared(const XL6_ForeignResultProbeV1* probe)
{return probe && probe->self==probe && probe->thread==xrtThreadCurrentId();}
bool xl6ForeignResultProbeReserveRootV1(XL6_ForeignResultProbeV1* probe,
    const XL6_ForeignViewDescriptorV1* descriptor,const XL6_OwnershipDomainV1* domain,const XL6_CodeOwner* owner,
    size_t watchBytes,size_t watchAlignment,unsigned modeFlags)
{
    if(!probe || probe->self || probe->thread || probe->reservedRoot || probe->storage || probe->identity ||
       probe->root || probe->live || probe->observed || probe->failed || !viewDescriptorValid(descriptor,true) ||
       !viewDomainValid(domain) || (viewThreadNeutral(descriptor) && domain) ||
       watchBytes!=descriptor->watchBytes || watchAlignment!=descriptor->watchAlignment ||
       (modeFlags&~XL6_FOREIGN_RESULT_RECORD_UNADOPTED) ||
       ((modeFlags&XL6_FOREIGN_RESULT_RECORD_UNADOPTED) && !descriptor->DestroyUnadopted) ||
       (descriptor->Watch && !(descriptor->flags&XL6_FOREIGN_VIEW_RELIABLE_OWNED_WATCH))){
        xrtSetErrorKind(XERR_ARGUMENT);return false;
    }
    xl6_error_scope errors={0};if(!xl6ErrorScopeBegin(&errors))return false;
    XL6_ForeignView* reserved=NULL;
    if(!xl6ForeignContextReadyV1())xl6ErrorScopeCaptureFailure(&errors);
    if(!errors.failed){
        reserved=viewAllocateReserved(descriptor,owner,true);
        if(!reserved || xrtGetError())xl6ErrorScopeCaptureFailure(&errors);
    }
    if(reserved && !errors.failed){
        reserved->nativeDomain=domain;
        reserved->unadopted=(modeFlags&XL6_FOREIGN_RESULT_RECORD_UNADOPTED)!=0;
        if(!xrtMapInit(&reserved->directory,sizeof(XL6_ForeignView*)))xl6ErrorScopeCaptureFailure(&errors);
    }
    if(errors.failed && reserved){viewDiscardUnpublished(reserved);reserved=NULL;}
    xl6_error_result result=xl6ErrorScopeEnd(&errors);
    if(!result.ok){if(reserved)viewDiscardUnpublished(reserved);return viewPublish(result);}
    probe->descriptor=*descriptor;probe->root=true;probe->thread=xrtThreadCurrentId();
    probe->self=probe;probe->reservedRoot=reserved;return true;
}
bool xl6ForeignResultProbeOwnRecordV1(XL6_ForeignResultProbeV1* probe,void* raw)
{
    if(!resultProbePrepared(probe) || !raw || !probe->reservedRoot || !probe->reservedRoot->unadopted ||
       probe->identity || probe->observed || probe->reservedRoot->rootsPrevious){xrtSetErrorKind(XERR_STATE);return false;}
    /* No allocator, observer or user hook follows allocation before this
     * publication. Even a constructor which never writes an output is owned. */
    probe->identity=raw;probe->live=true;
    viewPublishReservedRoot(probe->reservedRoot,raw);return true;
}
bool xl6ForeignResultProbeObserveV1(XL6_ForeignResultProbeV1* probe,const void* identity)
{
    /* The control stores identity/lifetime, not a writable language pointer.
     * Immutable native records use the same cold owning protocol. */
    void* raw=(void*)identity;
    if(!resultProbePrepared(probe) || probe->observed){xrtSetErrorKind(XERR_STATE);return false;}
    probe->observed=true;
    if(probe->reservedRoot){
        XL6_ForeignView* view=probe->reservedRoot;
        if(view->unadopted){
            if(!view->rootsPrevious || !view->raw || raw!=probe->identity){probe->failed=true;xrtSetErrorKind(XERR_STATE);return false;}
            return true;
        }
        probe->identity=raw;
        if(!raw)return true;
        viewPublishReservedRoot(view,raw);probe->live=true;
        if(!viewObserveReservedRoot(view)){probe->failed=true;return false;}
        return true;
    }
    probe->identity=raw;if(!raw)return true;probe->live=true;
    xl6_error_scope errors={0};if(!xl6ErrorScopeBegin(&errors)){probe->failed=true;return false;}
    bool watched=!probe->descriptor.Watch || probe->descriptor.Watch(raw,probe->storage,resultProbeInvalidate,probe);
    if(!watched){probe->live=false;xl6ErrorScopeCaptureFailure(&errors);}
    if(xrtGetError())xl6ErrorScopeCaptureFailure(&errors);
    xl6_error_result result=xl6ErrorScopeEnd(&errors);probe->failed=!result.ok;return viewPublish(result);
}
bool xl6ForeignResultProbeStorageAdoptedV1(XL6_ForeignResultProbeV1* probe)
{
    if(!resultProbePrepared(probe) || !probe->reservedRoot || !probe->reservedRoot->unadopted ||
       !probe->reservedRoot->raw || !probe->reservedRoot->rootsPrevious){xrtSetErrorKind(XERR_STATE);return false;}
    /* The native status is authoritative for ownership transfer, even if an
     * earlier language callback failed. Always switch cleanup responsibility. */
    XL6_ForeignView* view=probe->reservedRoot;xrtownershipscope mutation={0};viewMutationBegin(&mutation);
    view->unadopted=false;viewMutationEnd(&mutation);probe->observed=true;
    if(!viewObserveReservedRoot(view)){probe->failed=true;return false;}return true;
}
XL6_ForeignView* xl6ForeignResultProbeMaterializeRootV1(XL6_ForeignResultProbeV1* probe)
{
    if(!resultProbePrepared(probe) || !probe->root || !probe->reservedRoot || !probe->observed || probe->failed ||
       !probe->reservedRoot->raw || probe->reservedRoot->unadopted || !probe->reservedRoot->binding ||
       xrtAtomic32Load(&probe->reservedRoot->closing,XMEMORY_ACQUIRE)){
        xrtSetErrorKind(XERR_STATE);return NULL;
    }
    XL6_ForeignView* view=probe->reservedRoot;xrtownershipscope mutation={0};viewMutationBegin(&mutation);
    xrtAtomic64Store(&view->external,1,XMEMORY_RELEASE);probe->reservedRoot=NULL;probe->live=false;
    viewMutationEnd(&mutation);return view;
}
bool xl6ForeignResultProbeAliveV1(const XL6_ForeignResultProbeV1* probe)
{
    if(!resultProbePrepared(probe) || !probe->observed)return false;
    return probe->reservedRoot ? probe->reservedRoot->raw!=NULL:probe->live;
}
bool xl6ForeignResultProbeEndV1(XL6_ForeignResultProbeV1* probe)
{
    if(!probe){xrtSetErrorKind(XERR_ARGUMENT);return false;}
    if(!probe->self && !probe->thread && !probe->storage && !probe->identity && !probe->root &&
       !probe->observed && !probe->live && !probe->reservedRoot && !probe->failed)return true;
    if(!resultProbePrepared(probe)){xrtSetErrorKind(XERR_STATE);return false;}
    XL6_ForeignView* reserved=probe->reservedRoot;
    if(reserved){
        /* Detach the stack token before arbitrary native destruction can
         * reenter. The queue already/now owns every undischarged native duty. */
        *probe=(XL6_ForeignResultProbeV1){0};
        if(!reserved->rootsPrevious){viewDiscardUnpublished(reserved);return true;}
        xl6_error_scope errors={0};if(!xl6ErrorScopeBegin(&errors))abort();
        if(!viewCloseBody(reserved) || xrtGetError())xl6ErrorScopeCaptureFailure(&errors);
        viewDrop(reserved,NULL);if(xrtGetError())xl6ErrorScopeCaptureFailure(&errors);
        return viewPublish(xl6ErrorScopeEnd(&errors));
    }
    if(probe->storage && probe->descriptor.Unwatch)probe->descriptor.Unwatch(probe->storage);
    *probe=(XL6_ForeignResultProbeV1){0};return true;
}
