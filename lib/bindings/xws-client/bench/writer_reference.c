#include "writer_reference.h"

void xwsBenchHeap(XwsWriterBenchHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (XwsWriterBenchHeap){heap.AllocCount, heap.ReallocCount};
}

bool xwsBenchWriteBatch(xwsconn* connection, int repetitions)
{
    static const uint8 first[] = "first part";
    static const uint8 last[] = "last part";
    for (int index = 0; index < repetitions; ++index) {
        xwswriter* writer = xrtWsConnBegin(connection, XWS_OPCODE_BINARY);
        if (!writer) return false;
        bool sent = xrtWsWriterWrite(writer, (xbytesview){first, sizeof(first) - 1}) == XNET_RESULT_OK &&
            xrtWsWriterFinish(writer, (xbytesview){last, sizeof(last) - 1}) == XNET_RESULT_OK;
        xrtWsWriterDestroy(writer);
        if (!sent) return false;
    }
    return true;
}
