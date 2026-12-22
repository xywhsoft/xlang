#include "tunnel_reference.h"

void tunnelBenchHeap(TunnelHeap* result)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *result = (TunnelHeap){heap.AllocCount, heap.ReallocCount};
}

bool tunnelBenchPoll(XL6HttpTunnelEvent* event, int task, int n)
{
    xnetstream* stream = event->tunnel->transport.Tcp;
    if (!stream) return false;
    if (!task) {
        for (int i = 0; i < n; ++i)
            if (xrtNetStreamAvailable(stream) != 0) return false;
    } else if (task >= 2) {
        const unsigned char data[] = "0123456789abcdef";
        for (int i = 0; i < n; ++i)
            if (xrtNetStreamSend(stream, data, sizeof(data) - 1) != XNET_RESULT_OK) return false;
    } else {
        unsigned char byte;
        for (int i = 0; i < n; ++i)
            if (xrtNetStreamRead(stream, &byte, 1) != 0) return false;
    }
    return true;
}
