#include "xl6_crypto_internal.h"

xstrview xl6CryptoSha512_256TextHexV1(xstrview text,int64_t size)
{
    xbytesview input={0};uint8 output[32];
    if (!xl6TextSelectRaw(&text,size)) return xl6TextFailure;
    input=(xbytesview){(const uint8*)text.Data,text.Size};
    bool ok=xrtSha512_256(input.Data,input.Size,output);
    xstrview result=ok?xl6CryptoHex(output,sizeof(output)):xl6TextFailure;
    xrtSecureZero(output,sizeof(output));return result;
}

/* Synchronous readonly span: the caller keeps the input owner alive. */
xstrview xl6CryptoSha512_256BytesHexSpanV1(xbytesview data,int64_t size)
{
    xbytesview input={0};uint8 output[32];
    if (!xl6BufferSpanInput(data,size,&input)) return xl6TextFailure;
    bool ok=xrtSha512_256(input.Data,input.Size,output);
    xstrview result=ok?xl6CryptoHex(output,sizeof(output)):xl6TextFailure;
    xrtSecureZero(output,sizeof(output));return result;
}
