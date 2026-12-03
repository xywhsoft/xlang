#include "xl6_crypto_digest_stream_internal.h"

void xl6CryptoSha224UpdateBytesV1(void* raw,const xvalue* data,int64_t size)
{
    XL6_Sha224StreamState* self = xl6DigestStreamChecked(raw);
    xbytesview input;
    if (!self || !xl6BufferBytesInput(data, size, &input)) return;
    (void)xrtSha224Update(&self->state, input.Data, input.Size);
}

xvalue* xl6CryptoSha224FinalV1(void* raw)
{
    XL6_Sha224StreamState* self = xl6DigestStreamChecked(raw);
    if (!self) return NULL;
    uint8 output[28];
    bool ok = xrtSha224Final(&self->state, output);
    xvalue* result = ok ? xl6CryptoCopySecret(output, sizeof(output)) : NULL;
    xrtSecureZero(output, sizeof(output));
    return result;
}
