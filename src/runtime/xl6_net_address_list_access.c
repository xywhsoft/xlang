#include "xl6_text_value.h"
#include "src/api/xl_foreign_error.h"
#include "xl6_net_address_list_raw.h"

void* xl6NetAddressListAtV1(const void* raw,int64_t index)
{const xnetaddr* value=xl6NetAddressListAtRaw(raw,index);return value?xl6NetAddressCopyV1(value):NULL;}

xstrview xl6NetAddressListTextV1(const void* raw,int64_t index)
{const xnetaddr* value=xl6NetAddressListAtRaw(raw,index);return value?xl6NetAddressTextV1((void*)value):(xstrview){0};}
