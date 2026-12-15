#define XRT_MODULE_MEMORY
#define XRT_MODULE_FUTURE
#ifndef XL6_TYPED_ASYNC
#define XRT_MODULE_VALUE
#define XRUNTIME_MODULE_RUNTIME_VALUE_FUTURE
#endif
#include "src/common/xl6_xrt.h"
#include "xl6_future_payload.h"
#define XL6_FUTURE_PAYLOAD_RESIDENT
#include "xl6_future_leaf.h"
#undef XL6_FUTURE_PAYLOAD_RESIDENT
#include "xl6_future_refs.h"
#ifndef XL6_TYPED_ASYNC
#include "xl6_closure.h"
#include "xl6_generator.h"
#include "src/api/xl_foreign_error.h"

bool xl6PayloadReadFutureV1(const xvalue* source, uint64_t identity,
    unsigned int mode, xfuture** output)
{
    xl6_error_scope scope={0}; xfuture* owned=NULL; bool ok=false;
    if (!xl6ErrorScopeBegin(&scope)) {
        xl6ErrorScopePropagateFailure((xl6_error_result){false,xrtTakeError()}); return false;
    }
    if (!identity || !output || *output || mode>XL6_FUTURE_VALUE_TRY) xrtSetErrorKind(XERR_ARGUMENT);
    else if (source && mode==XL6_FUTURE_VALUE_NULLABLE && xrtValueType(source)==XVALUE_NULL) ok=true;
    else if (!source || xrtValueTypeId(source)!=identity || !xrtValueIsFuture(source))
        { if (source && mode==XL6_FUTURE_VALUE_TRY) ok=true; else xrtSetErrorKind(XERR_TYPE); }
    else {
        xfuture* borrowed=xrtValueGetFuture(source);
        if (borrowed) owned=xrtFutureRef(borrowed);
        ok=owned!=NULL;
        if (!ok && !xrtGetError()) xrtSetErrorKind(XERR_STATE);
    }
    if (!ok || xrtGetError()) xl6ErrorScopeCaptureFailure(&scope);
    if (scope.failed) { xrtFutureDestroy(owned); owned=NULL; }
    xl6_error_result outcome=xl6ErrorScopeEnd(&scope);
    if (!outcome.ok) { xl6ErrorScopePropagateFailure(outcome); return false; }
    *output=owned; return true;
}

xvalue* xl6PayloadBoxFutureV1(xfuture* future, uint64_t identity)
{
    if (!identity) { xrtSetErrorKind(XERR_ARGUMENT); return NULL; }
    if (!future) return xrtValueRetain(xrtValueNull());
    xvalue* value = xrtValueFuture(future);
    if (!value) {
        if (!xrtGetError()) xrtSetErrorKind(XERR_MEMORY);
        return NULL;
    }
    if (xrtValueTypeIdBind(value, identity)) return value;
    if (!xrtGetError()) xrtSetErrorKind(XERR_TYPE);
    xerror* failure = xrtTakeError();
    xrtValueRelease(value); xrtClearError(); xrtSetErrorTake(failure);
    return NULL;
}

static void xl6FuturePayloadDropXValue(void* value, void* context)
{
    (void)context;
    if (value != NULL) { xrtValueRelease(*(xvalue**)value); xrtFree(value); }
}
static void xl6FuturePayloadDropClosure(void* value, void* context)
{ xl6ClosureRuntimeV1Get()->PayloadDrop(value, context); }
static void xl6FuturePayloadDropGenerator(void* value, void* context)
{
    (void)context;
    if (value != NULL) {
        xl6GeneratorRuntimeV1Get()->Destroy(*(XL6_Generator**)value);
        xrtFree(value);
    }
}

static bool xl6PayloadTraceXValue(const void* value, const void* data, xrtownershipvisitor visit, void* context)
{
    return data == NULL && visit != NULL && (value == NULL ||
        visit(xrtValueOwnership(*(xvalue* const*)value), context));
}
static bool xl6PayloadTraceClosure(const void* value, const void* data, xrtownershipvisitor visit, void* context)
{ return xl6ClosureRuntimeV1Get()->PayloadTrace(value, data, visit, context); }
static bool xl6PayloadTraceGenerator(const void* value, const void* data, xrtownershipvisitor visit, void* context)
{
    return data == NULL && visit != NULL && (value == NULL ||
        visit(xl6GeneratorRuntimeV1Get()->Ownership(*(XL6_Generator* const*)value), context));
}
#endif
static const xfuturepayloadownershipv1 payloadPolicies[] = {
    XL6_FUTURE_LEAF_POLICY(xl6FuturePayloadDropValue),
    XL6_FUTURE_LEAF_POLICY(xl6FuturePayloadDropString),
#ifdef XL6_TYPED_ASYNC
    {0}, /* erased value */
#else
    {sizeof(xfuturepayloadownershipv1), xl6FuturePayloadDropXValue, xl6PayloadTraceXValue},
#endif
    XL6_FUTURE_ERROR_POLICY(xl6FuturePayloadDropError),
    XL6_FUTURE_NESTED_POLICY(xl6FuturePayloadDropFuture),
#ifdef XL6_TYPED_ASYNC
    {0}, {0} /* closure, generator */
#else
    {sizeof(xfuturepayloadownershipv1), xl6FuturePayloadDropClosure, xl6PayloadTraceClosure},
    {sizeof(xfuturepayloadownershipv1), xl6FuturePayloadDropGenerator, xl6PayloadTraceGenerator}
#endif
};
_Static_assert(
    sizeof(payloadPolicies) / sizeof(payloadPolicies[0]) ==
        XL6_FUTURE_PAYLOAD_COUNT - XL6_FUTURE_PAYLOAD_VALUE,
    "future payload kind table is incomplete");
const xfuturepayloadownershipv1* xl6PayloadPolicyGet(XL6_FuturePayloadKind kind)
{
    return kind >= XL6_FUTURE_PAYLOAD_VALUE && kind < XL6_FUTURE_PAYLOAD_COUNT
#ifdef XL6_TYPED_ASYNC
        && payloadPolicies[kind - 1].size
#endif
        ? &payloadPolicies[kind - 1] : NULL;
}
XL6_FuturePayloadDrop xl6PayloadDropGet(XL6_FuturePayloadKind kind)
{ const xfuturepayloadownershipv1* policy = xl6PayloadPolicyGet(kind); return policy ? policy->Drop : NULL; }
XL6_FuturePayloadTrace xl6PayloadTraceGet(XL6_FuturePayloadKind kind)
{ const xfuturepayloadownershipv1* policy = xl6PayloadPolicyGet(kind); return policy ? policy->Trace : NULL; }
bool xl6PayloadResolveOwned(xpromise* promise, void* value, XL6_FuturePayloadKind kind)
{
    const xfuturepayloadownershipv1* policy = xl6PayloadPolicyGet(kind);
    if (policy == NULL) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    return xrtPromiseResolveOwnedPolicyV1(promise, value, policy);
}
const xrtownershipadapterv1* xl6PayloadOwnershipAdapterV1(xrtownershipref ref)
{
    static const xfuturepayloadownershipv1* const allowed[] = {
#ifdef XL6_TYPED_ASYNC
        &payloadPolicies[XL6_FUTURE_PAYLOAD_VALUE-1], &payloadPolicies[XL6_FUTURE_PAYLOAD_STRING-1],
        &payloadPolicies[XL6_FUTURE_PAYLOAD_ERROR-1], &payloadPolicies[XL6_FUTURE_PAYLOAD_FUTURE-1]
    };
#else
        &payloadPolicies[0], &payloadPolicies[1], &payloadPolicies[2],
        &payloadPolicies[3], &payloadPolicies[4], &payloadPolicies[5],
        &payloadPolicies[6]
    };
    _Static_assert(
        sizeof(allowed) / sizeof(allowed[0]) ==
            XL6_FUTURE_PAYLOAD_COUNT - XL6_FUTURE_PAYLOAD_VALUE,
        "future ownership admission omits a resident payload kind");
#endif
    return xrtFutureOwnershipAdapterV1(ref, allowed, sizeof(allowed) / sizeof(allowed[0]));
}
