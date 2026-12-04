#include "xlang_xmqtt_store_session.h"
#include "xmqtt_session_internal.h"
#include "xmqtt_store_state_internal.h"

struct XL6XmqttStoreSessionRestore {
    xerror* error;
    xmqttsessionstatus status;
    bool hasStatus, failed, active;
};

static bool errorState(cstr text)
{
    xrtSetErrorInfo(XERR_STATE, "xlang.xmqtt.store_session", 1, text);
    return false;
}

static bool allowClose(void* raw)
{
    const XL6XmqttStoreSessionRestore* restore = raw;
    return !restore->active || errorState("MQTT store Session restore is active");
}

void xl6XmqttStoreSessionRestoreRollback(XL6XmqttStoreSessionRestore* restore)
{
    xrtErrorFree(restore->error);
    xrtFree(restore);
}

static bool destroy(void* raw)
{
    xl6XmqttStoreSessionRestoreRollback(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttStoreSessionRestorePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.store_session_restore", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroy, .RequestClose = allowClose
};

int xl6XmqttStoreSessionDefaults(XL6XmqttStoreSessionConfig* output)
{
    xmqttstoresessionconfig config;
    if (!xmqttStoreSessionConfigInit(&config)) return 0;
    *output = (XL6XmqttStoreSessionConfig){config.Size, config.Generation, config.MonotonicTime,
        config.WallMilliseconds, config.MaxScratchBytes};
    return 1;
}

int xl6XmqttStoreSessionRestoreOpen(XL6XmqttStoreSessionRestore** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

static bool begin(XL6XmqttStoreSessionRestore* restore, xerror** previous)
{
    if (!allowClose(restore)) return false;
    restore->active = true;
    *previous = xrtTakeError();
    return true;
}

static int finish(XL6XmqttStoreSessionRestore* restore, xerror* previous, xmqttsessionstatus status,
    XL6XmqttSession* value, XL6XmqttSession** output)
{
    if (status == XMQTT_SESSION_DONE || status == XMQTT_SESSION_RESET) *output = value;
    else {
        xrtFree(value);
        *output = NULL;
    }
    xerror* current = NULL;
    if (!xrtTrySwapErrorTake(previous, &current)) {
        current = xrtTakeError();
        xrtSetErrorTake(previous);
    }
    xrtErrorFree(restore->error);
    restore->error = current;
    restore->status = status;
    restore->hasStatus = true;
    restore->failed = status < 0;
    restore->active = false;
    return 0;
}

static xmqttstoresessionconfig nativeConfig(const XL6XmqttStoreSessionConfig* config, xbytesview binding)
{
    return (xmqttstoresessionconfig){config->Size, binding, config->Generation, config->MonotonicTime,
        config->WallMilliseconds, config->MaxScratchBytes};
}

int xl6XmqttStoreSessionRestore(XL6XmqttStoreSessionRestore* restore, XL6XmqttStoreState* state,
    const XL6XmqttSessionConfig* sessionConfig, xbytesview clientId, const XL6XmqttStoreSessionConfig* config,
    xbytesview binding, XL6XmqttSession** output)
{
    xerror* previous;
    if (!begin(restore, &previous)) return -1;
    const xmqttstorestate* native = xl6XmqttStoreStateReadBegin(state);
    if (!native) return finish(restore, previous, XMQTT_SESSION_STATE_ERROR, NULL, output);
    XL6XmqttSession* value = xl6XmqttSessionAllocate();
    xmqttsessionstatus status = XMQTT_SESSION_ERROR;
    if (value) {
        xmqttsessionconfig session = xl6XmqttSessionNativeConfig(sessionConfig, clientId);
        xmqttstoresessionconfig prepared = nativeConfig(config, binding);
        status = xmqttStoreSessionRestore(native, &session, &prepared, &value->native);
    }
    xl6XmqttStoreStateReadEnd(state);
    return finish(restore, previous, status, value, output);
}

int xl6XmqttStoreSessionRestoreAssigned(XL6XmqttStoreSessionRestore* restore, XL6XmqttStoreState* state,
    const XL6XmqttSessionConfig* sessionConfig, const XL6XmqttStoreSessionConfig* config, xbytesview binding,
    XL6XmqttSession** output)
{
    xerror* previous;
    if (!begin(restore, &previous)) return -1;
    const xmqttstorestate* native = xl6XmqttStoreStateReadBegin(state);
    if (!native) return finish(restore, previous, XMQTT_SESSION_STATE_ERROR, NULL, output);
    XL6XmqttSession* value = xl6XmqttSessionAllocate();
    xmqttsessionstatus status = XMQTT_SESSION_ERROR;
    if (value) {
        xmqttsessionconfig session = xl6XmqttSessionNativeConfig(sessionConfig, (xbytesview){0});
        xmqttstoresessionconfig prepared = nativeConfig(config, binding);
        status = xmqttStoreSessionRestoreAssigned(native, &session, &prepared, &value->native);
    }
    xl6XmqttStoreStateReadEnd(state);
    return finish(restore, previous, status, value, output);
}

int xl6XmqttStoreSessionRestoreStatus(const XL6XmqttStoreSessionRestore* restore, int* output)
{
    if (!restore->hasStatus) return errorState("MQTT store Session restore has no completed attempt");
    *output = restore->status;
    return 1;
}

bool xl6XmqttStoreSessionRestoreRaiseError(XL6XmqttStoreSessionRestore* restore)
{
    if (!allowClose(restore)) return false;
    xerror* error = restore->error;
    bool failed = restore->failed;
    restore->error = NULL;
    restore->failed = false;
    if (error) xrtSetErrorTake(error);
    return !failed;
}
