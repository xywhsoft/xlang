/* Exact resident capability; selected independently of its producer. */
#include "include/xrt_decl.h"
#include "include/xruntime_decl.h"
#include "include/xl_clock.h"
#include "xl6_ownership_domain_impl.h"
#include "xl6_future_payload.h"

static bool ownershipLoadFuturePayload(XL6_OwnershipCatalog* catalog)
{
#ifdef XL6_TYPED_ASYNC
    for(unsigned kind=XL6_FUTURE_PAYLOAD_VALUE;kind<XL6_FUTURE_PAYLOAD_COUNT;++kind){
        const xfuturepayloadownershipv1* policy=xl6PayloadPolicyGet((XL6_FuturePayloadKind)kind);
        if(policy && !xl6OwnershipCatalogAddPayloadV1(catalog,policy))return false;
    }
#else
    for(unsigned kind=XL6_FUTURE_PAYLOAD_VALUE;kind<XL6_FUTURE_PAYLOAD_COUNT;++kind)
        if(!xl6OwnershipCatalogAddPayloadV1(catalog,xl6PayloadPolicyGet((XL6_FuturePayloadKind)kind)))return false;
#endif
    return true;
}
#ifdef XL6_TYPED_ASYNC
/* Physical Future admission remains with NativeFuture and its complete
 * producer, Watch, cancellation and payload policy lists. */
XL6_OWNERSHIP_DOMAIN(FuturePayload,ownershipLoadFuturePayload,NULL)
#else
XL6_OWNERSHIP_QUERY(FuturePayload)
{
    (void)policies;(void)preparation;(void)completion;
    *adapter=xrtValueFutureOwnershipAdapterV1(ref);return *adapter!=NULL;
}
XL6_OWNERSHIP_DOMAIN(FuturePayload,ownershipLoadFuturePayload,ownershipDomainFuturePayload)
#endif
