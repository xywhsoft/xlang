#include "xl6_crypto_internal.h"

xvalue* xl6CryptoSha224BufferV1(void* data,int64_t size)
{
    xbytesview input={0};uint8 output[28];
    if (!xl6BufferInput(data,size,&input)) return NULL;
    bool ok=xrtSha224(input.Data,input.Size,output);
    xvalue* result=ok?xl6CryptoCopySecret(output,sizeof(output)):NULL;
    xrtSecureZero(output,sizeof(output));return result;
}

xstrview xl6CryptoSha224BufferHexV1(void* data,int64_t size)
{
    xbytesview input={0};uint8 output[28];
    if (!xl6BufferInput(data,size,&input)) return xl6TextFailure;
    bool ok=xrtSha224(input.Data,input.Size,output);
    xstrview result=ok?xl6CryptoHex(output,sizeof(output)):xl6TextFailure;
    xrtSecureZero(output,sizeof(output));return result;
}
