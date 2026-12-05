#ifndef XLANG_XHTTP_CACHE_STORE_RACE_H
#define XLANG_XHTTP_CACHE_STORE_RACE_H

#include "xlang_xhttp_cache_store.h"

bool xhttpPolicyTestReplaceRace(xhttpcache* cache, const xhttpcacherecord* expected,
    xhttpcacherecord* first, xhttpcacherecord* second);

#endif
