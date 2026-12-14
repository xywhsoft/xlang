#include "reference.h"

void xredisBenchHeap(RedisHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (RedisHeap){heap.AllocCount, heap.ReallocCount};
}

double xredisBenchRun(void* buffer, size_t capacity, bool write, size_t count)
{
    const xbytesview args[] = {
        {(const uint8*)"SET", 3}, {(const uint8*)"k", 1}, {(const uint8*)"A\0\r\nB", 5}
    };
    size_t bytes = 0;
    double start = xrtTimer();
    if (write) {
        for (size_t i = 0; i < count; ++i)
            if (!xredisCommandWrite(buffer, capacity, args, 3, &bytes) || bytes != 31) return -1;
    } else {
        for (size_t i = 0; i < count; ++i)
            if (!xredisCommandSize(args, 3, &bytes) || bytes != 31) return -1;
    }
    return xrtTimer() - start;
}
