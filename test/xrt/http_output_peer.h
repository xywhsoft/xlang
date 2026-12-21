#ifndef XL_TEST_XHTTP_OUTPUT_H
#define XL_TEST_XHTTP_OUTPUT_H

#include "xlang_xhttp_headers.h"
#include "xlang_xhttp_query_params.h"
#include <stdint.h>

/* The test is synchronous. Record the address only, never retain the owner. */
static uintptr_t recordedAddress;
static size_t recordedLength;

static inline int recordHeaders(const xhttpheaders* headers, char** data, size_t* size)
{
    int status = xl6XhttpHeadersBuild(headers, data, size);
    recordedAddress = status == 0 ? (uintptr_t)*data : 0;
    recordedLength = status == 0 ? *size : 0;
    return status;
}

static inline int recordParams(const xqueryparams* params, char** data, size_t* size)
{
    int status = xl6XhttpQueryParamsBuild(params, data, size);
    recordedAddress = status == 0 ? (uintptr_t)*data : 0;
    recordedLength = status == 0 ? *size : 0;
    return status;
}

static inline bool matchesRecorded(const void* data, size_t size)
{
    bool match = data && recordedAddress == (uintptr_t)data && recordedLength == size;
    recordedAddress = 0;
    recordedLength = 0;
    return match;
}

static inline bool recordedBytes(xbytesview value)
{
    return matchesRecorded(value.Data, value.Size);
}

static inline bool recordedText(xstrview value)
{
    return matchesRecorded(value.Data, value.Size);
}

#endif
