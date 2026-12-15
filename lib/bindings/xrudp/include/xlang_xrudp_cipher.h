#ifndef XLANG_XRUDP_CIPHER_H
#define XLANG_XRUDP_CIPHER_H

#include "xlang_xrudp.h"
#include <__xl_runtime/xl6_foreign_view.h>

extern const XL6_ForeignViewDescriptorV1 xl6RudpCipherPolicy;

/* Key material stays in the caller's pinned storage. The native constructor
 * copies both directions once and clears its own copy on destruction. */
static inline int xl6RudpCipherCreate(const void* send, size_t sendSize,
                                     const void* receive, size_t receiveSize,
                                     const unsigned char* local, const unsigned char* peer,
                                     uint64 limit, xrudpcipher** output)
{
    if (sendSize != XRUDP_KEY_SIZE || receiveSize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT;
    return xrtRudpCipherCreate(send, receive, local, peer, limit, output);
}

static inline int xl6RudpCipherState(const xrudpcipher* cipher, xrudpcipherstate* state)
{
    return xrtRudpCipherState(cipher, state);
}

static inline int xl6RudpCipherSeal(xrudpcipher* cipher, const void* input, size_t size,
                                     void* output, size_t capacity, size_t* written)
{
    return xrtRudpCipherSeal(cipher, input, size, output, capacity, written);
}

/* One buffer admission covers both ranges when input and output overlap. */
static inline int xl6RudpCipherSealInPlace(xrudpcipher* cipher, void* output, size_t capacity,
                                            size_t offset, size_t size, size_t* written)
{
    if (!output || offset > capacity || size > capacity - offset) {
        *written = 0;
        return XRUDP_ARGUMENT;
    }
    return xrtRudpCipherSeal(cipher, (const unsigned char*)output + offset, size, output, capacity, written);
}

static inline int xl6RudpCipherOpen(xrudpcipher* cipher, const void* input, size_t size,
                                     void* output, size_t capacity, size_t* written)
{
    return xrtRudpCipherOpen(cipher, input, size, output, capacity, written);
}

/* One buffer admission covers both ranges when input and output overlap. */
static inline int xl6RudpCipherOpenInPlace(xrudpcipher* cipher, void* output, size_t capacity,
                                            size_t offset, size_t size, size_t* written)
{
    if (!output || offset > capacity || size > capacity - offset) {
        *written = 0;
        return XRUDP_ARGUMENT;
    }
    return xrtRudpCipherOpen(cipher, (const unsigned char*)output + offset, size, output, capacity, written);
}

static inline int xl6RudpCipherInspect(const xrudpcipher* cipher, const void* input, size_t size,
                                     void* output, size_t capacity, size_t* written)
{
    return xrtRudpCipherInspect(cipher, input, size, output, capacity, written);
}

/* One buffer admission covers both ranges when input and output overlap. */
static inline int xl6RudpCipherInspectInPlace(const xrudpcipher* cipher, void* output, size_t capacity,
                                            size_t offset, size_t size, size_t* written)
{
    if (!output || offset > capacity || size > capacity - offset) {
        *written = 0;
        return XRUDP_ARGUMENT;
    }
    return xrtRudpCipherInspect(cipher, (const unsigned char*)output + offset, size, output, capacity, written);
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
