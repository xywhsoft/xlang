#ifndef XMQTT_TEST_WORKER_GATE_H
#define XMQTT_TEST_WORKER_GATE_H

#include "../native/xmqtt_worker_internal.h"

bool xmqttTestHoldPool(XL6XmqttJournalPool* pool);
bool xmqttTestReleasePool(void);
bool xmqttTestFailWorkerAttach(XL6XmqttWorker* worker, XL6XmqttJournalPool* pool, XL6XmqttJournal* journal,
    const xmqttjournalworkerconfig* config);
bool xmqttTestFailWorkerAdmission(XL6XmqttWorker* worker, xbytesview data, XL6XmqttCommit* commit);

#endif
