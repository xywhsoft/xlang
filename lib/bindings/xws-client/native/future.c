#include "xlang_xws_client_future.h"

/* A Future can publish several independent views of one native result.
 * Serialize the short borrowed read with both Take operations. No user
 * callback, allocation or destructor runs while the lock is held. */
static xspinlock resultAccess = XRT_SPIN_INIT;

int xl6XwsClientResultRead(const xwsclientresult* result, XL6XwsResultInfo* output)
{
    if (!xrtSpinLock(&resultAccess)) return -1;
    const xhttpresponse* response = xrtWsClientResultResponse(result);
    *output = (XL6XwsResultInfo){xrtWsClientResultConnection(result) != NULL,
        response ? xrtHttpResponseStatus(response) : 0};
    (void)xrtSpinUnlock(&resultAccess);
    return 0;
}

int xl6XwsResultTakeConnection(xwsclientresult* result, xwsconn** output)
{
    *output = NULL;
    if (!xrtSpinLock(&resultAccess)) return -1;
    *output = xrtWsClientResultTakeConnection(result);
    (void)xrtSpinUnlock(&resultAccess);
    return 0;
}

int xl6XwsResultTakeResponse(xwsclientresult* result, xhttpresponse** output)
{
    *output = NULL;
    if (!xrtSpinLock(&resultAccess)) return -1;
    *output = xrtWsClientResultTakeResponse(result);
    (void)xrtSpinUnlock(&resultAccess);
    return 0;
}

static bool releaseClientFuture(void* value)
{
    xrtFutureDestroy(value);
    return true;
}

static bool releaseClientResult(void* value)
{
    xrtWsClientResultDestroy(value);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XwsClientFuturePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xws-client.future", .watchAlignment = 1, .callAlignment = 1, .Destroy = releaseClientFuture
};

const XL6_ForeignViewDescriptorV1 xl6XwsClientResultPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xws-client.result", .watchAlignment = 1, .callAlignment = 1, .Destroy = releaseClientResult
};
