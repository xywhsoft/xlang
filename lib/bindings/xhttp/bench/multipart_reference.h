#ifndef XLANG_XHTTP_MULTIPART_REFERENCE_H
#define XLANG_XHTTP_MULTIPART_REFERENCE_H

#include "xlang_xhttp_form_data.h"

typedef struct XhttpMultipartMeasurement {
    double Seconds;
    uint64 Allocations;
    uint64 Reallocations;
    uint64 Checksum;
} XhttpMultipartMeasurement;

int xhttpBenchFormParse(xbytesview input, const xmultipartboundary* boundary, uint64 iterations,
    XhttpMultipartMeasurement* output);
int xhttpBenchMultipartBatch(const xvalue* input, const xmultipartboundary* boundary, uint64 iterations,
    XhttpMultipartMeasurement* output);
int xhttpBenchFormBody(const xformdata* form, const xmultipartboundary* boundary, uint64 iterations,
    XhttpMultipartMeasurement* output);
int xhttpBenchMultipartField(const xmultipartboundary* boundary, void* buffer, size_t capacity,
    uint64 iterations, XhttpMultipartMeasurement* output);

#endif
