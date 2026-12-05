#ifndef XL6_XMQTT_SESSION_INTERNAL_H
#define XL6_XMQTT_SESSION_INTERNAL_H

#include "xlang_xmqtt_session_image.h"

struct XL6XmqttSession {
    xmqttsession* native;
    xatomic32 busy, clientBorrowed, identityReads;
    xerror* error;
    bool failed, closing;
};

XL6XmqttSession* xl6XmqttSessionAllocate(void);
xmqttsession* xl6XmqttSessionClaimClient(XL6XmqttSession* value);
void xl6XmqttSessionReleaseClient(XL6XmqttSession* value);
xmqttsession* xl6XmqttSessionTransferBegin(XL6XmqttSession* value);
void xl6XmqttSessionTransferFinish(XL6XmqttSession* value, bool consumed);
xmqttsessionconfig xl6XmqttSessionNativeConfig(const XL6XmqttSessionConfig* config, xbytesview clientId);

static inline xmqttsessionimageconfig xl6XmqttSessionImageNativeConfig(
    const XL6XmqttSessionImageConfig* config, xbytesview binding)
{
    return (xmqttsessionimageconfig){config->Size, binding, config->MonotonicTime,
        config->WallMilliseconds, config->MaxBytes};
}

#endif
