#include "store_continuity_peer.h"

static bool triggered;

bool xmqttTestWriteContinuityFixture(void* file)
{
    xmqttjournalconfig journal;
    xmqttstoredeltaconfig delta;
    if (!xmqttJournalConfigInit(&journal) || !xmqttStoreDeltaConfigInit(&delta)) return false;
    journal.Binding = XRT_BYTES_LITERAL("bench/continuity");
    journal.Generation = 1;
    journal.PayloadSchema = XMQTT_STORE_DELTA_SCHEMA;
    static const uint8 wire[] = {0x34, 7, 0, 1, 't', 0, 17, 0, 'x'};
    const xmqttstoredelta operations[] = {
        {.Type = XMQTT_STORE_BIND, .Epoch = 1, .WallMilliseconds = 1000, .Data = XRT_BYTES_LITERAL("bench-reader")},
        {.Type = XMQTT_STORE_OPEN, .Flags = XMQTT_STORE_DELTA_CLEAN_START, .Epoch = 1, .Expiry = 60, .WallMilliseconds = 1001},
        {.Type = XMQTT_STORE_OUT_PUT, .Flags = 3, .Epoch = 1, .Key = 1, .Identifier = 17, .Data = {wire, sizeof(wire)}},
        {.Type = XMQTT_STORE_OUT_PUBREL, .Epoch = 1, .Key = 1, .Identifier = 17},
        {.Type = XMQTT_STORE_END, .Epoch = 1, .Expiry = 60, .WallMilliseconds = 1002},
    };
    unsigned char batch[4096];
    xmqttproperty properties[4];
    size_t written;
    if (xmqttStoreDeltaWrite(&delta, operations, sizeof(operations) / sizeof(*operations), properties, 4,
            batch, sizeof(batch), &written) != XMQTT_STORE_DELTA_DONE) return false;
    xmqttjournal* writer = NULL;
    if (xmqttJournalCreate(file, &journal, &writer) != XMQTT_JOURNAL_DONE) return false;
    uint64 sequence = 0;
    bool committed = xmqttJournalAppend(writer, (xbytesview){batch, written}, &sequence) == XMQTT_JOURNAL_DONE;
    return xmqttJournalDestroy(writer) && committed && sequence == 1;
}

static int disarm(int result)
{
    triggered = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    return result;
}

bool xmqttTestContinuityOomTriggered(void) { return triggered; }

int xmqttTestStoreCheckpointOom(XL6XmqttStoreRecovery* recovery, XL6XmqttJournal* journal,
    const XL6XmqttStoreStateConfig* config, xbytesview binding, xbytesview clientId, uint64 budget,
    xmqttstorecheckpoint** output)
{
    if (!xrtMemDebugFailAfter(budget)) return -1;
    return disarm(xl6XmqttStoreCheckpointRecover(recovery, journal, config, binding, clientId, output));
}

int xmqttTestStoreCheckpointWriteOom(const xmqttstorecheckpoint* checkpoint, XL6XmqttJournal* destination,
    size_t maxScratch)
{
    if (!xrtMemDebugFailAfter(0)) return -1;
    return disarm(xl6XmqttStoreCheckpointWrite(checkpoint, destination, maxScratch));
}

int xmqttTestStoreSessionOom(XL6XmqttStoreSessionRestore* restore, const xmqttstorestate* state,
    const XL6XmqttSessionConfig* sessionConfig, xbytesview clientId, const XL6XmqttStoreSessionConfig* config,
    xbytesview binding, uint64 budget, XL6XmqttSession** output)
{
    if (!xrtMemDebugFailAfter(budget)) return -1;
    return disarm(xl6XmqttStoreSessionRestore(restore, state, sessionConfig, clientId, config, binding, output));
}
