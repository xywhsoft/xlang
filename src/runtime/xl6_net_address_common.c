#include "xl6_text_value.h"
#include "xl6_net_address_raw.h"

void* xl6NetAddressCopyV1(const xnetaddr* address)
{
    if (!xl6NetAddressValidFamily(address)) return NULL;
    xnetaddr* result = xrtMalloc(sizeof(*result));
    if (result) *result = *address;
    return result;
}

xstrview xl6NetAddressTextV1(void* raw)
{
    return xl6NetAddressFormatRaw(raw, false);
}
