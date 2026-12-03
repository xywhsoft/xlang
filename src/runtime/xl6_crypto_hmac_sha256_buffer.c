#include "xl6_crypto_internal.h"

xvalue* xl6CryptoHmacSha256BufferV1(const xvalue* keyValue,void* data,int64_t size)
{
    xbytesview key={0},input={0};uint8 output[32];
    if (!xl6CryptoMaterial(keyValue,&key) || !xl6BufferInput(data,size,&input)) return NULL;
    bool ok=xrtHmacSha256(key.Data,key.Size,input.Data,input.Size,output);
    xvalue* result=ok?xl6CryptoCopySecret(output,sizeof(output)):NULL;
    xrtSecureZero(output,sizeof(output));return result;
}

xstrview xl6CryptoHmacSha256BufferHexV1(const xvalue* keyValue,void* data,int64_t size)
{
    xbytesview key={0},input={0};uint8 output[32];
    if (!xl6CryptoMaterial(keyValue,&key) || !xl6BufferInput(data,size,&input)) return xl6TextFailure;
    bool ok=xrtHmacSha256(key.Data,key.Size,input.Data,input.Size,output);
    xstrview result=ok?xl6CryptoHex(output,sizeof(output)):xl6TextFailure;
    xrtSecureZero(output,sizeof(output));return result;
}

/* Synchronous readonly span: the caller keeps the input owner alive. */
xvalue* xl6CryptoHmacSha256BufferSpanV1(xbytesview keyValue,void* data,int64_t size)
{
    xbytesview key={0},input={0};uint8 output[32];
    if (!xl6BufferSpanInput(keyValue,-1,&key) || !xl6BufferInput(data,size,&input)) return NULL;
    bool ok=xrtHmacSha256(key.Data,key.Size,input.Data,input.Size,output);
    xvalue* result=ok?xl6CryptoCopySecret(output,sizeof(output)):NULL;
    xrtSecureZero(output,sizeof(output));return result;
}

/* Synchronous readonly span: the caller keeps the input owner alive. */
xstrview xl6CryptoHmacSha256BufferHexSpanV1(xbytesview keyValue,void* data,int64_t size)
{
    xbytesview key={0},input={0};uint8 output[32];
    if (!xl6BufferSpanInput(keyValue,-1,&key) || !xl6BufferInput(data,size,&input)) return xl6TextFailure;
    bool ok=xrtHmacSha256(key.Data,key.Size,input.Data,input.Size,output);
    xstrview result=ok?xl6CryptoHex(output,sizeof(output)):xl6TextFailure;
    xrtSecureZero(output,sizeof(output));return result;
}
