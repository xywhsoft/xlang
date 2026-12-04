#ifndef XLANG_XMQTT_ONLINE_CHECKPOINT_H
#define XLANG_XMQTT_ONLINE_CHECKPOINT_H

#include "xlang_xmqtt_store_slot.h"
#include "xlang_xmqtt_store_writer.h"

typedef struct XL6XmqttCheckpointCommit XL6XmqttCheckpointCommit;
typedef struct XL6XmqttCheckpointCut XL6XmqttCheckpointCut;
typedef struct XL6XmqttCheckpointPreparation XL6XmqttCheckpointPreparation;
typedef struct XL6XmqttCheckpointSelection XL6XmqttCheckpointSelection;

typedef struct XL6XmqttCheckpointOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6XmqttCheckpointOwner;

typedef xmqttjournalstatus (*XL6XmqttCheckpointApply)(XL6XmqttCheckpointCut*, uint64, uint64, uint64, void*);
typedef xmqttjournalstatus (*XL6XmqttCheckpointPrepare)(XL6XmqttCheckpointPreparation*, uint64, void*);
typedef xmqttjournalstatus (*XL6XmqttCheckpointSelect)(XL6XmqttCheckpointSelection*, uint64, void*);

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
xmqttjournaladmission xl6XmqttStoreWriterCheckpointWith(XL6XmqttStoreWriter* writer, size_t scratch,
    size_t entries, uint64 user, XL6XmqttCheckpointApply apply, void* data, const XL6XmqttCheckpointOwner* owner,
    XL6XmqttCheckpointCommit* slot, int64 timeout);
xmqttjournalstatus xl6XmqttCheckpointMeasure(XL6XmqttCheckpointCut* cut, uint64* bytes);
xmqttjournalstatus xl6XmqttCheckpointStageSelected(XL6XmqttCheckpointCut* cut);
xmqttjournalstatus xl6XmqttCheckpointPublishSelected(XL6XmqttCheckpointCut* cut);
xmqttjournalstatus xl6XmqttCheckpointStage(XL6XmqttCheckpointCut* cut, XL6XmqttCheckpointPrepare prepare, void* data);
xmqttjournalstatus xl6XmqttCheckpointPublish(XL6XmqttCheckpointCut* cut, XL6XmqttCheckpointSelect select, void* data);
int xl6XmqttCheckpointCurrent(const XL6XmqttCheckpointPreparation* preparation, xmqttjournalinfo* output);
bool xl6XmqttCheckpointOpenCandidate(XL6XmqttCheckpointPreparation* preparation, xvalue* file,
    const XL6XmqttJournalConfig* config, xbytesview binding);
void xl6XmqttCheckpointFence(XL6XmqttCheckpointPreparation* preparation);
int xl6XmqttCheckpointCandidateInfo(const XL6XmqttCheckpointSelection* selection, xmqttjournalinfo* output);
void xl6XmqttCheckpointSetEffect(XL6XmqttCheckpointSelection* selection, xmqttjournaleffect effect);
bool xl6XmqttCheckpointClear(XL6XmqttCheckpointCommit* slot);
bool xl6XmqttCheckpointRetainInto(XL6XmqttCheckpointCommit* slot, XL6XmqttCheckpointCommit* output);
bool xl6XmqttCheckpointCancel(XL6XmqttCheckpointCommit* slot);
xwaitresult xl6XmqttCheckpointWaitFor(XL6XmqttCheckpointCommit* slot, int64 timeout);
int xl6XmqttCheckpointPoll(XL6XmqttCheckpointCommit* slot, XL6XmqttCheckpointResult* result);
bool xl6XmqttCheckpointRaiseCause(XL6XmqttCheckpointCommit* slot);
bool xl6XmqttCheckpointRaiseAdmissionError(XL6XmqttCheckpointCommit* slot);

#endif
