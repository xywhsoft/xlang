#include "xl6_crypto_digest_stream_internal.h"

void xl6CryptoHmacSha384UpdateBufferV1(void* raw,void* data,int64_t size)
{
    XL6_HmacSha384StreamState* self = xl6DigestStreamChecked(raw);
    xbytesview input;
    if (!self || !xl6BufferInput(data, size, &input)) return;
    (void)xrtHmacSha384Update(&self->state, input.Data, input.Size);
}
