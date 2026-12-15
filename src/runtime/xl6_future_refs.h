#ifndef XL6_FUTURE_REFS_H
#define XL6_FUTURE_REFS_H

/* A resolved error or nested Future owns one reference. These policies
 * must report the child even when no graph collector is linked. The
 * resident table alone supplies the identities for graph admission. */
static inline void xl6FuturePayloadDropError(void* value, void* context)
{
    (void)context;
    if (value != NULL) { xrtErrorFree(*(xerror**)value); xrtFree(value); }
}
static inline void xl6FuturePayloadDropFuture(void* value, void* context)
{
    (void)context;
    if (value != NULL) { xrtFutureDestroy(*(xfuture**)value); xrtFree(value); }
}
static inline bool xl6PayloadTraceError(const void* value, const void* data, xrtownershipvisitor visit, void* context)
{
    return data == NULL && visit != NULL && (value == NULL ||
        visit(xrtErrorOwnership(*(xerror* const*)value), context));
}
static inline bool xl6PayloadTraceFuture(const void* value, const void* data, xrtownershipvisitor visit, void* context)
{
    return data == NULL && visit != NULL && (value == NULL ||
        visit(xrtFutureOwnership(*(xfuture* const*)value), context));
}

#define XL6_FUTURE_ERROR_POLICY(drop) {sizeof(xfuturepayloadownershipv1), (drop), xl6PayloadTraceError}
#define XL6_FUTURE_NESTED_POLICY(drop) {sizeof(xfuturepayloadownershipv1), (drop), xl6PayloadTraceFuture}

#endif
