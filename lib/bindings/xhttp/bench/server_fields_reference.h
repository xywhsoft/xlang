#ifndef XLANG_XHTTP_SERVER_FIELDS_REFERENCE_H
#define XLANG_XHTTP_SERVER_FIELDS_REFERENCE_H

#include "xlang_xhttp_server.h"

typedef struct XhttpServerFieldsMeasurement {
    double Seconds;
    uint64 Allocations;
    uint64 Reallocations;
    uint64 Checksum;
} XhttpServerFieldsMeasurement;

int xhttpBenchServerQuery(const xhttpserverrequest* request, uint64 iterations, XhttpServerFieldsMeasurement* result);
int xhttpBenchServerForm(const xhttpserverrequest* request, uint64 iterations, XhttpServerFieldsMeasurement* result);
int xhttpBenchServerFormOffset(const xhttpserverrequest* request, void* offset, size_t capacity,
    uint64 iterations, XhttpServerFieldsMeasurement* result);
int xhttpBenchServerCookie(const xhttpserverrequest* request, uint64 iterations, XhttpServerFieldsMeasurement* result);
int xhttpBenchServerCookieBatch(const xhttpserverrequest* request, uint64 iterations, XhttpServerFieldsMeasurement* result);
int xhttpBenchServerContentType(const xhttpserverrequest* request, uint64 iterations, XhttpServerFieldsMeasurement* result);

#endif
