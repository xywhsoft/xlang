#include "xl6_crypto_chacha20_internal.h"
#include "xl6_crypto_abi.h"

xvalue* xl6CryptoChaCha20TextV1(const xvalue* keyValue,const xvalue* nonceValue,
    xstrview text,int64_t counter,int64_t size)
{
    xbytesview key,nonce;
    if (!xl6CryptoMaterial(keyValue,&key) || !xl6CryptoMaterial(nonceValue,&nonce) ||
        !xl6TextSelectRaw(&text,size)) return NULL;
    return xl6CryptoChaCha20Crypt(key,nonce,(xbytesview){(const uint8*)text.Data,text.Size},counter);
}
xvalue* xl6CryptoChaCha20BytesV1(const xvalue* keyValue,const xvalue* nonceValue,
    const xvalue* dataValue,int64_t counter,int64_t size)
{
    xbytesview key,nonce,data;
    if (!xl6CryptoMaterial(keyValue,&key) || !xl6CryptoMaterial(nonceValue,&nonce) ||
        !xl6BufferBytesInput(dataValue,size,&data)) return NULL;
    return xl6CryptoChaCha20Crypt(key,nonce,data,counter);
}
xvalue* xl6CryptoChaCha20TextSpanV1(xbytesview key,xbytesview nonce,
    xstrview text,int64_t counter,int64_t size)
{
    if (!xl6BufferSpanInput(key,-1,&key) || !xl6BufferSpanInput(nonce,-1,&nonce) ||
        !xl6TextSelectRaw(&text,size)) return NULL;
    return xl6CryptoChaCha20Crypt(key,nonce,(xbytesview){(const uint8*)text.Data,text.Size},counter);
}
xvalue* xl6CryptoChaCha20BytesSpanV1(xbytesview key,xbytesview nonce,
    xbytesview data,int64_t counter,int64_t size)
{
    if (!xl6BufferSpanInput(key,-1,&key) || !xl6BufferSpanInput(nonce,-1,&nonce) ||
        !xl6BufferSpanInput(data,size,&data)) return NULL;
    return xl6CryptoChaCha20Crypt(key,nonce,data,counter);
}
