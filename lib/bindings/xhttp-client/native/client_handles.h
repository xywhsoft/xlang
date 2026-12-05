#ifndef XLANG_HTTP_CLIENT_HANDLES_H
#define XLANG_HTTP_CLIENT_HANDLES_H

#include <__xl_runtime/xl6_native_handle.h>

static inline bool xl6XhttpBorrowOptional(xvalue* object, const XL6_NativeHandlePolicyV1* policy,
    XL6_NativeHandleAccessV1* access)
{
    if (!object || xrtValueType(object) == XVALUE_NULL) return true;
    xvalue* handle = xrtValueObjectGet(object, XRT_STR_LITERAL("handle"));
    return xl6NativeHandleAccessBeginV1(handle, policy, XL6_NATIVE_HANDLE_ACCESS_CALL_V1, access);
}

static inline bool xl6XhttpReleaseOptional(XL6_NativeHandleAccessV1* access)
{
    return !access->self || xl6NativeHandleAccessEndV1(access);
}

#endif
