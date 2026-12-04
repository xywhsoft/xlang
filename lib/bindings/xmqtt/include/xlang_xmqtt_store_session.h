#ifndef XLANG_XMQTT_STORE_SESSION_H
#define XLANG_XMQTT_STORE_SESSION_H

#include "xlang_xmqtt_session.h"
#include "xlang_xmqtt_store_state.h"

typedef struct XL6XmqttStoreSessionRestore XL6XmqttStoreSessionRestore;

typedef struct XL6XmqttStoreSessionConfig {
    size_t Size;
    uint64 Generation;
    double MonotonicTime;
    uint64 WallMilliseconds;
    size_t MaxScratchBytes;
} XL6XmqttStoreSessionConfig;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttStoreSessionRestorePolicy;

int xl6XmqttStoreSessionDefaults(XL6XmqttStoreSessionConfig* output);
int xl6XmqttStoreSessionRestoreOpen(XL6XmqttStoreSessionRestore** output);
void xl6XmqttStoreSessionRestoreRollback(XL6XmqttStoreSessionRestore* restore);
int xl6XmqttStoreSessionRestore(XL6XmqttStoreSessionRestore* restore, const xmqttstorestate* state,
    const XL6XmqttSessionConfig* sessionConfig, xbytesview clientId, const XL6XmqttStoreSessionConfig* config,
    xbytesview binding, XL6XmqttSession** output);
int xl6XmqttStoreSessionRestoreAssigned(XL6XmqttStoreSessionRestore* restore, const xmqttstorestate* state,
    const XL6XmqttSessionConfig* sessionConfig, const XL6XmqttStoreSessionConfig* config, xbytesview binding,
    XL6XmqttSession** output);
int xl6XmqttStoreSessionRestoreStatus(const XL6XmqttStoreSessionRestore* restore, int* output);
bool xl6XmqttStoreSessionRestoreRaiseError(XL6XmqttStoreSessionRestore* restore);

#endif
