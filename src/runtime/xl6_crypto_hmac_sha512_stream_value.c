#include "xl6_crypto_digest_stream_internal.h"
#include "xl6_crypto_abi.h"

void xl6CryptoHmacSha512UpdateBytesV1(void* raw,const xvalue* data,int64_t size)
{
    XL6_HmacSha512StreamState* self = xl6DigestStreamChecked(raw);
    xbytesview input;
    if (!self || !xl6BufferBytesInput(data, size, &input)) return;
    (void)xrtHmacSha512Update(&self->state, input.Data, input.Size);
}

xvalue* xl6CryptoHmacSha512FinalV1(void* raw)
{
    XL6_HmacSha512StreamState* self = xl6DigestStreamChecked(raw);
    if (!self) return NULL;
    uint8 output[64];
    bool ok = xrtHmacSha512Final(&self->state, output);
    xvalue* result = ok ? xl6CryptoCopySecret(output, sizeof(output)) : NULL;
    xrtSecureZero(output, sizeof(output));
    return result;
}

void* xl6CryptoHmacSha512CreateV1(const xvalue* keyValue)
{
    xbytesview key;
    if (!xl6CryptoMaterial(keyValue, &key)) return NULL;
    XL6_HmacSha512StreamState* self = xrtCalloc(1, sizeof(*self));
    if (!self) return NULL;
    if (!xl6TextThreadInit(&self->owner) ||
        !xrtHmacSha512Init(&self->state, key.Data, key.Size)) {
        xl6CryptoHmacSha512DestroyV1(self);
        return NULL;
    }
    self->initial = self->state;
    return self;
}
