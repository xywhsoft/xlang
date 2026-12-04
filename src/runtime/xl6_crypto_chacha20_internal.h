#ifndef XL6_CRYPTO_CHACHA20_INTERNAL_H
#define XL6_CRYPTO_CHACHA20_INTERNAL_H

#include "xl6_crypto_internal.h"

#if !defined(_WIN32) && (defined(__GNUC__) || defined(__clang__))
__attribute__((visibility("hidden")))
#endif
xvalue* xl6CryptoChaCha20Crypt(xbytesview key,xbytesview nonce,xbytesview data,int64_t counter);

#endif
