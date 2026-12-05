#ifndef XLANG_XHTTP_VALIDATORS_REFERENCE_H
#define XLANG_XHTTP_VALIDATORS_REFERENCE_H

#include "headers_reference.h"
#include "xlang_xhttp_validators.h"

int xhttpBenchTagParse(xbytesview wire, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchTagBuild(xbytesview opaque, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchTagList(xbytesview wire, xbytesview opaque, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchPrecondition(const xhttpheaders* headers, xbytesview opaque, uint64 iterations,
    XhttpHeadersBenchResult* result);
int xhttpBenchIfRange(xbytesview wire, xbytesview opaque, uint64 iterations, XhttpHeadersBenchResult* result);

#endif
