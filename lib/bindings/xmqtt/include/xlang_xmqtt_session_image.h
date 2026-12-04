#ifndef XLANG_XMQTT_SESSION_IMAGE_H
#define XLANG_XMQTT_SESSION_IMAGE_H

#include "xlang_xmqtt_session.h"

typedef struct XL6XmqttSessionImageRestore XL6XmqttSessionImageRestore;

typedef struct XL6XmqttSessionImageConfig {
    size_t Size;
    double MonotonicTime;
    uint64 WallMilliseconds;
    size_t MaxBytes;
} XL6XmqttSessionImageConfig;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttSessionImageRestorePolicy;

int xl6XmqttSessionImageDefaults(XL6XmqttSessionImageConfig* output);
int xl6XmqttSessionMeasureImage(XL6XmqttSession* value, const XL6XmqttSessionImageConfig* config, xbytesview binding, size_t* bytes);
int xl6XmqttSessionWriteImage(XL6XmqttSession* value, const XL6XmqttSessionImageConfig* config, xbytesview binding,
    void* buffer, size_t capacity, size_t* bytes);
int xl6XmqttSessionImageRestoreOpen(XL6XmqttSessionImageRestore** output);
void xl6XmqttSessionImageRestoreRollback(XL6XmqttSessionImageRestore* value);
int xl6XmqttSessionRestoreImage(XL6XmqttSessionImageRestore* restore,
    const XL6XmqttSessionConfig* sessionConfig, xbytesview clientId, const XL6XmqttSessionImageConfig* config,
    xbytesview binding, xbytesview image, XL6XmqttSession** output);
int xl6XmqttSessionRestoreAssignedImage(XL6XmqttSessionImageRestore* restore,
    const XL6XmqttSessionConfig* sessionConfig, const XL6XmqttSessionImageConfig* config,
    xbytesview binding, xbytesview image, XL6XmqttSession** output);
int xl6XmqttSessionImageRestoreStatus(const XL6XmqttSessionImageRestore* restore, int* status);
bool xl6XmqttSessionImageRestoreRaiseError(XL6XmqttSessionImageRestore* restore);

#endif
