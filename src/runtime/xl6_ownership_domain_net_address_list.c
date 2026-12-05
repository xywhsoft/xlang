#include "include/xrt_decl.h"
#include "include/xruntime_decl.h"
#include "include/xl_clock.h"
#include "xl6_ownership_domain_impl.h"
#include "xl6_native_handle.h"
#include "xl6_text_value.h"
#include "src/api/xl_foreign_error.h"
static bool trace(const xvalue* value,xrtownershipvisitor visit,void* context)
{
    void* raw=NULL;void* user=NULL;const xvaluehandleops* ops=NULL;
    return visit&&xrtValueGetHandle(value,&raw,&ops,&user)&&raw&&!user&&
        ops==xl6NetAddressListHandlePolicyV1Get()->Ops&&visit(xrtNetAddrListOwnership(raw),context);
}
XL6_DEFINE_NATIVE_HANDLE_POLICY(xl6NetAddressListHandlePolicyV1Get,xl6NetAddressListDestroyV1,trace)
static bool load(XL6_OwnershipCatalog* catalog)
{return xl6OwnershipCatalogAddHandleV1(catalog,xl6NetAddressListHandlePolicyV1Get());}
XL6_OWNERSHIP_QUERY(NetAddressList)
{
    (void)policies;(void)preparation;(void)completion;
    *adapter=xrtNetAddrListOwnershipAdapterV1(ref);return *adapter!=NULL;
}
XL6_OWNERSHIP_DOMAIN(NetAddressList,load,ownershipDomainNetAddressList)
