#include "xl6_crypto_internal.h"

xvalue* xl6CryptoSha1BufferV1(void* data,int64_t size)
{
    xbytesview input={0};uint8 output[20];
    if (!xl6BufferInput(data,size,&input)) return NULL;
    bool ok=xrtSha1(input.Data,input.Size,output);
    xvalue* result=ok?xl6CryptoCopySecret(output,sizeof(output)):NULL;
    xrtSecureZero(output,sizeof(output));return result;
}
