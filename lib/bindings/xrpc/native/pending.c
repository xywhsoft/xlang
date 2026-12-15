#include "xlang_xrpc_pending.h"

_Static_assert(sizeof(uintptr_t) == sizeof(size_t), "RPC user word");

struct XL6RpcResolutions {
    size_t Capacity, Count;
    xrpcpendingresolution Items[];
};

static bool dropPending(void* raw)
{
    xrpcPendingDestroy(raw);
    return true;
}

static bool dropResolutions(void* raw)
{
    xl6RpcResolutionsFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RpcPendingPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrpc.pending",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropPending
};

const XL6_ForeignViewDescriptorV1 xl6RpcResolutionsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrpc.resolutions",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropResolutions
};

int xl6RpcResolutionsAllocate(size_t capacity, XL6RpcResolutions** output)
{
    *output = NULL;
    if (capacity > (SIZE_MAX - sizeof(XL6RpcResolutions)) / sizeof(xrpcpendingresolution)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6RpcResolutions* items = xrtMalloc(sizeof(*items) + capacity * sizeof(*items->Items));
    if (!items) return -1;
    items->Capacity = capacity;
    items->Count = 0;
    *output = items;
    return 0;
}

void xl6RpcResolutionsFree(XL6RpcResolutions* items)
{
    xrtFree(items);
}

size_t xl6RpcResolutionsCount(XL6RpcResolutions* items)
{
    return items->Count;
}

int xl6RpcResolutionsGet(XL6RpcResolutions* items, size_t index, XL6RpcPendingResolution* output)
{
    if (index >= items->Count) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    const xrpcpendingresolution* r = &items->Items[index];
    *output = (XL6RpcPendingResolution){r->Status, xl6RpcCallValue(&r->Call)};
    return 1;
}

bool xl6RpcPendingTakeBatch(xrpcpending* table, const xstrview* ids, size_t count, XL6RpcResolutions* output)
{
    /* Never expose partially written scratch or allocate after a removal. */
    output->Count = 0;
    if (count > output->Capacity) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    if (!xrpcPendingTakeBatch(table, ids, count, output->Items)) return false;
    output->Count = count;
    return true;
}
