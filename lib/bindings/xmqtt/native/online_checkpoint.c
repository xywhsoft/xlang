#include "xmqtt_online_checkpoint_internal.h"

int xl6XmqttCheckpointDefaults(mqttExampleCompactConfig* config)
{
    mqttExampleCompactConfigInit(config);
    return 1;
}

int xl6XmqttCheckpointAllocate(XL6XmqttCheckpointCommit** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6XmqttCheckpointRollback(XL6XmqttCheckpointCommit* slot) { xrtFree(slot); }

bool xl6XmqttCheckpointClear(XL6XmqttCheckpointCommit* slot) { return xl6XmqttCommitClear(&slot->result); }

static bool destroy(void* raw)
{
    xl6XmqttCheckpointClear(raw);
    xl6XmqttCheckpointRollback(raw);
    return true;
}

static bool callBegin(void* raw, void* storage)
{
    XL6XmqttCheckpointCommit* slot = raw;
    return xl6XmqttCallScopeBegin(&slot->result, storage);
}

static bool busy(const void* raw)
{
    const XL6XmqttCheckpointCommit* slot = raw;
    return xl6XmqttCallScopeBusy(&slot->result);
}

static bool allowClose(void* raw)
{
    XL6XmqttCheckpointCommit* slot = raw;
    return xl6XmqttCallScopeAllowsClose(&slot->result);
}

static bool trace(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    (void)visit;
    (void)context;
    const XL6XmqttCheckpointCommit* slot = raw;
    return !slot->result.future && !slot->result.admissionError;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttCheckpointPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.online_checkpoint", .watchAlignment = 1,
    .callBytes = sizeof(XL6XmqttCallScope), .callAlignment = _Alignof(XL6XmqttCallScope),
    .Destroy = destroy, .TraceRaw = trace, .CallBegin = callBegin, .CallEnd = xl6XmqttCallScopeEnd,
    .Busy = busy, .RequestClose = allowClose, .flags = XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE
};

bool xl6XmqttCheckpointRetainInto(XL6XmqttCheckpointCommit* slot, XL6XmqttCheckpointCommit* output)
{
    return xl6XmqttCommitRetainInto(&slot->result, &output->result);
}

bool xl6XmqttCheckpointCancel(XL6XmqttCheckpointCommit* slot) { return xl6XmqttCommitCancel(&slot->result); }

xwaitresult xl6XmqttCheckpointWaitFor(XL6XmqttCheckpointCommit* slot, int64 timeout)
{
    return xl6XmqttCommitWaitFor(&slot->result, timeout);
}

int xl6XmqttCheckpointPoll(XL6XmqttCheckpointCommit* slot, XL6XmqttCheckpointResult* result)
{
    if (!slot->result.future || xrtFutureState(slot->result.future) == XFUTURE_PENDING) return 0;
    const xmqttstorecheckpointresult* native = xl6XmqttCommitResolved(&slot->result);
    if (!native) return -1;
    *result = (XL6XmqttCheckpointResult){native->Status, native->StorageStatus, native->Effect,
        native->PreviousGeneration, native->Generation, native->Sequence, native->PreviousBytes, native->Bytes,
        native->Cause != NULL};
    return 1;
}

bool xl6XmqttCheckpointRaiseCause(XL6XmqttCheckpointCommit* slot)
{
    const xmqttstorecheckpointresult* result = xl6XmqttCommitResolved(&slot->result);
    if (!result) return false;
    if (!result->Cause) return true;
    xerror* error = xrtErrorRef(result->Cause);
    if (error) xrtSetErrorTake(error);
    return false;
}

bool xl6XmqttCheckpointRaiseAdmissionError(XL6XmqttCheckpointCommit* slot)
{
    return xl6XmqttCommitRaiseAdmissionError(&slot->result);
}
