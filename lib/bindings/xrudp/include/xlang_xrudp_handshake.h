#ifndef XLANG_XRUDP_HANDSHAKE_H
#define XLANG_XRUDP_HANDSHAKE_H

#include "xlang_xrudp_noise.h"

typedef struct XL6RudpHandshakeConfig {
    unsigned char Scope[16];
    unsigned char ApplicationContext[32];
    bool BindContext;
    xrudpparameters Parameters;
    uint64 TimeoutUs;
} XL6RudpHandshakeConfig;

/* Reserved before reading packets. Native stays NULL on a rejected
 * attempt. Untrusted input must not force a new wrapper or owner. */
typedef struct XL6RudpHandshake {
    XL6RudpTrustRegistration Trust;
    xrudphandshake* Native;
} XL6RudpHandshake;

extern const XL6_ForeignViewDescriptorV1 xl6RudpHandshakePolicy;
int xl6RudpHandshakeAllocate(XL6RudpTrust, void*, const XL6RudpTrustOwner*, XL6RudpHandshake**);
void xl6RudpHandshakeDrop(XL6RudpHandshake*);

static inline int xl6RudpParametersDecode(const void* input, size_t size, xrudpparameters* output)
{
    return xrtRudpParametersDecode(input, size, output);
}

static inline xrudphandshakeconfig xl6RudpHandshakeOptions(XL6RudpHandshake* owner,
    const XL6RudpHandshakeConfig* config, const void* secret, const void* local, const void* pin)
{
    return (xrudphandshakeconfig){
        secret, local, pin, config->Scope, config->BindContext ? config->ApplicationContext : NULL,
        owner->Trust.Handler ? xl6RudpAuthorizePeer : NULL,
        owner->Trust.Handler ? &owner->Trust : NULL, config->Parameters, config->TimeoutUs
    };
}

static inline unsigned int xl6RudpHandshakeCreate(XL6RudpHandshake* owner, const XL6RudpHandshakeConfig* config,
    const void* secret, size_t secretSize, const void* pin, size_t pinSize, uint64 now)
{
    if (owner->Native || secretSize != XRUDP_KEY_SIZE || pinSize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT;
    xrudphandshakeconfig native = xl6RudpHandshakeOptions(owner, config, secret, NULL, pin);
    return xrtRudpHandshakeCreate(&native, now, &owner->Native);
}

static inline int xl6RudpHandshakeRetry(const void* key, size_t keySize, const unsigned char* scope,
    const void* local, size_t localSize, const xrudpaddress* source, uint64 now,
    const void* hello, size_t size, void* output, size_t capacity, size_t* written)
{
    if (keySize != XRUDP_KEY_SIZE || localSize != XRUDP_KEY_SIZE) {
        *written = 0;
        return XRUDP_ARGUMENT;
    }
    return xrtRudpHandshakeRetry(key, scope, local, source, now, hello, size, output, capacity, written);
}

static inline unsigned int xl6RudpHandshakeAccept(
    XL6RudpHandshake* owner, const XL6RudpHandshakeConfig* config,
    const void* secret, size_t secretSize,
    const void* localPublic, size_t localPublicSize,
    const void* pin, size_t pinSize,
    const void* key, size_t keySize,
    const xrudpaddress* source, uint64 now, const void* packet, size_t size)
{
    if (owner->Native || secretSize != XRUDP_KEY_SIZE ||
        localPublicSize != XRUDP_KEY_SIZE ||
        pinSize != XRUDP_KEY_SIZE ||
        keySize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT;
    xrudphandshakeconfig native = xl6RudpHandshakeOptions(owner, config, secret, localPublic, pin);
    return xrtRudpHandshakeAccept(&native, key, NULL, source, now, packet, size, &owner->Native);
}

static inline unsigned int xl6RudpHandshakeAcceptRotating(
    XL6RudpHandshake* owner, const XL6RudpHandshakeConfig* config,
    const void* secret, size_t secretSize,
    const void* localPublic, size_t localPublicSize,
    const void* pin, size_t pinSize,
    const void* key, size_t keySize,
    const void* previous, size_t previousSize,
    const xrudpaddress* source, uint64 now, const void* packet, size_t size)
{
    if (owner->Native || secretSize != XRUDP_KEY_SIZE ||
        localPublicSize != XRUDP_KEY_SIZE ||
        pinSize != XRUDP_KEY_SIZE ||
        keySize != XRUDP_KEY_SIZE ||
        previousSize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT;
    xrudphandshakeconfig native = xl6RudpHandshakeOptions(owner, config, secret, localPublic, pin);
    return xrtRudpHandshakeAccept(&native, key, previous, source, now, packet, size, &owner->Native);
}

static inline unsigned int xl6RudpHandshakeAcceptByTrust(
    XL6RudpHandshake* owner, const XL6RudpHandshakeConfig* config,
    const void* secret, size_t secretSize,
    const void* localPublic, size_t localPublicSize,
    const void* key, size_t keySize,
    const xrudpaddress* source, uint64 now, const void* packet, size_t size)
{
    if (owner->Native || secretSize != XRUDP_KEY_SIZE ||
        localPublicSize != XRUDP_KEY_SIZE ||
        keySize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT;
    xrudphandshakeconfig native = xl6RudpHandshakeOptions(owner, config, secret, localPublic, NULL);
    return xrtRudpHandshakeAccept(&native, key, NULL, source, now, packet, size, &owner->Native);
}

static inline unsigned int xl6RudpHandshakeAcceptByTrustRotating(
    XL6RudpHandshake* owner, const XL6RudpHandshakeConfig* config,
    const void* secret, size_t secretSize,
    const void* localPublic, size_t localPublicSize,
    const void* key, size_t keySize,
    const void* previous, size_t previousSize,
    const xrudpaddress* source, uint64 now, const void* packet, size_t size)
{
    if (owner->Native || secretSize != XRUDP_KEY_SIZE ||
        localPublicSize != XRUDP_KEY_SIZE ||
        keySize != XRUDP_KEY_SIZE ||
        previousSize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT;
    xrudphandshakeconfig native = xl6RudpHandshakeOptions(owner, config, secret, localPublic, NULL);
    return xrtRudpHandshakeAccept(&native, key, previous, source, now, packet, size, &owner->Native);
}

static inline unsigned int xl6RudpHandshakeInput(XL6RudpHandshake* owner, const void* packet, size_t size, uint64 now)
{
    return xrtRudpHandshakeInput(owner->Native, packet, size, now);
}

static inline int xl6RudpHandshakeNext(XL6RudpHandshake* owner, uint64 now, void* output, size_t capacity,
                                      size_t* written, uint64* due)
{
    return xrtRudpHandshakeNext(owner->Native, now, output, capacity, written, due);
}

static inline int xl6RudpHandshakeInfo(const XL6RudpHandshake* owner, xrudphandshakeinfo* info)
{
    return xrtRudpHandshakeInfo(owner->Native, info);
}

static inline int xl6RudpHandshakeTakeCipher(XL6RudpHandshake* owner, XL6RudpCipher* output)
{
    output->Native = NULL;
    return xrtRudpHandshakeTakeCipher(owner->Native, &output->Native);
}

#endif
