#ifndef XLANG_XRUDP_CIPHER_H
#define XLANG_XRUDP_CIPHER_H

#include "xlang_xrudp.h"
#include <__xl_runtime/xl6_foreign_view.h>

/* XRT transfers the native protector to a Session only on success. A
 * shared slot lets every Cipher alias see that move without duplicating
 * keys. The slot itself remains owned until the last alias or close. */
typedef struct XL6RudpCipher { xrudpcipher* Native; } XL6RudpCipher;
extern const XL6_ForeignViewDescriptorV1 xl6RudpCipherPolicy;
void xl6RudpCipherDrop(XL6RudpCipher*);

static inline bool xl6RudpCipherLive(const XL6RudpCipher* cipher)
{
    if (cipher->Native) return true;
    xrtSetErrorKind(XERR_STATE);
    return false;
}

static inline unsigned int xl6RudpCipherUpdateKey(XL6RudpCipher* cipher)
{
    if (!xl6RudpCipherLive(cipher)) return XRUDP_ARGUMENT;
    return xrtRudpCipherUpdateKey(cipher->Native);
}

static inline void xl6RudpCipherRetirePrevious(XL6RudpCipher* cipher)
{
    if (xl6RudpCipherLive(cipher)) xrtRudpCipherRetirePrevious(cipher->Native);
}

/* Key material stays in the caller's pinned storage. The native constructor
 * copies both directions once and clears its own copy on destruction. */
static inline int xl6RudpCipherCreate(const void* send, size_t sendSize,
                                     const void* receive, size_t receiveSize,
                                     const unsigned char* local, const unsigned char* peer,
                                     uint64 limit, XL6RudpCipher* output)
{
    output->Native = NULL;
    if (sendSize != XRUDP_KEY_SIZE || receiveSize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT;
    return xrtRudpCipherCreate(send, receive, local, peer, limit, &output->Native);
}

static inline int xl6RudpCipherState(const XL6RudpCipher* cipher, xrudpcipherstate* state)
{
    if (!xl6RudpCipherLive(cipher)) return XRUDP_ARGUMENT;
    return xrtRudpCipherState(cipher->Native, state);
}

static inline int xl6RudpCipherSeal(XL6RudpCipher* cipher, const void* input, size_t size,
                                     void* output, size_t capacity, size_t* written)
{
    if (!xl6RudpCipherLive(cipher)) return XRUDP_ARGUMENT;
    return xrtRudpCipherSeal(cipher->Native, input, size, output, capacity, written);
}

/* One buffer admission covers both ranges when input and output overlap. */
static inline int xl6RudpCipherSealInPlace(XL6RudpCipher* cipher, void* output, size_t capacity,
                                            size_t offset, size_t size, size_t* written)
{
    if (!xl6RudpCipherLive(cipher)) return XRUDP_ARGUMENT;
    if (!output || offset > capacity || size > capacity - offset) {
        *written = 0;
        return XRUDP_ARGUMENT;
    }
    return xrtRudpCipherSeal(cipher->Native, (const unsigned char*)output + offset, size, output, capacity, written);
}

static inline int xl6RudpCipherOpen(XL6RudpCipher* cipher, const void* input, size_t size,
                                     void* output, size_t capacity, size_t* written)
{
    if (!xl6RudpCipherLive(cipher)) return XRUDP_ARGUMENT;
    return xrtRudpCipherOpen(cipher->Native, input, size, output, capacity, written);
}

/* One buffer admission covers both ranges when input and output overlap. */
static inline int xl6RudpCipherOpenInPlace(XL6RudpCipher* cipher, void* output, size_t capacity,
                                            size_t offset, size_t size, size_t* written)
{
    if (!xl6RudpCipherLive(cipher)) return XRUDP_ARGUMENT;
    if (!output || offset > capacity || size > capacity - offset) {
        *written = 0;
        return XRUDP_ARGUMENT;
    }
    return xrtRudpCipherOpen(cipher->Native, (const unsigned char*)output + offset, size, output, capacity, written);
}

static inline int xl6RudpCipherInspect(const XL6RudpCipher* cipher, const void* input, size_t size,
                                     void* output, size_t capacity, size_t* written)
{
    if (!xl6RudpCipherLive(cipher)) return XRUDP_ARGUMENT;
    return xrtRudpCipherInspect(cipher->Native, input, size, output, capacity, written);
}

/* One buffer admission covers both ranges when input and output overlap. */
static inline int xl6RudpCipherInspectInPlace(const XL6RudpCipher* cipher, void* output, size_t capacity,
                                            size_t offset, size_t size, size_t* written)
{
    if (!xl6RudpCipherLive(cipher)) return XRUDP_ARGUMENT;
    if (!output || offset > capacity || size > capacity - offset) {
        *written = 0;
        return XRUDP_ARGUMENT;
    }
    return xrtRudpCipherInspect(cipher->Native, (const unsigned char*)output + offset, size, output, capacity, written);
}

static inline unsigned int xl6RudpCookieCreate(const void* key, size_t keySize, const unsigned char* scope,
                                              const unsigned char* hash, const xrudpaddress* address,
                                              uint64 now, void* output, size_t capacity)
{
    if (keySize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT;
    return xrtRudpCookieCreate(key, scope, hash, address, now, output, capacity);
}

static inline unsigned int xl6RudpCookieVerify(const void* current, size_t currentSize,
    const unsigned char* scope, const unsigned char* hash, const xrudpaddress* address,
    uint64 now, uint64 age, const void* cookie, size_t size)
{
    if (currentSize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT;
    return xrtRudpCookieVerify(current, NULL, scope, hash, address, now, age, cookie, size);
}

static inline unsigned int xl6RudpCookieVerifyRotating(const void* current, size_t currentSize,
    const void* previous, size_t previousSize,
    const unsigned char* scope, const unsigned char* hash, const xrudpaddress* address,
    uint64 now, uint64 age, const void* cookie, size_t size)
{
    if (currentSize != XRUDP_KEY_SIZE || previousSize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT;
    return xrtRudpCookieVerify(current, previous, scope, hash, address, now, age, cookie, size);
}

#endif
