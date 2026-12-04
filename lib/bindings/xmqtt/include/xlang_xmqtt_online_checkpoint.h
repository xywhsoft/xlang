#ifndef XLANG_XMQTT_ONLINE_CHECKPOINT_H
#define XLANG_XMQTT_ONLINE_CHECKPOINT_H

#include "xlang_xmqtt_store_slot.h"
#include "xlang_xmqtt_store_writer.h"

typedef struct XL6XmqttCheckpointCommit XL6XmqttCheckpointCommit;

typedef struct XL6XmqttCheckpointResult {
    xmqttcommitstatus Status;
    xmqttjournalstatus StorageStatus;
    xmqttjournaleffect Effect;
    uint64 PreviousGeneration, Generation, Sequence, PreviousBytes, Bytes;
    bool HasCause;
} XL6XmqttCheckpointResult;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttCheckpointPolicy;

int xl6XmqttCheckpointDefaults(mqttExampleCompactConfig* config);
int xl6XmqttCheckpointAllocate(XL6XmqttCheckpointCommit** output);
void xl6XmqttCheckpointRollback(XL6XmqttCheckpointCommit* slot);
xmqttjournaladmission xl6XmqttStoreWriterCheckpoint(XL6XmqttStoreWriter* writer, const mqttExampleCompactConfig* config,
    XL6XmqttCheckpointCommit* slot, int64 timeout);
bool xl6XmqttCheckpointClear(XL6XmqttCheckpointCommit* slot);
bool xl6XmqttCheckpointRetainInto(XL6XmqttCheckpointCommit* slot, XL6XmqttCheckpointCommit* output);
bool xl6XmqttCheckpointCancel(XL6XmqttCheckpointCommit* slot);
xwaitresult xl6XmqttCheckpointWaitFor(XL6XmqttCheckpointCommit* slot, int64 timeout);
int xl6XmqttCheckpointPoll(XL6XmqttCheckpointCommit* slot, XL6XmqttCheckpointResult* result);
bool xl6XmqttCheckpointRaiseCause(XL6XmqttCheckpointCommit* slot);
bool xl6XmqttCheckpointRaiseAdmissionError(XL6XmqttCheckpointCommit* slot);

#endif
