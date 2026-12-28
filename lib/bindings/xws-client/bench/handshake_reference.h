#ifndef XLANG_XWS_HANDSHAKE_BENCH_H
#define XLANG_XWS_HANDSHAKE_BENCH_H

#include "xlang_xws_client_future.h"

typedef struct XL6HandshakeHeap { uint64 Allocations, Reallocations; } XL6HandshakeHeap;

void xwsHandshakeHeap(XL6HandshakeHeap*);
bool xwsHandshakeCheck(const xhttpresponse*, xbytesview, const XL6XwsClientConfig*, xstrview, int);

#endif
