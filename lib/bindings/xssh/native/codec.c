#include "xlang_xssh_codec.h"

static bool beginState(void* raw, void* scope)
{
    bool* active = raw;
    if (*active) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    *active = true;
    *(bool**)scope = active;
    return true;
}

static bool endState(void* scope)
{
    **(bool**)scope = false;
    return true;
}

static bool busyState(const void* raw) { return *(const bool*)raw; }

int xl6SshCipherOpen(XL6SshCipher** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    if (!*output) return -1;
    return 0;
}

void xl6SshCipherDrop(XL6SshCipher* state)
{
    if (!state) return;
    xl6SshCipherClear(state);
    xrtFree(state);
}

static bool destroyCipher(void* raw)
{
    xl6SshCipherDrop(raw);
    return true;
}

int xl6SshCodecOpen(XL6SshCodec** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    if (!*output) return -1;
    if (xrtSshPacketCodecInit(&(*output)->value, 0) != XSSH_OK) {
        xl6SshCodecDrop(*output);
        *output = NULL;
        return -1;
    }
    return 0;
}

void xl6SshCodecDrop(XL6SshCodec* state)
{
    if (!state) return;
    xl6SshCodecClear(state);
    xrtFree(state);
}

static bool destroyCodec(void* raw)
{
    xl6SshCodecDrop(raw);
    return true;
}

/* Drop frees the guard itself. Normal calls pin it through endState, but
 * finalization must not open another scope whose end would touch freed memory. */
const XL6_ForeignViewDescriptorV1 xl6SshCipherPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.cipher", .watchAlignment = 1,
    .callBytes = sizeof(bool*), .callAlignment = _Alignof(bool*),
    .CallBegin = beginState, .CallEnd = endState, .Busy = busyState,
    .Destroy = destroyCipher, .DestroyUnadopted = destroyCipher,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE
};

const XL6_ForeignViewDescriptorV1 xl6SshCodecPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.codec", .watchAlignment = 1,
    .callBytes = sizeof(bool*), .callAlignment = _Alignof(bool*),
    .CallBegin = beginState, .CallEnd = endState, .Busy = busyState,
    .Destroy = destroyCodec, .DestroyUnadopted = destroyCodec,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE
};
