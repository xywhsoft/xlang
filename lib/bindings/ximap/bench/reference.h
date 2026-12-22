#ifndef XL6_XIMAP_REFERENCE_H
#define XL6_XIMAP_REFERENCE_H

#include "xlang_ximap.h"

typedef struct ImapSample {
    double Elapsed;
    uint64 Allocations;
    uint64 Reallocations;
} ImapSample;

void ximapSampleHeap(ImapSample* sample);
int ximapReference(size_t count, int scenario, ImapSample* sample);
int ximapBufferReference(size_t count, bool query, ImapSample* sample);

struct XL6ImapSession;
int ximapLastReference(struct XL6ImapSession* session, size_t count, ImapSample* sample);
int ximapSessionReference(size_t count, uint16 port, ImapSample* sample);
int ximapSettingsReference(size_t count, bool validate, ImapSample* sample);

#endif
