#include "online_checkpoint_peer.h"

bool xmqttTestFailCheckpointAdmission(XL6XmqttStoreWriter* writer, const mqttExampleCompactConfig* config,
    XL6XmqttCheckpointCommit* output)
{
    if (!xrtMemDebugFailAfter(0)) return false;
    xmqttjournaladmission status = xl6XmqttStoreWriterCheckpoint(writer, config, output, -1);
    bool injected = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    return injected && status == XMQTT_JWORK_ERROR;
}

static bool countReferences(const void* data, size_t* count)
{
    *count = *(const size_t*)data;
    return true;
}

static bool traceReferences(const void* data, xrtownershipvisitor visit, void* context)
{
    (void)data;
    (void)visit;
    (void)context;
    return true;
}

static bool holdReference(const void* data)
{
    ++*(size_t*)data;
    return true;
}

static bool dropReference(const void* data)
{
    --*(size_t*)data;
    return true;
}

static xmqttjournalstatus unusedApply(XL6XmqttCheckpointCut* cut, uint64 total, uint64 payload, uint64 user, void* data)
{
    (void)cut;
    (void)total;
    (void)payload;
    (void)user;
    (void)data;
    return XMQTT_JOURNAL_EMPTY;
}

bool xmqttTestFailCheckpointCallbackAdmission(XL6XmqttStoreWriter* writer, XL6XmqttCheckpointCommit* output,
    uint64 budget)
{
    static const xrtownershipops ops = {countReferences, traceReferences};
    size_t references = 1;
    const XL6XmqttCheckpointOwner owner = {{&references, &ops}, holdReference, dropReference};
    if (!xrtMemDebugFailAfter(budget)) return false;
    xmqttjournaladmission status = xl6XmqttStoreWriterCheckpointWith(writer, 1024, 16, 0, unusedApply, NULL,
        &owner, output, -1);
    bool injected = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    // If an unexpected admission is accepted, the stack owner must outlive it.
    if (status == XMQTT_JWORK_ACCEPTED) {
        if (xl6XmqttCheckpointWaitFor(output, -1) != XWAIT_OK) abort();
        if (!xl6XmqttStoreWriterStop(writer) || xl6XmqttStoreWriterWaitFor(writer, -1) != XWAIT_OK) abort();
    }
    return injected && status == XMQTT_JWORK_ERROR && references == 1;
}
