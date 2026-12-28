#include "handshake_reference.h"

void xwsHandshakeHeap(XL6HandshakeHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (XL6HandshakeHeap){heap.AllocCount, heap.ReallocCount};
}

bool xwsHandshakeCheck(const xhttpresponse* response, xbytesview key, const XL6XwsClientConfig* config,
    xstrview protocols, int count)
{
    const xstrview nonce = {(const char*)key.Data, key.Size};
    for (int i = 0; i < count; ++i) {
        xwsclientconfig native = xl6XwsClientOptions(config, protocols);
        xwsclienthandshake handshake;
        if (!xrtWsClientCheck(response, nonce, &native, &handshake) ||
            !xrtStrEqual(handshake.Protocol, XRT_STR_LITERAL("demo.v2"))) return false;
    }
    return true;
}
