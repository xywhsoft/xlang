#define XRT_MODULE_ONCE
#include "src/common/xl6_xrt.h"
#include "xl_foreign_error.h"
#include "src/runtime/xl6_deferred_cleanup.h"
#include <stdlib.h>
#include <stdio.h>

#if defined(_WIN32)
#include <windows.h>
#if defined(__TINYC__) && !defined(SRWLOCK_INIT)
/* The bundled Windows headers predate SRW locks. */
typedef struct { PVOID Ptr; } SRWLOCK, *PSRWLOCK;
#define SRWLOCK_INIT {0}
void WINAPI AcquireSRWLockExclusive(PSRWLOCK lock);
void WINAPI ReleaseSRWLockExclusive(PSRWLOCK lock);
#endif
static DWORD xl6_foreign_error_key = FLS_OUT_OF_INDEXES;
static XL6_BorrowedFlsKey xl6_foreign_error_registration;
static SRWLOCK borrowedFlsLock = SRWLOCK_INIT;
static XL6_BorrowedFlsKey* borrowedFlsKeys;
static bool borrowedFlsRetiring;

uint32_t xl6BorrowedFlsAllocateV1(XL6_BorrowedFlsKey* key)
{
    DWORD index = FLS_OUT_OF_INDEXES;
    AcquireSRWLockExclusive(&borrowedFlsLock);
    if (!borrowedFlsRetiring && !key->registered) {
        index = FlsAlloc(NULL);
        if (index != FLS_OUT_OF_INDEXES) {
            key->index = index;
            key->registered = true;
            key->next = borrowedFlsKeys;
            borrowedFlsKeys = key;
        }
    }
    ReleaseSRWLockExclusive(&borrowedFlsLock);
    return index;
}

/* All registered indices were allocated with no destructor. FlsFree cannot
 * call back into the runtime while its registry lock is held. */
static bool freeBorrowedFlsKey(XL6_BorrowedFlsKey** link)
{
    XL6_BorrowedFlsKey* key = *link;
    if (!FlsFree(key->index)) return false;
    *link = key->next;
    *key = (XL6_BorrowedFlsKey){0};
    return true;
}

bool xl6BorrowedFlsFreeV1(XL6_BorrowedFlsKey* key)
{
    AcquireSRWLockExclusive(&borrowedFlsLock);
    XL6_BorrowedFlsKey** link = &borrowedFlsKeys;
    while (*link && *link != key) link = &(*link)->next;
    bool freed = *link && freeBorrowedFlsKey(link);
    ReleaseSRWLockExclusive(&borrowedFlsLock);
    return freed;
}

bool xl6BorrowedFlsRetireV1(void)
{
    AcquireSRWLockExclusive(&borrowedFlsLock);
    borrowedFlsRetiring = true;
    while (borrowedFlsKeys && freeBorrowedFlsKey(&borrowedFlsKeys)) {}
    bool retired = borrowedFlsKeys == NULL;
    ReleaseSRWLockExclusive(&borrowedFlsLock);
    return retired;
}
#else
#include <pthread.h>
static pthread_key_t xl6_foreign_error_key;
#endif
static xonce xl6_foreign_error_once = XRT_ONCE_INIT;
static xatomic32 xl6_foreign_error_ready;
static xatomicptr xl6_deferred_cleanup;
XL6_FOREIGN_API void* volatile const* const xl6DeferredCleanupHeadV1=&xl6_deferred_cleanup.Value;

/* This resident slot is naturally aligned and always live. Its readers
 * need acquire ordering. TinyCC's general atomic load uses compare/exchange,
 * while an aligned x86-64 load already has the required ordering. */
#if defined(__TINYC__) && defined(__x86_64__)
_Static_assert(_Alignof(xatomicptr) >= sizeof(void*), "deferred queue pointer must be aligned");
_Static_assert(_Alignof(xatomic32) >= sizeof(uint32), "error context flag must be aligned");
#define XL6_ERROR_READY_LOAD() __extension__ ({ \
    uint32 ready; \
    __asm__ __volatile__("movl (%1), %0" \
        : "=r"(ready) : "r"(&xl6_foreign_error_ready.Value) : "memory"); \
    ready; \
})
#define XL6_DEFERRED_LOAD() __extension__ ({ \
    void* head; \
    __asm__ __volatile__("movq (%1), %0" \
        : "=r"(head) : "r"(&xl6_deferred_cleanup.Value) : "memory"); \
    head; \
})
#elif (defined(__GNUC__) || defined(__clang__)) && !defined(__TINYC__)
#define XL6_ERROR_READY_LOAD() __atomic_load_n(&xl6_foreign_error_ready.Value, __ATOMIC_ACQUIRE)
#define XL6_DEFERRED_LOAD() __atomic_load_n(&xl6_deferred_cleanup.Value, __ATOMIC_ACQUIRE)
#else
#define XL6_ERROR_READY_LOAD() xrtAtomic32Load(&xl6_foreign_error_ready,XMEMORY_ACQUIRE)
#define XL6_DEFERRED_LOAD() xrtAtomicPtrLoad(&xl6_deferred_cleanup,XMEMORY_ACQUIRE)
#endif

bool xl6DeferredCleanupPendingV1(void)
{
    return XL6_DEFERRED_LOAD()!=NULL;
}

void* volatile const* xl6DeferredCleanupPendingAddressV1(void)
{
    return xl6DeferredCleanupHeadV1;
}

XL6_FOREIGN_API void xl6DeferredCleanupScheduleV1(XL6_DeferredCleanupV1* work)
{
    if (!work || !work->Run) abort();
    uint32 expected=0;
    if (!xrtAtomic32CompareExchange(&work->scheduled,&expected,1,XMEMORY_ACQ_REL,XMEMORY_ACQUIRE)) return;
    void* head=XL6_DEFERRED_LOAD();
    do { work->next=head; }
    while (!xrtAtomicPtrCompareExchange(&xl6_deferred_cleanup,&head,work,XMEMORY_ACQ_REL,XMEMORY_ACQUIRE));
}

static bool xl6ForeignErrorKeyInit(void* data)
{
    (void)data;
#if defined(_WIN32)
    /* Match XRT's default error isolation: different Windows fibers may have
     * live native stacks on one OS thread. A plain TLS pointer aliases them. */
    xl6_foreign_error_key = xl6BorrowedFlsAllocateV1(&xl6_foreign_error_registration);
    if (xl6_foreign_error_key == FLS_OUT_OF_INDEXES) return false;
#else
    if (pthread_key_create(&xl6_foreign_error_key, NULL) != 0) return false;
#endif
    xrtAtomic32Store(&xl6_foreign_error_ready,1,XMEMORY_RELEASE);
    return true;
}

#define XL6_ERROR_KEY_READY() \
    (XL6_ERROR_READY_LOAD() || xrtOnce(&xl6_foreign_error_once,xl6ForeignErrorKeyInit,NULL))

static xl6_foreign_error_scope* xl6ForeignErrorTop(void)
{
#if defined(_WIN32)
    return (xl6_foreign_error_scope*)FlsGetValue(xl6_foreign_error_key);
#else
    return (xl6_foreign_error_scope*)pthread_getspecific(xl6_foreign_error_key);
#endif
}

static bool xl6ForeignErrorSetTop(xl6_foreign_error_scope* scope)
{
#if defined(_WIN32)
    return FlsSetValue(xl6_foreign_error_key, scope) != 0;
#else
    return pthread_setspecific(xl6_foreign_error_key, scope) == 0;
#endif
}

XL6_FOREIGN_API bool xl6ErrorScopeCanAcceptDeferredFailureV1(void)
{
    if(!XL6_ERROR_KEY_READY())return false;
    xl6_foreign_error_scope* scope=xl6ForeignErrorTop();
    return scope!=NULL && !scope->failed && xrtGetError()==NULL;
}

static void xl6ForeignErrorSetFailure(xerrkind kind, const char* message)
{
    xrtSetErrorTake(xrtErrorCreate(kind, "xlang", 0, message));
}

XL6_FOREIGN_API bool xl6ErrorScopeBegin(xl6_error_scope* scope)
{
    if (scope == NULL) {
        xl6ForeignErrorSetFailure(XERR_ARGUMENT, "error scope is null");
        return false;
    }
    scope->previous = NULL;
    scope->pending = NULL;
    scope->previous_diagnostic = NULL;
    scope->failed = false;
    if (!XL6_ERROR_KEY_READY()) {
        xl6ForeignErrorSetFailure(XERR_MEMORY, "error scope context initialization failed");
        return false;
    }
    scope->previous = xl6ForeignErrorTop();
    if (!xl6ForeignErrorSetTop(scope)) {
        xl6ForeignErrorSetFailure(XERR_MEMORY, "error scope context binding failed");
        return false;
    }
    /* Taking an empty diagnostic still writes the XRT execution-local slot. */
    if (xrtGetError() != NULL) scope->previous_diagnostic = xrtTakeError();
    return true;
}

XL6_FOREIGN_API bool xl6ErrorScopeBeginCleanup(xl6_error_scope* scope, bool knownFailure)
{
    if (!xl6ErrorScopeBegin(scope)) return false;
    if (scope->previous != NULL && scope->previous->failed) {
        scope->failed = true;
        scope->pending = xrtErrorRef(scope->previous->pending);
    } else if (knownFailure || scope->previous_diagnostic != NULL) {
        scope->failed = true;
        scope->pending = xrtErrorRef(scope->previous_diagnostic);
    }
    return true;
}

XL6_FOREIGN_API xl6_error_result xl6ErrorScopeEnd(xl6_error_scope* scope)
{
    xerror* diagnostic;
    xerror* failure;
    xl6_foreign_error_result result = { false, NULL };
    if (scope == NULL || xl6ForeignErrorTop() != scope) {
        result.error = xrtErrorCreate(XERR_STATE, "xlang", 0,
            "foreign call error scopes must end in stack order");
        return result;
    }
    /* Binding a previously installed scope cannot require a new heap object.
     * An OS binding failure is a runtime invariant failure: never continue
     * with a pointer to a stack frame that is about to disappear. */
    if (!xl6ForeignErrorSetTop(scope->previous)) abort();
    scope->previous = NULL;
    /* Restoring an empty slot through XRT also takes the error-handler lock.
     * The successful empty transaction has no diagnostic to transfer. */
    if (!scope->failed && scope->previous_diagnostic == NULL && xrtGetError() == NULL) {
        result.ok = true;
        return result;
    }
    diagnostic = xrtTakeError();
    /* A failed step may have no diagnostic (e.g. allocation failure). The
     * failure bit, not a non-NULL pointer, latches the first outcome. Never
     * replace that outcome with a diagnostic from a later cleanup step. */
    failure = scope->failed ? scope->pending : diagnostic;
    result.ok = !scope->failed && failure == NULL;
    result.error = failure;
    if (scope->failed) xrtErrorFree(diagnostic);
    scope->pending = NULL;
    xrtSetErrorTake(scope->previous_diagnostic);
    scope->previous_diagnostic = NULL;
    return result;
}

XL6_FOREIGN_API bool xl6ForeignCallBegin(xl6_foreign_error_scope* scope)
{
    return xl6ErrorScopeBegin(scope);
}

XL6_FOREIGN_API xl6_foreign_error_result xl6ForeignCallEnd(xl6_foreign_error_scope* scope)
{
    return xl6ErrorScopeEndAtSafePointV1(scope);
}

XL6_FOREIGN_API xl6_error_result xl6ErrorScopeEndAtSafePointV1(xl6_error_scope* scope)
{
    /* The ordinary empty path adds one acquire load, without another FLS or
     * diagnostic lookup, allocation, graph lock or callback. */
    if (!XL6_DEFERRED_LOAD()) return xl6ErrorScopeEnd(scope);
    if (scope == NULL || xl6ForeignErrorTop() != scope) return xl6ErrorScopeEnd(scope);
    /* Latch the primary failure before destructors can execute language code.
     * A failed drain without a diagnostic must still fail this boundary. */
    if (xrtGetError() != NULL) xl6ErrorScopeCaptureFailure(scope);
    XL6_DeferredCleanupV1* work=xrtAtomicPtrExchange(&xl6_deferred_cleanup,NULL,XMEMORY_ACQ_REL);
    while (work) {
        XL6_DeferredCleanupV1* next=work->next;
        work->next=NULL;
        /* Read next before permitting a new scheduling operation to own it. */
        xrtAtomic32Store(&work->scheduled,0,XMEMORY_RELEASE);
        if (!work->Run() || xrtGetError()!=NULL) xl6ErrorScopeCaptureFailure(scope);
        work=next;
    }
    return xl6ErrorScopeEnd(scope);
}

#if (defined(__GNUC__) || defined(__clang__)) && !defined(__TINYC__)
__attribute__((noinline))
#endif
static bool xl6FinishDeferredLeafCleanup(void)
{
    xl6_error_scope scope={0};
    if (!xl6ErrorScopeBegin(&scope)) abort();
    xl6_error_result result=xl6ErrorScopeEndAtSafePointV1(&scope);
    if (!result.ok) xrtSetErrorTake(result.error);
    return result.ok;
}

XL6_FOREIGN_API bool xl6ErrorScopeCompleteLeafCleanupV1(void)
{
    return !XL6_DEFERRED_LOAD() || xl6FinishDeferredLeafCleanup();
}

#undef XL6_DEFERRED_LOAD

XL6_FOREIGN_API void xl6ErrorScopeCaptureFailure(xl6_error_scope* scope)
{
    xerror* error;
    /* This is a generated-program invariant. Continuing after a mismatched
     * scope would consume another transaction's diagnostic and lose errors. */
    if (scope == NULL || xl6ForeignErrorTop() != scope) abort();
    error = xrtTakeError();
    if (!scope->failed)
        scope->pending = error;
    else
        xrtErrorFree(error);
    scope->failed = true;
}

XL6_FOREIGN_API void xl6ErrorScopeNoteCleanupV1(xl6_error_scope* scope,const xerror* original)
{
    static const char suffix[]=".cleanup";
    static const char label[]="\n  cleanup also failed: ";
    if(!original || !scope->pending || scope->pending==original) return;
    xerror* secondary=scope->pending;
    xstrview domain=xrtErrorDomainView(secondary);
    if(domain.Size<=sizeof(suffix)-1 ||
        memcmp(domain.Data+domain.Size-(sizeof(suffix)-1),suffix,sizeof(suffix)-1)!=0) return;

    xerror* ambient=xrtTakeError();
    xstrview message=xrtErrorMessageView(original), detail=xrtErrorMessageView(secondary);
    const size_t labelSize=sizeof(label)-1;
    xerror* combined=NULL;
    if(message.Size<=SIZE_MAX-labelSize && detail.Size<=SIZE_MAX-message.Size-labelSize){
        size_t size=message.Size+labelSize+detail.Size;
        char* buffer=xrtMalloc(size);
        if(buffer){
            if(message.Size)memcpy(buffer,message.Data,message.Size);
            memcpy(buffer+message.Size,label,labelSize);
            if(detail.Size)memcpy(buffer+message.Size+labelSize,detail.Data,detail.Size);
            xerrordescview description={xrtErrorKind(original),xrtErrorCode(original),xrtErrorSystemCode(original),
                xrtErrorDomainView(original),xrtErrorOperationView(original),{buffer,size},
                xrtErrorDataView(original),xrtErrorCause(original)};
            xerrorlocationview location={xrtErrorFileView(original),xrtErrorLine(original),xrtErrorColumn(original)};
            combined=xrtErrorBuildViewAt(&description,&location);
            xrtFree(buffer);
        }
    }
    scope->pending=combined ? combined : xrtErrorRef(original);
    xrtErrorFree(secondary);
    xrtSetErrorTake(ambient);
}

static void xl6ErrorScopeRecordFailure(xl6_error_scope* scope,xerror* original)
{
    if (scope != NULL && !scope->failed) {
        scope->failed = true;
        if (original != NULL)
            scope->pending = xrtErrorRef(original);
    }
}

static void xl6ErrorScopeObserveFailure(xerror* original)
{
    if (XL6_ERROR_KEY_READY()) xl6ErrorScopeRecordFailure(xl6ForeignErrorTop(),original);
}

XL6_FOREIGN_API void xl6ErrorScopePropagateFailure(xl6_error_result failure)
{
    if (failure.ok) abort();
    xl6ErrorScopeObserveFailure(failure.error);
    xrtSetErrorTake(failure.error);
}

XL6_FOREIGN_API bool xl6ErrorScopeTryPropagateFailureV1(xl6_error_result* failure)
{
    if(!failure || failure->ok || !XL6_ERROR_KEY_READY())return false;
    xl6_error_scope* scope=xl6ForeignErrorTop();
    if(!scope)return false;
    xl6ErrorScopeRecordFailure(scope,failure->error);
    xrtSetErrorTake(failure->error);
    *failure=(xl6_error_result){true,NULL};return true;
}

#undef XL6_ERROR_KEY_READY
#undef XL6_ERROR_READY_LOAD

XL6_FOREIGN_API void xl6ForeignCallbackFail(void)
{
    xerror* original = xrtTakeError();
    xerror* diagnostic;
    xerrordescview description;
    xerrorlocationview location;
    /* The checked result is authoritative, including a missing diagnostic.
     * A fallback helps bare C callers, but cannot become the first semantic
     * error of an already active checked transaction. */
    xl6ErrorScopeObserveFailure(original);
    if (original == NULL)
        original = xrtErrorCreate(XERR_STATE, "xlang", 0,
            "language callback failed without an error");
    if (original == NULL) return;
    description.Kind = xrtErrorKind(original);
    description.Code = xrtErrorCode(original);
    description.SystemCode = xrtErrorSystemCode(original);
    description.Domain = xrtErrorDomainView(original);
    description.Operation = (xstrview){"callback", 8};
    description.Message = xrtErrorMessageView(original);
    description.Data = xrtErrorDataView(original);
    description.Cause = xrtErrorCause(original);
    location.File = xrtErrorFileView(original);
    location.Line = xrtErrorLine(original);
    location.Column = xrtErrorColumn(original);
    diagnostic = xrtErrorBuildViewAt(&description, &location);
    /* Diagnostic allocation failure cannot replace a preserved language error. */
    xrtSetErrorTake(diagnostic != NULL ? diagnostic : xrtErrorRef(original));
    xrtErrorFree(original);
}

XL6_FOREIGN_API void xl6ForeignStatusFailureV1(int status,const char* operation)
{
    if(xrtGetError())return;
    char message[256];
    snprintf(message,sizeof(message),"Native C operation %.192s failed with status %d.",
        operation && *operation ? operation : "<unknown>",status);
    xerrordesc description={0};description.Kind=XERR_STATE;
    description.Domain="xlang.foreign";description.Code=status;
    description.Operation=operation;description.Message=message;
    xerror* error=xrtErrorBuild(&description);
    if(error)xrtSetErrorTake(error);
}

XL6_FOREIGN_API void xl6ForeignIntegerFailureV1(int64_t result,const char* operation)
{
    if(xrtGetError())return;
    char message[112];
    snprintf(message,sizeof(message),"Native C integer result %lld is below its declared lower bound.",(long long)result);
    xerrordesc description={0};description.Kind=XERR_STATE;
    description.Domain="xlang.foreign";
    description.Code=result<INT32_MIN ? INT32_MIN:(int32_t)result;
    description.Operation=operation;description.Message=message;
    xerror* error=xrtErrorBuild(&description);
    if(error)xrtSetErrorTake(error);
}
