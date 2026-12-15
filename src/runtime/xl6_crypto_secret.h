#ifndef XL6_CRYPTO_SECRET_H
#define XL6_CRYPTO_SECRET_H

static inline void xl6CryptoFreeSecret(void* data,size_t size)
{
    xerror* error=xrtTakeError();
    if (data) xrtSecureZero(data,size);
    xrtFree(data);xrtClearError();xrtSetErrorTake(error);
}

#endif
