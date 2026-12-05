#include "include/xrt_decl.h"
#include "include/xruntime_decl.h"
#include "include/xl_clock.h"
#include "xl6_ownership_domain_impl.h"
#include "xl6_native_handle.h"
#include "xl6_text_value.h"
#include "src/api/xl_foreign_error.h"
xvalue* xl6NetInterfaceHardwareV1(void* raw)
{if(!raw){xrtSetErrorKind(XERR_ARGUMENT);return NULL;}return xrtValueBytes(((const xnetinterface*)raw)->HardwareAddress);}
XL6_DEFINE_NATIVE_LEAF_HANDLE_POLICY(xl6NetInterfaceHandlePolicyV1Get,xl6NetInterfaceDestroyV1)
XL6_OWNERSHIP_DOMAIN_POLICY(NetInterface,Handle,xl6NetInterfaceHandlePolicyV1Get)
