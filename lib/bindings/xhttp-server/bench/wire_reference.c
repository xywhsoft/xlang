#include "wire_reference.h"

void wireBenchHeap(WireHeap* result)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *result = (WireHeap){heap.AllocCount, heap.ReallocCount};
}

/* Static bytes stay valid through asynchronous send completion. */
static void releaseStatic(ptr context, cbytes data, size_t size)
{
    (void)context;
    (void)data;
    (void)size;
}

#define WIRE_HEAD "HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: 5\r\n\r\n"

int wireSend(xhttpconn* connection, bool split)
{
    if (!split) {
        static const uint8 wire[] = "?" WIRE_HEAD "hello!";
        xnetref range = {wire + 1, sizeof(wire) - 3, releaseStatic, NULL};
        return xrtHttpConnRespondRawRef(connection, &range, 0);
    }
    static const uint8 head[] = WIRE_HEAD;
    static const uint8 data[] = "?hello!";
    xnetref refs[] = {
        {head, sizeof(head) - 1, releaseStatic, NULL},
        {data + 1, 5, releaseStatic, NULL}
    };
    return xrtHttpConnRespondRawRefs(connection, refs, 2, 0);
}

/* Copy a complete response out of a larger immutable block. */
int wireCopy(xhttpconn* connection)
{
    static const uint8 wire[] = "?" WIRE_HEAD "hello!";
    return xrtHttpConnRespondRaw(connection, (xbytesview){wire + 1, sizeof(wire) - 3}, 0);
}
