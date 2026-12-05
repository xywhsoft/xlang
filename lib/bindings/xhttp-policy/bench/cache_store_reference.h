#ifndef XLANG_XHTTP_POLICY_CACHE_STORE_REFERENCE_H
#define XLANG_XHTTP_POLICY_CACHE_STORE_REFERENCE_H

#include "transfer_reference.h"
#include "xlang_xhttp_cache_store.h"

int xhttpPolicyBenchRecordCreate(xbytesview uri, xbytesview body, uint64 iterations, XhttpPolicyBenchSample* result);
int xhttpPolicyBenchRecordMatch(const xhttpcacherecord* record, xbytesview uri, const xhttpheaders* request,
    uint64 iterations, XhttpPolicyBenchSample* result);
int xhttpPolicyBenchRecordPart(const xhttpcacherecord* record, uint64 iterations, XhttpPolicyBenchSample* result);
int xhttpPolicyBenchCacheHit(xhttpcache* cache, xbytesview uri, const xhttpheaders* request,
    uint64 iterations, XhttpPolicyBenchSample* result);
int xhttpPolicyBenchCacheReplace(xhttpcache* cache, xhttpcacherecord* first, xhttpcacherecord* second,
    uint64 iterations, XhttpPolicyBenchSample* result);

#endif
