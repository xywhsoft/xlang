#include "reference.h"

void xmailBenchHeap(MailHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (MailHeap){heap.AllocCount, heap.ReallocCount};
}

size_t xmailBenchEncodedSize(const void* data, size_t size, size_t lineSize)
{
    size_t count = 0;
    str result = xrtMailBase64(data, size, lineSize, &count);
    if (!result) return 0;
    xrtFree(result);
    return count;
}

size_t xmailBenchDecodedSize(xstrview text)
{
    size_t count = 0;
    bytes result = xrtMailBase64Decode(text, &count);
    if (!result) return 0;
    xrtFree(result);
    return count;
}
