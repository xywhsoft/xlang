#ifndef XL6_CRYPTO_CHACHA20_RAW_H
#define XL6_CRYPTO_CHACHA20_RAW_H
#include "xl6_crypto_secret.h"

/* Inputs are already validated views. The caller owns the independent
 * allocation on success, including the sentinel for an empty result. */
static inline bytes xl6CryptoChaCha20Raw(xbytesview key,xbytesview nonce,xbytesview data,int64_t counter)
{
    if (key.Size!=32 || nonce.Size!=12) {xrtSetErrorKind(XERR_ARGUMENT);return NULL;}
    if (counter<0 || (uint64_t)counter>UINT32_MAX) {xrtSetErrorKind(XERR_RANGE);return NULL;}
    /* Check before allocating. The last block is allowed; wrapping is not. */
    uint64_t blocks=(uint64_t)(data.Size/64)+(data.Size%64!=0);
    if (blocks>UINT64_C(0x100000000)-(uint64_t)counter) {
        xrtSetErrorKind(XERR_RANGE);return NULL;
    }
    void* output=xrtMalloc(data.Size?data.Size:1);if (!output) return NULL;
    if (!xrtChaCha20(key.Data,nonce.Data,(uint32)counter,data.Data,output,data.Size)) {
        xl6CryptoFreeSecret(output,data.Size);
        return NULL;
    }
    return output;
}
#endif
