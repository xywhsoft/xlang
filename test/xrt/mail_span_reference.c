#include "mail_span_cost.h"
#include <string.h>

void xmailBenchHeap(MailHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (MailHeap){heap.AllocCount, heap.ReallocCount};
}

bool xmailProbePlain(const void* p, size_t n, xbytesview source, xbytesview boundary)
{
    return p && n == 4 && source.Data && source.Size >= 51 && boundary.Size == 1;
}

bool xmailProbeView(xbytesview value, xbytesview source, xbytesview boundary)
{
    return xmailProbePlain(value.Data, value.Size, source, boundary);
}

bool xmailProbeWrite(void* p, size_t n, xbytesview source, xbytesview boundary)
{
    if (!xmailProbePlain(p, n, source, boundary)) return false;
    /* The fixture puts the second body at byte 48 with one spare output byte. */
    memmove(p, (const char*)source.Data + 48, 3);
    return true;
}
