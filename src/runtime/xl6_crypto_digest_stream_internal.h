#ifndef XL6_CRYPTO_DIGEST_STREAM_INTERNAL_H
#define XL6_CRYPTO_DIGEST_STREAM_INTERNAL_H

#include "xl6_crypto_internal.h"
#include "xl6_text_thread.h"

/* Keep the creator thread as the first member so every entry point can check
 * it before reading its algorithm state. */
#define XL6_DIGEST_STREAM_STATE(Name, Context) \
    typedef struct Name { \
        XL6_TextThreadOwner owner; \
        Context state, initial; \
    } Name

#if !defined(XRT_SINGLE_HEADER) || defined(XRT_FEATURE_CRYPTO_MD5)
XL6_DIGEST_STREAM_STATE(XL6_Md5StreamState, xmd5);
#endif
#if !defined(XRT_SINGLE_HEADER) || defined(XRT_FEATURE_CRYPTO_SHA1)
XL6_DIGEST_STREAM_STATE(XL6_Sha1StreamState, xsha1);
#endif
#if !defined(XRT_SINGLE_HEADER) || defined(XRT_FEATURE_CRYPTO_SHA224)
XL6_DIGEST_STREAM_STATE(XL6_Sha224StreamState, xsha224);
#endif
#if !defined(XRT_SINGLE_HEADER) || defined(XRT_FEATURE_CRYPTO_SHA256)
XL6_DIGEST_STREAM_STATE(XL6_Sha256StreamState, xsha256);
#endif
#if !defined(XRT_SINGLE_HEADER) || defined(XRT_FEATURE_CRYPTO_SHA512)
XL6_DIGEST_STREAM_STATE(XL6_Sha384StreamState, xsha384);
XL6_DIGEST_STREAM_STATE(XL6_Sha512StreamState, xsha512);
#endif
#if !defined(XRT_SINGLE_HEADER) || defined(XRT_FEATURE_CRYPTO_SHA512_256)
XL6_DIGEST_STREAM_STATE(XL6_Sha512_256StreamState, xsha512_256);
#endif
#if !defined(XRT_SINGLE_HEADER) || defined(XRT_FEATURE_CRYPTO_HMAC_SHA256)
XL6_DIGEST_STREAM_STATE(XL6_HmacSha256StreamState, xhmacsha256);
#endif
#if !defined(XRT_SINGLE_HEADER) || defined(XRT_FEATURE_CRYPTO_HMAC_SHA512)
XL6_DIGEST_STREAM_STATE(XL6_HmacSha384StreamState, xhmacsha384);
XL6_DIGEST_STREAM_STATE(XL6_HmacSha512StreamState, xhmacsha512);
#endif

#undef XL6_DIGEST_STREAM_STATE

static inline void* xl6DigestStreamChecked(void* raw)
{
    if (!raw) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return NULL;
    }
    return xl6TextThreadCheck(raw) ? raw : NULL;
}

#endif
