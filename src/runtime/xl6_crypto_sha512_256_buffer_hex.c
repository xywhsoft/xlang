#include "xl6_crypto_internal.h"

xstrview xl6CryptoSha512_256BufferHexV1(void* data,int64_t size)
{
    xbytesview input={0};uint8 output[32];
    if (!xl6BufferInput(data,size,&input)) return xl6TextFailure;
    bool ok=xrtSha512_256(input.Data,input.Size,output);
    xstrview result=ok?xl6CryptoHex(output,sizeof(output)):xl6TextFailure;
    xrtSecureZero(output,sizeof(output));return result;
}
