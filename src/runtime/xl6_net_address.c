#include "xl6_text_value.h"
#include "xl6_native_handle.h"
#include "src/api/xl_foreign_error.h"
#include "xl6_net_address_raw.h"

void* xl6NetAddressCopyV1(const xnetaddr* address)
{
    if(!address || (address->Family!=XNET_FAMILY_IPV4 && address->Family!=XNET_FAMILY_IPV6)){
        xrtSetErrorKind(XERR_ARGUMENT);return NULL;
    }
    xnetaddr* result=xrtMalloc(sizeof(*result));if(result)*result=*address;return result;
}
void* xl6NetAddressAnyV1(int64_t family,int64_t port)
{
    xnetfamily selected;uint16 number;xnetaddr address;
    return xl6NetAddressFamilyValue(family,&selected) && xl6NetAddressPortValue(port,&number) && xrtNetAddrAny(&address,selected,number)
        ?xl6NetAddressCopyV1(&address):NULL;
}
void* xl6NetAddressLoopbackV1(int64_t family,int64_t port)
{
    xnetfamily selected;uint16 number;xnetaddr address;
    return xl6NetAddressFamilyValue(family,&selected) && xl6NetAddressPortValue(port,&number) && xrtNetAddrLoopback(&address,selected,number)
        ?xl6NetAddressCopyV1(&address):NULL;
}
void* xl6NetAddressDefaultV1(void){return xl6NetAddressAnyV1(XNET_FAMILY_IPV4,0);}
void* xl6NetAddressParseV1(xstrview text,int64_t port)
{
    char input[80];uint16 number;xnetaddr address;
    return xl6NetAddressPortValue(port,&number) && xl6NetAddressNumericText(text,input) && xrtNetAddrParse(&address,input,number)
        ?xl6NetAddressCopyV1(&address):NULL;
}
void* xl6NetAddressEndpointV1(xstrview text,int64_t port)
{
    char input[80];uint16 number;xnetaddr address;
    return xl6NetAddressPortValue(port,&number) && xl6NetAddressNumericText(text,input) && xrtNetAddrParseEndpoint(&address,input,number)
        ?xl6NetAddressCopyV1(&address):NULL;
}
void xl6NetAddressDestroyV1(void* address){xrtFree(address);}
int64_t xl6NetAddressFamilyV1(void* address){return address?((const xnetaddr*)address)->Family:0;}
int64_t xl6NetAddressPortV1(void* address){return address?((const xnetaddr*)address)->Port:0;}
int64_t xl6NetAddressScopeV1(void* address){return address?((const xnetaddr*)address)->Scope:0;}
xstrview xl6NetAddressTextV1(void* raw){return xl6NetAddressFormatRaw(raw,false);}
xstrview xl6NetAddressEndpointTextV1(void* raw){return xl6NetAddressFormatRaw(raw,true);}
xvalue* xl6NetAddressBytesV1(void* raw)
{
    if(!raw){xrtSetErrorKind(XERR_ARGUMENT);return NULL;}
    const xnetaddr* address=raw;
    return xrtValueBytes((xbytesview){address->Address,address->Family==XNET_FAMILY_IPV4?4u:16u});
}
bool xl6NetAddressEqualV1(void* a,void* b){return xrtNetAddrEqual(a,b);}
bool xl6NetAddressSameIPV1(void* a,void* b){return xrtNetAddrSameIP(a,b);}
int64_t xl6NetAddressCompareV1(void* a,void* b){return xrtNetAddrCompare(a,b);}
bool xl6NetAddressIsUnspecifiedV1(void* a){return xrtNetAddrIsUnspecified(a);}
bool xl6NetAddressIsLoopbackV1(void* a){return xrtNetAddrIsLoopback(a);}
bool xl6NetAddressIsMulticastV1(void* a){return xrtNetAddrIsMulticast(a);}
bool xl6NetAddressIsLinkLocalV1(void* a){return xrtNetAddrIsLinkLocal(a);}
bool xl6NetAddressIsPrivateV1(void* a){return xrtNetAddrIsPrivate(a);}
bool xl6NetAddressIsMappedV1(void* a){return xrtNetAddrIsMapped(a);}
void* xl6NetAddressUnmapV1(void* a)
{xnetaddr value;return xrtNetAddrUnmap(a,&value)?xl6NetAddressCopyV1(&value):NULL;}
void* xl6NetAddressWithPortV1(void* raw,int64_t port)
{
    uint16 number;if(!raw){xrtSetErrorKind(XERR_ARGUMENT);return NULL;}
    if(!xl6NetAddressPortValue(port,&number))return NULL;
    xnetaddr value=*(const xnetaddr*)raw;value.Port=number;return xl6NetAddressCopyV1(&value);
}
void* xl6NetAddressWithScopeV1(void* raw,int64_t scope)
{
    if(!raw){xrtSetErrorKind(XERR_ARGUMENT);return NULL;}
    const xnetaddr* source=raw;
    if(scope<0 || (uint64_t)scope>UINT32_MAX){xrtSetErrorKind(XERR_RANGE);return NULL;}
    if(source->Family!=XNET_FAMILY_IPV6 && scope){xrtSetErrorKind(XERR_VALUE);return NULL;}
    xnetaddr value=*source;value.Scope=(uint32)scope;return xl6NetAddressCopyV1(&value);
}
/* Exact immutable POD leaf: no native reference, callbacks, language values,
 * retained input text, scope-name cache, Engine or Resolver is hidden here. */
XL6_DEFINE_NATIVE_LEAF_HANDLE_POLICY(xl6NetAddressHandlePolicyV1Get,xl6NetAddressDestroyV1)
