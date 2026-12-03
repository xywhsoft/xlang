#include "xl6_crypto_digest_stream_internal.h"
#include "xl6_native_handle.h"
#include "src/api/xl_foreign_error.h"

typedef XL6_Sha1StreamState State;

void xl6CryptoSha1DestroyV1(void* raw)
{State* self=raw;if (!self) return;xerror* error=xrtTakeError();xl6TextThreadDrop(&self->owner);xrtSecureZero(self,sizeof(*self));xrtFree(self);xrtClearError();xrtSetErrorTake(error);}
void* xl6CryptoSha1CreateV1(void)
{
    State* self=xrtCalloc(1,sizeof(*self));if (!self) return NULL;
    if (!xl6TextThreadInit(&self->owner)) {xl6CryptoSha1DestroyV1(self);return NULL;}
    xrtSha1Init(&self->state);
    self->initial=self->state;return self;
}
void* xl6CryptoSha1CloneV1(void* raw)
{State* self=xl6DigestStreamChecked(raw);if (!self) return NULL;State* copy=xrtCalloc(1,sizeof(*copy));if (!copy) return NULL;
 if (!xl6TextThreadInit(&copy->owner)) {xl6CryptoSha1DestroyV1(copy);return NULL;}copy->state=self->state;copy->initial=self->initial;return copy;}
void xl6CryptoSha1ResetV1(void* raw)
{State* self=xl6DigestStreamChecked(raw);if (self) self->state=self->initial;}
void xl6CryptoSha1UpdateTextV1(void* raw,xstrview text,int64_t size)
{State* self=xl6DigestStreamChecked(raw);xbytesview input={0};if (!self || !xl6TextSelectRaw(&text,size)) return;
 input=(xbytesview){(const uint8*)text.Data,text.Size};
 (void)xrtSha1Update(&self->state,input.Data,input.Size);}
xstrview xl6CryptoSha1HexV1(void* raw)
{State* self=xl6DigestStreamChecked(raw);if (!self) return xl6TextFailure;uint8 output[20];
 bool ok=xrtSha1Final(&self->state,output);
 xstrview result=ok?xl6CryptoHex(output,sizeof(output)):xl6TextFailure;
 xrtSecureZero(output,sizeof(output));return result;}
XL6_DEFINE_NATIVE_LEAF_HANDLE_POLICY(xl6CryptoSha1HandlePolicyV1Get,xl6CryptoSha1DestroyV1)

/* Synchronous readonly span: the caller keeps the input owner alive. */
void xl6CryptoSha1UpdateBytesSpanV1(void* raw,xbytesview data,int64_t size)
{State* self=xl6DigestStreamChecked(raw);xbytesview input={0};if (!self || !xl6BufferSpanInput(data,size,&input)) return;

 (void)xrtSha1Update(&self->state,input.Data,input.Size);}
