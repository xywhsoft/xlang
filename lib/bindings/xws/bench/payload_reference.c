#include "payload_reference.h"

void xwsPayloadHeap(XwsPayloadHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (XwsPayloadHeap){heap.AllocCount, heap.ReallocCount};
}

int xwsPayloadSample(xwsconn* conn, xbytesview data, int64 count, XwsPayloadSample* output)
{
    if (data.Size < 2 || count <= 0) return -1;
    xnetbytes* source = xrtNetBytesCopy(data.Data, data.Size);
    if (!source) return -1;
    XwsPayloadHeap before, after;
    xwsPayloadHeap(&before);
    const double start = xrtTimer();
    for (int64 i = 0; i < count; ++i) {
        xbytesview view = xrtNetBytesView(source);
        view.Data++;
        view.Size -= 2;
        if (xrtWsConnBinary(conn, view) != XNET_RESULT_OK) {
            xrtNetBytesDestroy(source);
            return -1;
        }
    }
    const double elapsed = xrtTimer() - start;
    xwsPayloadHeap(&after);
    xrtNetBytesDestroy(source);
    *output = (XwsPayloadSample){elapsed, after.Allocations - before.Allocations,
                               after.Reallocations - before.Reallocations};
    return 0;
}

bool xwsCloseBatch(const xwsconn* conn, int64 count)
{
    for (int64 i = 0; i < count; ++i) {
        xwsconnclose info;
        if (!xrtWsConnCloseInfo(conn, &info) || !(info.Flags & XWS_CONN_CLOSE_CLEAN) ||
                info.Transport != XNET_RESULT_OK || info.RemoteCode != XWS_CLOSE_NORMAL)
            return false;
    }
    return true;
}
