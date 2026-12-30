#ifndef XL6_MAIL_SPAN_COST_H
#define XL6_MAIL_SPAN_COST_H

#include "xlang_xmail.h"

typedef struct MailHeap {
    uint64 Allocations;
    uint64 Reallocations;
} MailHeap;

void xmailBenchHeap(MailHeap* output);
bool xmailProbePlain(const void* p, size_t n, xbytesview source, xbytesview boundary);
bool xmailProbeView(xbytesview value, xbytesview source, xbytesview boundary);
bool xmailProbeWrite(void* p, size_t n, xbytesview source, xbytesview boundary);

#endif
