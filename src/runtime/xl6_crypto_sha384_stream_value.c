#include "xl6_crypto_digest_stream_internal.h"

void xl6CryptoSha384UpdateBytesV1(void* raw,const xvalue* data,int64_t size)
{
    XL6_Sha384StreamState* self = xl6DigestStreamChecked(raw);
    xbytesview input;
    if (!self || !xl6BufferBytesInput(data, size, &input)) return;
    (void)xrtSha384Update(&self->state, input.Data, input.Size);
}

xvalue* xl6CryptoSha384FinalV1(void* raw)
{
    XL6_Sha384StreamState* self = xl6DigestStreamChecked(raw);
    if (!self) return NULL;
    uint8 output[48];
    bool ok = xrtSha384Final(&self->state, output);
    xvalue* result = ok ? xl6CryptoCopySecret(output, sizeof(output)) : NULL;
    xrtSecureZero(output, sizeof(output));
    return result;
}
