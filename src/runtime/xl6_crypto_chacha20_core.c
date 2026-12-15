#include "xl6_crypto_chacha20_internal.h"
#include "xl6_crypto_chacha20_raw.h"

/* Raw IETF ChaCha20 is deliberately an advanced primitive, not authenticated
 * encryption. All entry points share the same material and counter contract. */
xvalue* xl6CryptoChaCha20Crypt(xbytesview key,xbytesview nonce,xbytesview data,int64_t counter)
{
    bytes output=xl6CryptoChaCha20Raw(key,nonce,data,counter);
    return output ? xl6CryptoTakeSecret(output,data.Size,true) : NULL;
}
