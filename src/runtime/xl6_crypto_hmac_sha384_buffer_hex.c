#include "xl6_crypto_internal.h"

/* Synchronous readonly span: the caller keeps the input owner alive. */
xstrview xl6CryptoHmacSha384BufferHexSpanV1(xbytesview keyValue,void* data,int64_t size)
{
    xbytesview key={0},input={0};uint8 output[48];
    if (!xl6BufferSpanInput(keyValue,-1,&key) || !xl6BufferInput(data,size,&input)) return xl6TextFailure;
    bool ok=xrtHmacSha384(key.Data,key.Size,input.Data,input.Size,output);
    xstrview result=ok?xl6CryptoHex(output,sizeof(output)):xl6TextFailure;
    xrtSecureZero(output,sizeof(output));return result;
}
