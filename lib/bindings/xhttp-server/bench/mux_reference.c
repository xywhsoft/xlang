#include "mux_reference.h"

void muxBenchHeap(MuxHeap* result)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *result = (MuxHeap){snapshot.AllocCount, snapshot.ReallocCount};
}

bool muxBenchRead(xhttpservermux* sites, int task, int count)
{
    if (task == 0) {
        for (int i = 0; i < count; ++i) {
            xhttpservermuxstats stats;
            if (!xrtHttpServerMuxStats(sites, &stats) || stats.Hosts != 1 || stats.HasDefault) return false;
        }
        return true;
    }
    if (task == 3) {
        for (int i = 0; i < count; ++i) {
            xhttpservermux* copy = xrtHttpServerMuxRef(sites);
            if (!copy) return false;
            xrtHttpServerMuxDestroy(copy);
        }
        return true;
    }
    for (int i = 0; i < count; ++i) {
        xhttpserverrouter* router = NULL;
        xhttpservermuxstatus result = xrtHttpServerMuxMatch(sites, XRT_STR_LITERAL("API.example"), &router);
        bool ok = result == XHTTP_SERVER_MUX_HOST && router;
        if (ok && task == 2) ok = xrtHttpServerRouterCount(router) == 0;
        xrtHttpServerRouterDestroy(router);
        if (!ok) return false;
    }
    return true;
}
