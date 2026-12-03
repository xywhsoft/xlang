#include "xl6_crypto_internal.h"

/* Synchronous readonly span: the caller keeps the input owner alive. */
xstrview xl6CryptoHmacSha512TextHexSpanV1(xbytesview keyValue,xstrview text,int64_t size)
{
    xbytesview key={0},input={0};uint8 output[64];
    if (!xl6BufferSpanInput(keyValue,-1,&key) || !xl6TextSelectRaw(&text,size)) return xl6TextFailure;
    input=(xbytesview){(const uint8*)text.Data,text.Size};
    bool ok=xrtHmacSha512(key.Data,key.Size,input.Data,input.Size,output);
    xstrview result=ok?xl6CryptoHex(output,sizeof(output)):xl6TextFailure;
    xrtSecureZero(output,sizeof(output));return result;
}

/* Synchronous readonly span: the caller keeps the input owner alive. */
xstrview xl6CryptoHmacSha512BytesHexSpanV1(xbytesview keyValue,xbytesview data,int64_t size)
{
    xbytesview key={0},input={0};uint8 output[64];
    if (!xl6BufferSpanInput(keyValue,-1,&key) || !xl6BufferSpanInput(data,size,&input)) return xl6TextFailure;
    bool ok=xrtHmacSha512(key.Data,key.Size,input.Data,input.Size,output);
    xstrview result=ok?xl6CryptoHex(output,sizeof(output)):xl6TextFailure;
    xrtSecureZero(output,sizeof(output));return result;
}
