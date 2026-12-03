#include "xl6_crypto_digest_stream_internal.h"

void xl6CryptoSha224UpdateBufferV1(void* raw,void* data,int64_t size)
{
    XL6_Sha224StreamState* self = xl6DigestStreamChecked(raw);
    xbytesview input;
    if (!self || !xl6BufferInput(data, size, &input)) return;
    (void)xrtSha224Update(&self->state, input.Data, input.Size);
}
