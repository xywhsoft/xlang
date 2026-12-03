#include "xl6_crypto_digest_stream_internal.h"

void xl6CryptoHmacSha256UpdateBufferV1(void* raw,void* data,int64_t size)
{
    XL6_HmacSha256StreamState* self = xl6DigestStreamChecked(raw);
    xbytesview input;
    if (!self || !xl6BufferInput(data, size, &input)) return;
    (void)xrtHmacSha256Update(&self->state, input.Data, input.Size);
}
