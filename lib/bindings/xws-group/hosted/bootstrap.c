#include "xws_group_host.h"
#include "xws_host_sha.h"
#include <string.h>

static XL6_HostXrtFunctionV1 resolve(const char* name)
{
#define XWS_GROUP_DEPENDENCY(symbol) if (strcmp(name, #symbol) == 0) return (XL6_HostXrtFunctionV1)symbol;
#include "xws_group_dependency_slots.inc"
#undef XWS_GROUP_DEPENDENCY
    return xl6HostXrtResolveV1(name);
}

int xl6XwsGroupRuntimeBindV1(void)
{
    XwsGroupHostContract contract = XL6_XWS_GROUP_CONTRACT_INIT;
    contract.hashes[0] = XL6_XWS_XRT_SHA256;
    contract.hashes[2] = XL6_XWS_SOURCE_SHA256;
    const char* missing = NULL;
    int result = xl6XwsGroupNativeBindV1(&contract, resolve, &missing);
    if (result) {
        const char* message = "The xws-group provider and resident ABI do not match";
        if (result == XWS_GROUP_HOST_SYMBOL) message = "A required xws-group dependency symbol is unavailable";
        if (result == XWS_GROUP_HOST_RUNTIME) message = "The xws-group provider is bound to a different runtime";
        if (result == XWS_GROUP_HOST_BUSY) message = "The xws-group provider is being bound";
        const xerrordesc error = {.Kind = XERR_STATE, .Domain = "xlang.xws-group", .Code = result,
            .Operation = missing ? missing : "bind", .Message = message};
        xrtSetErrorTake(xrtErrorBuild(&error));
    }
    return result;
}
