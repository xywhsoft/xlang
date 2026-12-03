#include "xl6_crypto_internal.h"

xvalue* xl6CryptoSha512_256TextV1(xstrview text,int64_t size)
{
    xbytesview input={0};uint8 output[32];
    if (!xl6TextSelectRaw(&text,size)) return NULL;
    input=(xbytesview){(const uint8*)text.Data,text.Size};
    bool ok=xrtSha512_256(input.Data,input.Size,output);
    xvalue* result=ok?xl6CryptoCopySecret(output,sizeof(output)):NULL;
    xrtSecureZero(output,sizeof(output));return result;
}

xvalue* xl6CryptoSha512_256BytesV1(const xvalue* data,int64_t size)
{
    xbytesview input={0};uint8 output[32];
    if (!xl6BufferBytesInput(data,size,&input)) return NULL;
    bool ok=xrtSha512_256(input.Data,input.Size,output);
    xvalue* result=ok?xl6CryptoCopySecret(output,sizeof(output)):NULL;
    xrtSecureZero(output,sizeof(output));return result;
}

xstrview xl6CryptoSha512_256BytesHexV1(const xvalue* data,int64_t size)
{
    xbytesview input={0};uint8 output[32];
    if (!xl6BufferBytesInput(data,size,&input)) return xl6TextFailure;
    bool ok=xrtSha512_256(input.Data,input.Size,output);
    xstrview result=ok?xl6CryptoHex(output,sizeof(output)):xl6TextFailure;
    xrtSecureZero(output,sizeof(output));return result;
}

/* Synchronous readonly span: the caller keeps the input owner alive. */
xvalue* xl6CryptoSha512_256BytesSpanV1(xbytesview data,int64_t size)
{
    xbytesview input={0};uint8 output[32];
    if (!xl6BufferSpanInput(data,size,&input)) return NULL;
    bool ok=xrtSha512_256(input.Data,input.Size,output);
    xvalue* result=ok?xl6CryptoCopySecret(output,sizeof(output)):NULL;
    xrtSecureZero(output,sizeof(output));return result;
}
