#include "xlang_xrudp_noise.h"

static bool dropNoise(void* raw)
{
    xrtRudpNoiseDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpNoisePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.noise", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropNoise
};

/* Only the callback variant owns a registration. The native API borrows
 * its context until Destroy and invokes the predicate on the owner thread. */
static bool authorizePeer(const unsigned char* key, void* raw)
{
    XL6RudpAuthorizedNoise* owner = raw;
    owner->InTrust = true;
    bool accepted = owner->Handler(key, XRUDP_KEY_SIZE, owner->User);
    owner->InTrust = false;
    return accepted;
}

static bool allowNoiseCall(void* raw)
{
    if (!((const XL6RudpAuthorizedNoise*)raw)->InTrust) return true;
    xrtSetErrorKind(XERR_STATE);
    return false;
}

static bool beginNoiseCall(void* raw, void* storage)
{
    (void)storage;
    return allowNoiseCall(raw);
}

static bool endNoiseCall(void* storage)
{
    (void)storage;
    return true;
}

static bool traceNoise(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6RudpAuthorizedNoise* owner = raw;
    return visit(owner->Owner.reference, context);
}

void xl6RudpAuthorizedNoiseDestroy(XL6RudpAuthorizedNoise* owner)
{
    if (!owner) return;
    xrtRudpNoiseDestroy(owner->Native);
    (void)owner->Owner.Drop(owner->Owner.reference.Data);
    xrtFree(owner);
}

static bool dropAuthorized(void* raw)
{
    xl6RudpAuthorizedNoiseDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpAuthorizedNoisePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.authorizedNoise", .watchAlignment = 1,
    .callBytes = sizeof(XL6RudpNoiseScope), .callAlignment = _Alignof(XL6RudpNoiseScope),
    .CallBegin = beginNoiseCall, .CallEnd = endNoiseCall, .RequestClose = allowNoiseCall,
    .TraceRaw = traceNoise, .Destroy = dropAuthorized,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY
};

static int withTrust(xrudpnoiseconfig* config, XL6RudpTrust handler, void* user,
                     const XL6RudpTrustOwner* callback, XL6RudpAuthorizedNoise** output)
{
    *output = NULL;
    if (!handler || !callback || !callback->Hold || !callback->Drop) return XRUDP_ARGUMENT;
    XL6RudpAuthorizedNoise* owner = xrtMalloc(sizeof(*owner));
    if (!owner) return XRUDP_NO_MEMORY;
    if (!callback->Hold(callback->reference.Data)) {
        xrtFree(owner);
        return XRUDP_NO_MEMORY;
    }
    *owner = (XL6RudpAuthorizedNoise){NULL, handler, user, *callback, false};
    config->Trust = authorizePeer;
    config->TrustContext = owner;
    xrudpresult result = xrtRudpNoiseCreate(config, &owner->Native);
    if (result != XRUDP_OK) xl6RudpAuthorizedNoiseDestroy(owner);
    else *output = owner;
    return result;
}

int xl6RudpNoiseWithTrust(unsigned int role, const void* secret, size_t size, const void* pin,
                          size_t pinSize, const void* prologue, size_t length, XL6RudpTrust handler,
                          void* user, const XL6RudpTrustOwner* callback, XL6RudpAuthorizedNoise** output)
{
    if (size != XRUDP_KEY_SIZE || pinSize != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT;
    xrudpnoiseconfig config = { (xrudprole)role, secret, pin, prologue, length, NULL, NULL };
    return withTrust(&config, handler, user, callback, output);
}

int xl6RudpNoiseResponder(const void* secret, size_t size, const void* prologue, size_t length,
                          XL6RudpTrust handler, void* user, const XL6RudpTrustOwner* callback,
                          XL6RudpAuthorizedNoise** output)
{
    if (size != XRUDP_KEY_SIZE) return XRUDP_ARGUMENT;
    xrudpnoiseconfig config = { XRUDP_RESPONDER, secret, NULL, prologue, length, NULL, NULL };
    return withTrust(&config, handler, user, callback, output);
}
