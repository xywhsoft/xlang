#include "xlang_xws_group.h"
#include <__xl_runtime/xl6_native_handle.h>

static bool destroyGroup(void* raw)
{
    xrtWsGroupDestroy(raw);
    return true;
}

static bool destroySnapshot(void* raw)
{
    xrtWsGroupSnapshotDestroy(raw);
    return true;
}

static bool destroyOperation(void* raw)
{
    xrtWsGroupOpDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XwsGroupPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xws-group.group", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyGroup
};

const XL6_ForeignViewDescriptorV1 xl6XwsGroupSnapshotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xws-group.snapshot", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroySnapshot
};

const XL6_ForeignViewDescriptorV1 xl6XwsGroupOperationPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xws-group.operation", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyOperation
};

bool xl6XwsGroupInspectResult(const xwsgroupop* operation, size_t index, XL6XwsGroupInspect inspect, ptr context)
{
    xwsgroupopresult result;
    if (!xrtWsGroupOpResult(operation, index, &result)) return false;
    inspect(context, &result);
    return true;
}

bool xl6XwsGroupWithMember(const xwsgroupsnapshot* snapshot, size_t index, XL6XwsGroupInspectMember inspect, ptr context)
{
    xwsconn* member = xrtWsGroupSnapshotGet(snapshot, index);
    if (!member) return false;
    inspect(context, member);
    return true;
}

int xl6XwsGroupWaitForCancel(xwsgroupop* operation, int64 timeout, xvalue* token)
{
    XL6_NativeHandleAccessV1 access = {0};
    xvalue* handle = xrtValueObjectGet(token, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6CancellationTokenHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return XWAIT_ERROR;
    xwaitresult result = xrtWsGroupOpWaitForCancel(operation, timeout, access.raw);
    xerror* primary = xrtTakeError();
    bool ended = xl6NativeHandleAccessEndV1(&access);
    if (primary) xrtSetErrorTake(primary);
    return ended ? result : XWAIT_ERROR;
}
