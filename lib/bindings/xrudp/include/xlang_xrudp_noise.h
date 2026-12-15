#ifndef XLANG_XRUDP_NOISE_H
#define XLANG_XRUDP_NOISE_H

#include "xlang_xrudp_cipher.h"

extern const XL6_ForeignViewDescriptorV1 xl6RudpNoisePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RudpAuthorizedNoisePolicy;

typedef struct XL6RudpTrustOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6RudpTrustOwner;
typedef bool (*XL6RudpTrust)(const unsigned char*, size_t, void*);
typedef struct XL6RudpNoiseScope { unsigned char active; } XL6RudpNoiseScope;
typedef struct XL6RudpTrustRegistration {
    XL6RudpTrust Handler;
    void* User;
    XL6RudpTrustOwner Owner;
    bool InTrust;
} XL6RudpTrustRegistration;

typedef struct XL6RudpAuthorizedNoise {
    XL6RudpTrustRegistration Trust;
    xrudpnoise* Native;
} XL6RudpAuthorizedNoise;

/* Both owning records start with the registration. A callback context and
 * a policy raw pointer therefore address the same initial subobject. */
bool xl6RudpAuthorizePeer(const unsigned char* key, void* raw);
bool xl6RudpAllowCall(void* raw);
bool xl6RudpBeginCall(void* raw, void* storage);
bool xl6RudpEndCall(void* storage);
bool xl6RudpTraceTrust(const void* raw, XL6_ModuleOwnershipVisit visit, void* context);

static inline bool xl6RudpNoisePublic(const void* secret, size_t size, void* output, size_t capacity)
{
    return size == XRUDP_KEY_SIZE && capacity == XRUDP_KEY_SIZE && xrtX25519Public(secret, output);
}

static inline bool xl6RudpPeerMatches(const xbytesview* peer, const void* pin, size_t size)
{
    return size == XRUDP_KEY_SIZE && peer->Size == size && xrtConstTimeEqual(peer->Data, pin, size);
}

static inline xbytesview xl6RudpPeerCopy(const xbytesview* peer) { return *peer; }

static inline int xl6RudpNoiseCreate(unsigned int role, const void* secret, size_t size,
                                     const void* pin, size_t pinSize, const void* prologue, size_t length,
                                     xrudpnoise** output)
{
    if (size != XRUDP_KEY_SIZE || pinSize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT;
    xrudpnoiseconfig config = { (xrudprole)role, secret, pin, prologue, length, NULL, NULL };
    return xrtRudpNoiseCreate(&config, output);
}

int xl6RudpNoiseWithTrust(unsigned int, const void*, size_t, const void*, size_t, const void*, size_t,
                          XL6RudpTrust, void*, const XL6RudpTrustOwner*, XL6RudpAuthorizedNoise**);
int xl6RudpNoiseResponder(const void*, size_t, const void*, size_t, XL6RudpTrust, void*,
                          const XL6RudpTrustOwner*, XL6RudpAuthorizedNoise**);
void xl6RudpAuthorizedNoiseDestroy(XL6RudpAuthorizedNoise* owner);

static inline int xl6RudpNoiseInfo(const xrudpnoise* noise, xrudpnoiseinfo* output)
{
    return xrtRudpNoiseInfo(noise, output);
}

static inline int xl6RudpNoiseWrite(xrudpnoise* noise, const void* input, size_t size,
                                     void* output, size_t capacity, size_t* written)
{
    return xrtRudpNoiseWrite(noise, input, size, output, capacity, written);
}

static inline int xl6RudpNoisePeerParameters(const xrudpnoise* noise, void* output,
                                              size_t capacity, size_t* written)
{
    return xrtRudpNoisePeerParameters(noise, output, capacity, written);
}

static inline int xl6RudpNoiseCreateCipher(xrudpnoise* noise, const unsigned char* local,
                                           const unsigned char* peer, uint64 limit, XL6RudpCipher* output)
{
    output->Native = NULL;
    return xrtRudpNoiseCreateCipher(noise, local, peer, limit, &output->Native);
}

static inline int xl6RudpAuthorizedNoiseInfo(const XL6RudpAuthorizedNoise* noise, xrudpnoiseinfo* output)
{
    return xrtRudpNoiseInfo(noise->Native, output);
}

static inline int xl6RudpAuthorizedNoiseWrite(XL6RudpAuthorizedNoise* noise, const void* input, size_t size,
                                     void* output, size_t capacity, size_t* written)
{
    return xrtRudpNoiseWrite(noise->Native, input, size, output, capacity, written);
}

static inline unsigned int xl6RudpAuthorizedNoiseRead(XL6RudpAuthorizedNoise* noise, const void* input, size_t size)
{
    return xrtRudpNoiseRead(noise->Native, input, size);
}

static inline int xl6RudpAuthorizedNoisePeerParameters(const XL6RudpAuthorizedNoise* noise, void* output,
                                              size_t capacity, size_t* written)
{
    return xrtRudpNoisePeerParameters(noise->Native, output, capacity, written);
}

static inline int xl6RudpAuthorizedNoiseCreateCipher(XL6RudpAuthorizedNoise* noise, const unsigned char* local,
                                           const unsigned char* peer, uint64 limit, XL6RudpCipher* output)
{
    output->Native = NULL;
    return xrtRudpNoiseCreateCipher(noise->Native, local, peer, limit, &output->Native);
}

#endif
