#ifndef XL6_FOREIGN_ERROR_ABI
#define XL6_FOREIGN_ERROR_ABI

#include <stdbool.h>
#include <stdint.h>
typedef struct xerror xerror;

/* Shared runtime ABI, never module-local generated TLS. A synchronous foreign
 * CALL owns one stack scope. End returns an explicit success flag and an owned
 * error (possibly NULL on allocation failure), restoring the pre-call
 * diagnostic independently. The caller must consume the returned error even
 * if argument cleanup changes the XRT diagnostic slot.
 * Scopes cannot be copied, suspended across execution contexts, or ended out
 * of order. Each successful Begin requires exactly one End. */
typedef struct xl6_foreign_error_scope {
    struct xl6_foreign_error_scope* previous;
    xerror* pending;
    xerror* previous_diagnostic;
    bool failed;
} xl6_foreign_error_scope;
#ifndef XL6_ERROR_RESULT_ABI_DEFINED
#define XL6_ERROR_RESULT_ABI_DEFINED
typedef struct xl6_foreign_error_result {
    bool ok;
    xerror* error;
} xl6_foreign_error_result;
typedef xl6_foreign_error_result xl6_error_result;
#endif

/* Cleanup and foreign calls nest on ONE execution-context-local boundary
 * stack. A second independent cleanup TLS stack would publish failures past
 * an intervening language catch. Keep the original ABI names as aliases for
 * existing generated modules; new cleanup programs use the neutral names. */
typedef xl6_foreign_error_scope xl6_error_scope;

#ifndef XL6_FOREIGN_API
#if defined(_WIN32) && (defined(XL_BUILD_DLL) || defined(XL6_BUILD_SHARED))
#define XL6_FOREIGN_API __declspec(dllexport)
#elif defined(__GNUC__) && !defined(_WIN32)
#define XL6_FOREIGN_API __attribute__((visibility("default")))
#else
#define XL6_FOREIGN_API
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
/* Static registrations for callback-free borrowed FLS keys, owned by this
 * runtime image. The actual FLS index is cached by each hot-path caller. */
typedef struct XL6_BorrowedFlsKey {
    struct XL6_BorrowedFlsKey* next;
    uint32_t index;
    bool registered;
} XL6_BorrowedFlsKey;
uint32_t xl6BorrowedFlsAllocateV1(XL6_BorrowedFlsKey* key);
/* Roll back a slot whose initializer has not published the index. */
bool xl6BorrowedFlsFreeV1(XL6_BorrowedFlsKey* key);
/* Terminal only, after caller quiescence and successful XRT retirement.
 * No callbacks, XRT diagnostics, or loader-lock entry. False permits retry. */
bool xl6BorrowedFlsRetireV1(void);
#endif

XL6_FOREIGN_API bool xl6ErrorScopeBegin(xl6_error_scope* scope);
/* Finalization joins an already escaping outcome instead of handling it.
 * Inherit the immediate parent's first failure (including a NULL diagnostic),
 * otherwise the incoming diagnostic. knownFailure marks a caller's explicit
 * failed carrier when no parent scope/diagnostic can represent that failure.
 * End still returns an owned result; only the boundary publishes it. */
XL6_FOREIGN_API bool xl6ErrorScopeBeginCleanup(xl6_error_scope* scope, bool knownFailure);
XL6_FOREIGN_API xl6_error_result xl6ErrorScopeEnd(xl6_error_scope* scope);
/* Generated language cleanup / completed foreign-operation boundary only:
 * all native storage addresses must have been relinquished. Drain deferred
 * foreign destruction before closing the checked outcome. Raw native Drop
 * callbacks use ordinary End and leave the enclosing operation to drain. */
XL6_FOREIGN_API xl6_error_result xl6ErrorScopeEndAtSafePointV1(xl6_error_scope* scope);
/* Completes a safe point after a destructor that preserves diagnostics and
 * cannot enter language code. When empty the queue needs no error scope. */
XL6_FOREIGN_API bool xl6ErrorScopeCompleteLeafCleanupV1(void);

/* Called after an explicit failed cleanup step, with this scope on top.
 * Consumes its diagnostic into the first-error accumulator and clears the
 * diagnostic slot so subsequent steps execute independently. A failed step
 * without an allocated error still sets the separate failure bit and latches
 * a NULL first diagnostic: a later error must not replace the first failure.
 * Every step must still run: this operation never performs control transfer. */
XL6_FOREIGN_API void xl6ErrorScopeCaptureFailure(xl6_error_scope* scope);

/* In an exceptional finally, a native diagnostic from a *.cleanup domain
 * is a secondary cleanup failure. Preserve the suspended original.
 * Both arguments are borrowed; the pending slot keeps its own error ref. */
XL6_FOREIGN_API void xl6ErrorScopeNoteCleanupV1(xl6_error_scope* scope,const xerror* original);

/* Consumes a failed result at a void native callback boundary (e.g. an object
 * finalizer). Publishes the ORIGINAL diagnostic and propagates failure only
 * to the immediate enclosing scope. Do not use on an ordinary language error
 * edge: its catch/cleanup CFG owns the result until it actually escapes.
 * A checked NULL/false/status return instead publishes the owned diagnostic
 * with xrtSetErrorTake(result.error) and returns its explicit failure carrier.
 * Do not substitute that rule for diagnostic-only APIs: a NULL diagnostic
 * cannot represent their failure independently of an enclosing call scope. */
XL6_FOREIGN_API void xl6ErrorScopePropagateFailure(xl6_error_result failure);
/* Consume only if an enclosing boundary exists; otherwise leave the owned
 * failure unchanged for the callback owner's deferred checked delivery. */
XL6_FOREIGN_API bool xl6ErrorScopeTryPropagateFailureV1(xl6_error_result*);
/* Read-only cold deferred-delivery admission. True only inside a currently
 * successful checked scope. Does not allocate, create a scope, consume a
 * diagnostic or mark a failure. Call after scope initialization. */
XL6_FOREIGN_API bool xl6ErrorScopeCanAcceptDeferredFailureV1(void);

XL6_FOREIGN_API bool xl6ForeignCallBegin(xl6_foreign_error_scope* scope);
XL6_FOREIGN_API xl6_foreign_error_result xl6ForeignCallEnd(xl6_foreign_error_scope* scope);

/* Called only when a verified language callback returns failure, not whenever
 * language code raises: errors caught inside the callback must not escape.
 * Retains the first original error in the immediate error scope. Publishes a
 * separate callback diagnostic with the original payload, source location and
 * cause; native code may consume that diagnostic without handling the language
 * exception. With no scope, only the native diagnostic is published. */
XL6_FOREIGN_API void xl6ForeignCallbackFail(void);
/* Cold failure reporting for a declaration-driven integer status contract.
 * Preserves an existing native diagnostic; the caller still captures the
 * independent failed status even if diagnostic allocation fails. */
XL6_FOREIGN_API void xl6ForeignStatusFailureV1(int status,const char* operation);
/* A wide failing result keeps its full decimal value in the diagnostic.
 * Code is saturated only below INT32_MIN, because XRT error codes are int32. */
XL6_FOREIGN_API void xl6ForeignIntegerFailureV1(int64_t result,const char* operation);

#ifdef __cplusplus
}
#endif

#endif
