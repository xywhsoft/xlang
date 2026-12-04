#ifndef XL6_XMQTT_WORKER_H
#define XL6_XMQTT_WORKER_H

#include "xlang_xmqtt_journal.h"

typedef struct XL6XmqttJournalPool XL6XmqttJournalPool;
typedef struct XL6XmqttWorker XL6XmqttWorker;
typedef struct XL6XmqttCommit XL6XmqttCommit;

typedef struct XL6XmqttCallScope {
    bool* active;
} XL6XmqttCallScope;

typedef struct XL6XmqttCommitInfo {
    xmqttcommitstatus Status;
    xmqttjournalstatus AppendStatus;
    xmqttjournaleffect Effect;
    uint64 Sequence, AttemptSequence;
    bool AppendCalled;
    size_t DataSize;
    bool HasCause;
} XL6XmqttCommitInfo;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttJournalPoolPolicy, xl6XmqttWorkerPolicy, xl6XmqttCommitPolicy;

int xl6XmqttJournalPoolAllocate(XL6XmqttJournalPool** output);
void xl6XmqttJournalPoolRollback(XL6XmqttJournalPool* pool);
bool xl6XmqttJournalPoolStart(XL6XmqttJournalPool* pool, uint32 threads, size_t queueLimit, size_t stackSize);
bool xl6XmqttJournalPoolStop(XL6XmqttJournalPool* pool);
bool xl6XmqttJournalPoolCancel(XL6XmqttJournalPool* pool);
xwaitresult xl6XmqttJournalPoolWaitFor(XL6XmqttJournalPool* pool, int64 timeout);

int xl6XmqttWorkerDefaults(xmqttjournalworkerconfig* output);
int xl6XmqttWorkerAllocate(XL6XmqttWorker** output);
void xl6XmqttWorkerRollback(XL6XmqttWorker* worker);
bool xl6XmqttWorkerAttach(XL6XmqttWorker* worker, XL6XmqttJournalPool* pool, XL6XmqttJournal* journal,
    const xmqttjournalworkerconfig* config);
xmqttjournaladmission xl6XmqttWorkerAppend(XL6XmqttWorker* worker, xbytesview data, XL6XmqttCommit* slot,
    int64 timeout);
int xl6XmqttWorkerInfo(XL6XmqttWorker* worker, xmqttjournalworkerinfo* result);
bool xl6XmqttWorkerStop(XL6XmqttWorker* worker);
xwaitresult xl6XmqttWorkerWaitFor(XL6XmqttWorker* worker, int64 timeout);

int xl6XmqttCommitAllocate(XL6XmqttCommit** output);
void xl6XmqttCommitRollback(XL6XmqttCommit* value);
bool xl6XmqttCommitClear(XL6XmqttCommit* value);
bool xl6XmqttCommitRetainInto(XL6XmqttCommit* value, XL6XmqttCommit* output);
bool xl6XmqttCommitCancel(XL6XmqttCommit* value);
int xl6XmqttCommitState(XL6XmqttCommit* value, xfuturestate* result);
xwaitresult xl6XmqttCommitWaitFor(XL6XmqttCommit* value, int64 timeout);
int xl6XmqttCommitPoll(XL6XmqttCommit* value, XL6XmqttCommitInfo* result);
xvalue* xl6XmqttCommitCopyPayload(XL6XmqttCommit* value);
bool xl6XmqttCommitRaiseCause(XL6XmqttCommit* value);
bool xl6XmqttCommitRaiseAdmissionError(XL6XmqttCommit* value);

#endif
