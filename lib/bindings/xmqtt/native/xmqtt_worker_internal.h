#ifndef XL6_XMQTT_WORKER_INTERNAL_H
#define XL6_XMQTT_WORKER_INTERNAL_H

#include "xlang_xmqtt_worker.h"

struct XL6XmqttJournalPool {
    bool active;
    xtaskpool* native;
    size_t refs;
};

struct XL6XmqttCommit {
    bool active;
    xfuture* future;
    xerror* admissionError;
    bool rejectedWithError;
};

bool xl6XmqttCallScopeBegin(void* raw, void* storage);
bool xl6XmqttCallScopeEnd(void* storage);
bool xl6XmqttCallScopeBusy(const void* raw);
bool xl6XmqttCallScopeAllowsClose(void* raw);
bool xl6XmqttJournalPoolRelease(void* raw);
xmqttjournaladmission xl6XmqttCommitFinishAdmission(XL6XmqttCommit* slot, xerror* saved,
    xmqttjournaladmission status, xfuture* future);
const void* xl6XmqttCommitResolved(const XL6XmqttCommit* slot);

#endif
