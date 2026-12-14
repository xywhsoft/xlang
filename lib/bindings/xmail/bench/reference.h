#ifndef XL6_XMAIL_REFERENCE_H
#define XL6_XMAIL_REFERENCE_H

#include "xlang_xmail.h"

typedef struct MailHeap {
    uint64 Allocations;
    uint64 Reallocations;
} MailHeap;

void xmailBenchHeap(MailHeap* output);
size_t xmailBenchEncodedSize(const void* data, size_t size, size_t lineSize);
size_t xmailBenchDecodedSize(xstrview text);
bool xmailBenchInspect(xbytesview source);
bool xmailBenchLookup(xbytesview source, xstrview name);
bool xmailBenchReuse(xbytesview source, xstrview name, int count);
bool xmailBenchOwned(xbytesview source, xstrview name, int count);
bool xmailBenchMultipart(xbytesview source, xbytesview boundary);

#endif
