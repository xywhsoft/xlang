#include "xl6_log.h"
#include "xl6_native_handle.h"
#include "xl6_ownership_domain_impl.h"
#include "src/api/xl_foreign_error.h"

extern const xlogsinkownershipv1 xl6LogNativeSinkPolicy;

static bool logger_trace(const xvalue* value,xrtownershipvisitor visit,void* context)
{
    void* payload=NULL;void* user=NULL;const xvaluehandleops* ops=NULL;
    return visit&&xrtValueGetHandle(value,&payload,&ops,&user)&&!user&&
        ops==xl6LogHandlePolicyV1Get()->Ops&&visit(xrtLogOwnership(payload),context);
}
static bool sink_trace(const xvalue* value,xrtownershipvisitor visit,void* context)
{
    void* payload=NULL;void* user=NULL;const xvaluehandleops* ops=NULL;
    if(!visit||!xrtValueGetHandle(value,&payload,&ops,&user)||user||ops!=xl6LogSinkHandlePolicyV1Get()->Ops)return false;
    xrtownershipref ref=xrtLogSinkOwnership(payload);return ref.Ops&&visit(ref,context);
}
XL6_DEFINE_NATIVE_HANDLE_POLICY(xl6LogHandlePolicyV1Get,xl6LogDestroyV1,logger_trace)
XL6_DEFINE_NATIVE_HANDLE_POLICY(xl6LogSinkHandlePolicyV1Get,xl6LogSinkDestroyV1,sink_trace)
static bool load_log(XL6_OwnershipCatalog* catalog)
{
    return xl6OwnershipCatalogAddHandleV1(catalog,xl6LogHandlePolicyV1Get())&&
        xl6OwnershipCatalogAddHandleV1(catalog,xl6LogSinkHandlePolicyV1Get())&&
        xl6OwnershipCatalogAddLogSinkV1(catalog,&xl6LogNativeSinkPolicy);
}
XL6_OWNERSHIP_QUERY(Log)
{
    (void)preparation;(void)completion;
    *adapter=xrtLogOwnershipAdapterV1(ref);
    if(!*adapter)*adapter=xrtLogSinkOwnershipAdapterV1(ref,policies->LogSink,policies->LogSinkCount);
    return *adapter!=NULL;
}
XL6_OWNERSHIP_DOMAIN(Log,load_log,ownershipDomainLog)
