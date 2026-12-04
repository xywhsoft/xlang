#include "xmqtt_session_internal.h"

struct XL6XmqttSessionImageRestore {
    xerror* error;
    xmqttsessionstatus status;
    bool hasStatus, failed, active;
};

static bool allowClose(void* raw)
{
    const XL6XmqttSessionImageRestore* restore = raw;
    if (!restore->active) return true;
    xrtSetErrorInfo(XERR_STATE, "xrt.mqtt.image", 6101 - XMQTT_SESSION_STATE_ERROR, "MQTT image restore is active");
    return false;
}

void xl6XmqttSessionImageRestoreRollback(XL6XmqttSessionImageRestore* value)
{
    xrtErrorFree(value->error);
    xrtFree(value);
}

static bool destroy(void* raw)
{
    xl6XmqttSessionImageRestoreRollback(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttSessionImageRestorePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.session_image_restore", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroy, .RequestClose = allowClose
};

int xl6XmqttSessionImageDefaults(XL6XmqttSessionImageConfig* output)
{
    xmqttsessionimageconfig defaults;
    if (!xmqttSessionImageConfigInit(&defaults)) return 0;
    *output = (XL6XmqttSessionImageConfig){defaults.Size, defaults.MonotonicTime, defaults.WallMilliseconds,
        defaults.MaxBytes};
    return 1;
}

int xl6XmqttSessionImageRestoreOpen(XL6XmqttSessionImageRestore** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

static bool begin(XL6XmqttSessionImageRestore* restore, xerror** previous)
{
    if (!allowClose(restore)) return false;
    restore->active = true;
    *previous = xrtTakeError();
    return true;
}

static int finish(XL6XmqttSessionImageRestore* restore, xerror* previous, xmqttsessionstatus status,
    XL6XmqttSession* value, XL6XmqttSession** output)
{
    if (status == XMQTT_SESSION_DONE || status == XMQTT_SESSION_RESET) *output = value;
    else {
        xrtFree(value);
        *output = NULL;
    }
    xrtErrorFree(restore->error);
    restore->error = xrtTakeError();
    restore->status = status;
    restore->hasStatus = true;
    restore->failed = status < XMQTT_SESSION_EMPTY;
    xrtSetErrorTake(previous);
    restore->active = false;
    /* The nullable factory reserves the managed owner before native restore.
     * The report carries MQTT statuses independently of factory admission. */
    return 0;
}

int xl6XmqttSessionRestoreImage(XL6XmqttSessionImageRestore* restore,
    const XL6XmqttSessionConfig* sessionConfig, xbytesview clientId, const XL6XmqttSessionImageConfig* config,
    xbytesview binding, xbytesview image, XL6XmqttSession** output)
{
    xerror* previous;
    if (!begin(restore, &previous)) return -1;
    XL6XmqttSession* value = xl6XmqttSessionAllocate();
    xmqttsessionstatus status = XMQTT_SESSION_ERROR;
    if (value) {
        xmqttsessionconfig session = xl6XmqttSessionNativeConfig(sessionConfig, clientId);
        xmqttsessionimageconfig prepared = xl6XmqttSessionImageNativeConfig(config, binding);
        status = xmqttSessionImageRestore(&session, &prepared, image, &value->native);
    }
    return finish(restore, previous, status, value, output);
}

int xl6XmqttSessionRestoreAssignedImage(XL6XmqttSessionImageRestore* restore,
    const XL6XmqttSessionConfig* sessionConfig, const XL6XmqttSessionImageConfig* config,
    xbytesview binding, xbytesview image, XL6XmqttSession** output)
{
    xerror* previous;
    if (!begin(restore, &previous)) return -1;
    XL6XmqttSession* value = xl6XmqttSessionAllocate();
    xmqttsessionstatus status = XMQTT_SESSION_ERROR;
    if (value) {
        xmqttsessionconfig session = xl6XmqttSessionNativeConfig(sessionConfig, (xbytesview){0});
        xmqttsessionimageconfig prepared = xl6XmqttSessionImageNativeConfig(config, binding);
        status = xmqttSessionImageRestoreAssigned(&session, &prepared, image, &value->native);
    }
    return finish(restore, previous, status, value, output);
}

int xl6XmqttSessionImageRestoreStatus(const XL6XmqttSessionImageRestore* restore, int* status)
{
    if (!restore->hasStatus) {
        xrtSetErrorInfo(XERR_STATE, "xrt.mqtt.image", 6101 - XMQTT_SESSION_STATE_ERROR, "no completed MQTT image restore");
        return 0;
    }
    *status = restore->status;
    return 1;
}

bool xl6XmqttSessionImageRestoreRaiseError(XL6XmqttSessionImageRestore* restore)
{
    if (!allowClose(restore)) return false;
    xerror* error = restore->error;
    bool failed = restore->failed;
    restore->error = NULL;
    restore->failed = false;
    if (error) xrtSetErrorTake(error);
    return !failed;
}
