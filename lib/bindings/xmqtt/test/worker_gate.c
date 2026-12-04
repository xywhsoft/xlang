#include "worker_gate.h"

static xatomic32 started, released;
static xfuture* blocker;

static xtaskoutcome hold(xcancel* cancel, ptr data, xtaskvalue* result)
{
    (void)cancel;
    (void)data;
    (void)result;
    double deadline = xrtTimer() + 15;
    xrtAtomic32Store(&started, 1, XMEMORY_RELEASE);
    while (!xrtAtomic32Load(&released, XMEMORY_ACQUIRE) && xrtTimer() < deadline) xrtSleep(1);
    return XTASK_SUCCESS;
}

bool xmqttTestReleasePool(void)
{
    if (!blocker) return false;
    xrtAtomic32Store(&released, 1, XMEMORY_RELEASE);
    bool ok = xrtFutureWaitFor(blocker, 5000) == XWAIT_OK;
    xrtFutureDestroy(blocker);
    blocker = NULL;
    return ok;
}

bool xmqttTestHoldPool(XL6XmqttJournalPool* pool)
{
    if (blocker) return false;
    xrtAtomic32Store(&started, 0, XMEMORY_RELEASE);
    xrtAtomic32Store(&released, 0, XMEMORY_RELEASE);
    blocker = xrtTaskSubmit(pool->native, hold, NULL, NULL);
    if (!blocker) return false;
    double deadline = xrtTimer() + 5;
    while (!xrtAtomic32Load(&started, XMEMORY_ACQUIRE)) {
        if (xrtTimer() >= deadline) {
            xmqttTestReleasePool();
            return false;
        }
        xrtSleep(1);
    }
    return true;
}

bool xmqttTestFailWorkerAttach(XL6XmqttWorker* worker, XL6XmqttJournalPool* pool, XL6XmqttJournal* journal,
    const xmqttjournalworkerconfig* config)
{
    if (!xrtMemDebugFailAfter(0)) return false;
    bool attached = xl6XmqttWorkerAttach(worker, pool, journal, config);
    bool injected = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    xrtClearError();
    return injected && !attached;
}

bool xmqttTestFailWorkerAdmission(XL6XmqttWorker* worker, xbytesview data, XL6XmqttCommit* commit)
{
    if (!xrtMemDebugFailAfter(0)) return false;
    xmqttjournaladmission status = xl6XmqttWorkerAppend(worker, data, commit, -1);
    bool injected = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    return injected && status == XMQTT_JWORK_ERROR;
}
