#include "xl6_crypto_chacha20_internal.h"
#include "xl6_crypto_abi.h"

xvalue* xl6CryptoChaCha20BufferV1(const xvalue* keyValue,const xvalue* nonceValue,
    void* buffer,int64_t counter,int64_t size)
{
    xbytesview key,nonce,data;
    if (!xl6CryptoMaterial(keyValue,&key) || !xl6CryptoMaterial(nonceValue,&nonce) ||
        !xl6BufferInput(buffer,size,&data)) return NULL;
    return xl6CryptoChaCha20Crypt(key,nonce,data,counter);
}

xvalue* xl6CryptoChaCha20BufferSpanV1(xbytesview key,xbytesview nonce,
    void* buffer,int64_t counter,int64_t size)
{
    xbytesview data;
    if (!xl6BufferSpanInput(key,-1,&key) || !xl6BufferSpanInput(nonce,-1,&nonce) ||
        !xl6BufferInput(buffer,size,&data)) return NULL;
    return xl6CryptoChaCha20Crypt(key,nonce,data,counter);
}
