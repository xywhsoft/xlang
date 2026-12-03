#include "xl6_crypto_digest_stream_internal.h"

void xl6CryptoMd5UpdateBytesV1(void* raw,const xvalue* data,int64_t size)
{
    XL6_Md5StreamState* self = xl6DigestStreamChecked(raw);
    xbytesview input;
    if (!self || !xl6BufferBytesInput(data, size, &input)) return;
    (void)xrtMd5Update(&self->state, input.Data, input.Size);
}

xvalue* xl6CryptoMd5FinalV1(void* raw)
{
    XL6_Md5StreamState* self = xl6DigestStreamChecked(raw);
    if (!self) return NULL;
    uint8 output[16];
    bool ok = xrtMd5Final(&self->state, output);
    xvalue* result = ok ? xl6CryptoCopySecret(output, sizeof(output)) : NULL;
    xrtSecureZero(output, sizeof(output));
    return result;
}
