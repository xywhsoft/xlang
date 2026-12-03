#include "xl6_crypto_digest_stream_internal.h"
#include "xl6_native_handle.h"
#include "src/api/xl_foreign_error.h"

typedef XL6_HmacSha256StreamState State;

void xl6CryptoHmacSha256DestroyV1(void* raw)
{State* self=raw;if (!self) return;xerror* error=xrtTakeError();xl6TextThreadDrop(&self->owner);xrtSecureZero(self,sizeof(*self));xrtFree(self);xrtClearError();xrtSetErrorTake(error);}

void* xl6CryptoHmacSha256CloneV1(void* raw)
{State* self=xl6DigestStreamChecked(raw);if (!self) return NULL;State* copy=xrtCalloc(1,sizeof(*copy));if (!copy) return NULL;
 if (!xl6TextThreadInit(&copy->owner)) {xl6CryptoHmacSha256DestroyV1(copy);return NULL;}copy->state=self->state;copy->initial=self->initial;return copy;}
void xl6CryptoHmacSha256ResetV1(void* raw)
{State* self=xl6DigestStreamChecked(raw);if (self) self->state=self->initial;}
void xl6CryptoHmacSha256UpdateTextV1(void* raw,xstrview text,int64_t size)
{State* self=xl6DigestStreamChecked(raw);xbytesview input={0};if (!self || !xl6TextSelectRaw(&text,size)) return;
 input=(xbytesview){(const uint8*)text.Data,text.Size};
 (void)xrtHmacSha256Update(&self->state,input.Data,input.Size);}
xstrview xl6CryptoHmacSha256HexV1(void* raw)
{State* self=xl6DigestStreamChecked(raw);if (!self) return xl6TextFailure;uint8 output[32];
 bool ok=xrtHmacSha256Final(&self->state,output);
 xstrview result=ok?xl6CryptoHex(output,sizeof(output)):xl6TextFailure;
 xrtSecureZero(output,sizeof(output));return result;}
XL6_DEFINE_NATIVE_LEAF_HANDLE_POLICY(xl6CryptoHmacSha256HandlePolicyV1Get,xl6CryptoHmacSha256DestroyV1)

/* Synchronous readonly span: the caller keeps the input owner alive. */
void* xl6CryptoHmacSha256CreateSpanV1(xbytesview keyValue)
{
    xbytesview key={0};if (!xl6BufferSpanInput(keyValue,-1,&key)) return NULL;
    State* self=xrtCalloc(1,sizeof(*self));if (!self) return NULL;
    if (!xl6TextThreadInit(&self->owner)) {xl6CryptoHmacSha256DestroyV1(self);return NULL;}
    if (!xrtHmacSha256Init(&self->state,key.Data,key.Size)) {xl6CryptoHmacSha256DestroyV1(self);return NULL;}
    self->initial=self->state;return self;
}

/* Synchronous readonly span: the caller keeps the input owner alive. */
void xl6CryptoHmacSha256UpdateBytesSpanV1(void* raw,xbytesview data,int64_t size)
{State* self=xl6DigestStreamChecked(raw);xbytesview input={0};if (!self || !xl6BufferSpanInput(data,size,&input)) return;

 (void)xrtHmacSha256Update(&self->state,input.Data,input.Size);}
