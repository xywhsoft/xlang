#ifndef XL6_XMQTT_ONLINE_CHECKPOINT_INTERNAL_H
#define XL6_XMQTT_ONLINE_CHECKPOINT_INTERNAL_H

#include "xlang_xmqtt_online_checkpoint.h"
#include "xmqtt_worker_internal.h"
#include "xmqtt_journal_internal.h"

struct XL6XmqttCheckpointCommit {
    XL6XmqttCommit result;
};

typedef struct XL6XmqttCheckpointCall {
    xfuturewatch watch;
    struct XL6XmqttCheckpointCall* deferredNext;
    XL6XmqttCheckpointOwner owner;
    XL6XmqttCheckpointApply apply;
    void* data;
    mqttExampleJournalSlot* selector;
    xlir_fs_file** currentFile;
    xlir_fs_file** retiredFile;
} XL6XmqttCheckpointCall;

XL6XmqttCheckpointCall* xl6XmqttCheckpointHold(XL6XmqttCheckpointApply apply, void* data,
    const XL6XmqttCheckpointOwner* owner);
void xl6XmqttCheckpointRelease(void* data);
xfuturewatchresult xl6XmqttCheckpointWatch(XL6XmqttCheckpointCall* call, xfuture* future);
xmqttjournalstatus xl6XmqttCheckpointApplyCut(xmqttstorecheckpointcut* cut, uint64 currentBytes,
    uint64 currentDataBytes, void* data, uint64 user);

#endif
