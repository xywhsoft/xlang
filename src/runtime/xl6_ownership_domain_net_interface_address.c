#include "include/xrt_decl.h"
#include "include/xruntime_decl.h"
#include "include/xl_clock.h"
#include "xl6_ownership_domain_impl.h"
#include "xl6_native_handle.h"
#include "xl6_text_value.h"
#include "src/api/xl_foreign_error.h"
XL6_DEFINE_NATIVE_LEAF_HANDLE_POLICY(xl6NetInterfaceAddressHandlePolicyV1Get,xl6NetInterfaceAddressDestroyV1)
XL6_OWNERSHIP_DOMAIN_POLICY(NetInterfaceAddress,Handle,xl6NetInterfaceAddressHandlePolicyV1Get)
