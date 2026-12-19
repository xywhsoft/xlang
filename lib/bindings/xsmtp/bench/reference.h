#ifndef XL6_XSMTP_REFERENCE_H
#define XL6_XSMTP_REFERENCE_H

#include "xlang_xsmtp.h"

typedef struct SmtpSample {
    double Elapsed;
    uint64 Allocations;
    uint64 Reallocations;
} SmtpSample;

void xsmtpSampleHeap(SmtpSample* sample);
int xsmtpReference(size_t count, int scenario, SmtpSample* sample);
int xsmtpBufferReference(size_t count, bool query, SmtpSample* sample);

int xsmtpSessionReference(size_t count, uint16 port, SmtpSample* sample);
int xsmtpSettingsReference(size_t count, bool validate, SmtpSample* sample);

#endif
