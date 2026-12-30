#ifndef XL6_XMAIL_REFERENCE_H
#define XL6_XMAIL_REFERENCE_H

#include "xlang_xmail.h"

typedef struct MailHeap {
    uint64 Allocations;
    uint64 Reallocations;
} MailHeap;

typedef struct MailSample {
    double Elapsed;
    uint64 Allocations;
    uint64 Reallocations;
} MailSample;

void xmailBenchHeap(MailHeap* output);
size_t xmailBenchEncodedSize(const void* data, size_t size, size_t lineSize);
size_t xmailBenchDecodedSize(xstrview text);
bool xmailBenchInspect(xbytesview source);
bool xmailBenchLookup(xbytesview source, xstrview name);
bool xmailBenchValueInto(void* buffer, size_t capacity, xbytesview source, xstrview name, int count);
bool xmailBenchReuse(xbytesview source, xstrview name, int count);
bool xmailBenchOwned(xbytesview source, xstrview name, int count);
bool xmailBenchPartInto(void* buffer, size_t capacity, xbytesview source, xbytesview boundary, int count);
bool xmailBenchPartInfo(xbytesview source, xbytesview boundary);
bool xmailBenchMultipartInfo(xbytesview source, xbytesview boundary);
bool xmailBenchMultipart(xbytesview source, xbytesview boundary);
int xmailRangeReference(xbytesview wire, size_t count, bool copy, MailSample* sample);
int xmailBufferReference(size_t count, bool query, MailSample* sample);

int xmailNetworkReference(size_t count, bool validate, MailSample* sample);

#endif
