#include "xl6_crypto_chacha20_internal.h"

/* Raw IETF ChaCha20 is deliberately an advanced primitive, not authenticated
 * encryption. All entry points share the same material and counter contract. */
xvalue* xl6CryptoChaCha20Crypt(xbytesview key,xbytesview nonce,xbytesview data,int64_t counter)
{
    if (key.Size!=32 || nonce.Size!=12) {xrtSetErrorKind(XERR_ARGUMENT);return NULL;}
    if (counter<0 || (uint64_t)counter>UINT32_MAX) {xrtSetErrorKind(XERR_RANGE);return NULL;}
    /* Check before allocating. The last block is allowed; wrapping is not. */
    uint64_t blocks=(uint64_t)(data.Size/64)+(data.Size%64!=0);
    if (blocks>UINT64_C(0x100000000)-(uint64_t)counter) {
        xrtSetErrorKind(XERR_RANGE);return NULL;
    }
    void* output=xrtMalloc(data.Size?data.Size:1);if (!output) return NULL;
    return xl6CryptoTakeSecret(output,data.Size,
        xrtChaCha20(key.Data,nonce.Data,(uint32)counter,data.Data,output,data.Size));
}
