#ifndef XL6_FUTURE_LEAF_H
#define XL6_FUTURE_LEAF_H

/* Included after the XRT declarations. Executable-local leaf policies and
 * the resident policy table must agree on disposal and terminal errors.
 * Only the resident table is admitted by the ownership graph. */
static inline void xl6FuturePayloadDropValue(void* value, void* context)
{ (void)context; xrtFree(value); }
static inline void xl6FuturePayloadDropString(void* value, void* context)
{
    (void)context;
    if (value != NULL) { xrtFree((void*)((xstrview*)value)->Data); xrtFree(value); }
}
static inline bool xl6PayloadTraceLeaf(const void* value, const void* data, xrtownershipvisitor visit, void* context)
{ (void)value; (void)context; return data == NULL && visit != NULL; }

#define XL6_FUTURE_LEAF_POLICY(drop) {sizeof(xfuturepayloadownershipv1), (drop), xl6PayloadTraceLeaf}

#ifdef XL6_FUTURE_PAYLOAD_RESIDENT
bool xl6PayloadObserveOutcome(int state, const xerror* error)
#else
static inline bool xl6FutureLeafObserveOutcome(int state, const xerror* error)
#endif
{
    switch (state) {
    case XFUTURE_RESOLVED: xrtClearError(); return true;
    case XFUTURE_FAILED:
        if (error != NULL) xrtSetErrorTake(xrtErrorRef(error));
        else xrtSetErrorKind(XERR_INTERNAL);
        break;
    case XFUTURE_CANCELLED: {
        xerrordesc desc = {XERR_CANCELLED, 0, 0, "xlang", "await",
            "future cancel requested.", "CancelledError", NULL};
        xerror* cancelled = xrtErrorBuild(&desc);
        if (cancelled != NULL) xrtSetErrorTake(cancelled);
        else xrtSetErrorKind(XERR_CANCELLED);
        break;
    }
    case XFUTURE_CLOSED: xrtSetErrorKind(XERR_CLOSED); break;
    default: xrtSetErrorKind(XERR_STATE); break;
    }
    return false;
}

#endif
