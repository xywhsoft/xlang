#ifndef XL6_XTP_REFERENCE_H
#define XL6_XTP_REFERENCE_H

#include "xlang_xtp.h"
#include "xlang_xrudp_session.h"

typedef struct XtpSample {
    double Elapsed;
    uint64 Allocations;
    uint64 Reallocations;
} XtpSample;

void xtpSampleHeap(XtpSample* sample);
int xtpReference(size_t count, int scenario, XtpSample* sample);
int xtpReferenceTcp(xvalue* transport, size_t count, bool reject, XtpSample* sample);
int xtpReferenceTls(xvalue* transport, size_t count, bool reject, bool dispatch, XtpSample* sample);
int xtpReferenceRudp(const XL6RudpSession* transport, size_t count, XtpSample* sample);
int xtpReferenceWs(xwsconn* connection, xbytesview data, size_t count, XtpSample* sample);

#endif
