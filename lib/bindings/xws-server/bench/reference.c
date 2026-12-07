#include "reference.h"

void xwsServerBenchHeap(UpgradeBenchHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (UpgradeBenchHeap){heap.AllocCount, heap.ReallocCount};
}

static void complete(xhttpconn* source, xnetresult result, xwsconn* connection, const xerror* error, ptr data)
{
    (void)source;
    (void)data;
    if (!connection) return;
    if (result != XNET_RESULT_OK || error || xrtWsConnText(connection, XRT_STR_LITERAL("ready")) != XNET_RESULT_OK) {
        (void)xrtWsConnAbort(connection);
    }
    xrtWsConnDestroy(connection);
}

int xwsServerBenchUpgrade(xhttpconn* connection, const XL6XwsServerConfig* config, xstrview protocols)
{
    xwsserverconfig native = xl6XwsServerNativeConfig(config, protocols);
    xnetresult result = xrtWsUpgrade(connection, &native, NULL, NULL, complete, NULL);
    if (result == XNET_RESULT_OK) xrtErrorFree(xrtTakeError());
    return result;
}
