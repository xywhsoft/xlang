#include "xlang_xrudp_cipher.h"

void xl6RudpCipherDrop(XL6RudpCipher* cipher)
{
    xrtRudpCipherDestroy(cipher->Native);
    cipher->Native = NULL;
}

static bool dropCipher(void* raw)
{
    xl6RudpCipherDrop(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpCipherPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.cipher",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropCipher, .DestroyUnadopted = dropCipher
};
