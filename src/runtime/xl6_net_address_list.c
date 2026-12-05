#include "xl6_text_value.h"
#include "src/api/xl_foreign_error.h"
#include "xl6_net_address_list_raw.h"
void xl6NetAddressListDestroyV1(void* raw){xrtNetAddrListDestroy(raw);}
int64_t xl6NetAddressListCountV1(const void* raw){return (int64_t)xrtNetAddrListCount(raw);}
int64_t xl6NetAddressListFamilyV1(const void* raw,int64_t index)
{const xnetaddr* value=xl6NetAddressListAtRaw(raw,index);return value?value->Family:0;}
int64_t xl6NetAddressListPortV1(const void* raw,int64_t index)
{const xnetaddr* value=xl6NetAddressListAtRaw(raw,index);return value?value->Port:0;}
void* xl6NetAddressListCloneV1(void* raw){return xrtNetAddrListRef(raw);}
void* xl6NetAddressListWithPortV1(const void* raw,int64_t port)
{
    if(port<0||port>UINT16_MAX){xrtSetErrorKind(XERR_RANGE);return NULL;}
    return xrtNetAddrListWithPort((xnetaddrlist*)raw,(uint16)port);
}
