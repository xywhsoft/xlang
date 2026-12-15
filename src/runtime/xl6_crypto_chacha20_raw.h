#ifndef XL6_CRYPTO_CHACHA20_RAW_H
#define XL6_CRYPTO_CHACHA20_RAW_H
#include "xl6_crypto_secret.h"

/* Raw IETF ChaCha20 is an advanced primitive, not authenticated encryption.
 * Both entry points consume checked views. Only the resident runtime boxes
 * the independent allocation, including the sentinel for an empty result. */
#ifdef XL6_CHACHA20_MANAGED_RESULT
xvalue* xl6CryptoChaCha20Crypt(xbytesview key,xbytesview nonce,xbytesview data,int64_t counter)
#else
static inline bytes xl6CryptoChaCha20Raw(xbytesview key,xbytesview nonce,xbytesview data,int64_t counter)
#endif
{
    if (key.Size!=32 || nonce.Size!=12) {xrtSetErrorKind(XERR_ARGUMENT);return NULL;}
    if (counter<0 || (uint64_t)counter>UINT32_MAX) {xrtSetErrorKind(XERR_RANGE);return NULL;}
    /* Check before allocating. The last block is allowed; wrapping is not. */
    uint64_t blocks=(uint64_t)(data.Size/64)+(data.Size%64!=0);
    if (blocks>UINT64_C(0x100000000)-(uint64_t)counter) {
        xrtSetErrorKind(XERR_RANGE);return NULL;
    }
    void* output=xrtMalloc(data.Size?data.Size:1);if (!output) return NULL;
    bool ok=xrtChaCha20(key.Data,nonce.Data,(uint32)counter,data.Data,output,data.Size);
#ifdef XL6_CHACHA20_MANAGED_RESULT
    return xl6CryptoTakeSecret(output,data.Size,ok);
#else
    if (!ok || xrtGetError()) {
        xl6CryptoFreeSecret(output,data.Size);
        return NULL;
    }
    return output;
#endif
}
#endif
