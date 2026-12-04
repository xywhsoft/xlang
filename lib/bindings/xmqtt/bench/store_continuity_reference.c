#include "store_continuity_reference.h"
#include "store_continuity_peer.h"

static xmqttjournalconfig journal;
static xmqttstorestateconfig recovery;
static xmqttsessionconfig session;
static xmqttstoresessionconfig importConfig;
static xmqttstorestate* state;
static xmqttstorecheckpoint* checkpoint;

void xmqttBenchContinuityClose(void)
{
    xmqttStoreStateDestroy(state);
    xmqttStoreCheckpointDestroy(checkpoint);
    state = NULL;
    checkpoint = NULL;
}

static bool capture(void* file, xmqttstorecheckpoint** output)
{
    xmqttjournal* reader = NULL;
    if (xmqttJournalOpen(file, &journal, &reader) != XMQTT_JOURNAL_DONE) return false;
    bool ok = xmqttStoreCheckpointRecover(reader, &recovery, output) == XMQTT_STORE_DONE;
    return xmqttJournalDestroy(reader) && ok;
}

bool xmqttBenchContinuityOpen(void* file)
{
    if (!xmqttTestWriteContinuityFixture(file) || !xmqttJournalConfigInit(&journal) ||
        !xmqttStoreStateConfigInit(&recovery) || !xmqttSessionConfigInit(&session) ||
        !xmqttStoreSessionConfigInit(&importConfig)) return false;
    journal.Binding = XRT_BYTES_LITERAL("bench/continuity");
    journal.Generation = 1;
    journal.PayloadSchema = XMQTT_STORE_DELTA_SCHEMA;
    recovery.Binding = journal.Binding;
    recovery.Generation = journal.Generation;
    recovery.WallMilliseconds = 1003;
    recovery.ClientId = XRT_STR_LITERAL("bench-reader");
    session.ClientId = recovery.ClientId;
    importConfig.Binding = journal.Binding;
    importConfig.Generation = journal.Generation;
    importConfig.WallMilliseconds = 1004;
    xmqttjournal* reader = NULL;
    if (xmqttJournalOpen(file, &journal, &reader) != XMQTT_JOURNAL_DONE) return false;
    bool ok = xmqttStoreStateRecover(reader, &recovery, &state) == XMQTT_STORE_DONE;
    if (xmqttJournalDestroy(reader) && ok && capture(file, &checkpoint)) return true;
    xmqttBenchContinuityClose();
    return false;
}

bool xmqttBenchContinuitySession(int count)
{
    for (int i = 0; i < count; ++i) {
        xmqttsession* restored = NULL;
        if (xmqttStoreSessionRestore(state, &session, &importConfig, &restored) != XMQTT_SESSION_DONE) return false;
        xmqttsessioninfo info;
        bool ok = xmqttSessionInfo(restored, &info) && info.ActiveOutgoing == 1;
        if (!xmqttSessionDestroy(restored) || !ok) return false;
    }
    return true;
}

bool xmqttBenchContinuityCapture(void* file, int count)
{
    for (int i = 0; i < count; ++i) {
        xmqttstorecheckpoint* value = NULL;
        bool ok = capture(file, &value);
        xmqttStoreCheckpointDestroy(value);
        if (!ok) return false;
    }
    return true;
}

bool xmqttBenchContinuityWrite(void* file)
{
    xmqttjournal* target = NULL;
    xmqttjournalconfig config = journal;
    config.Generation = 2;
    if (xmqttJournalCreate(file, &config, &target) != XMQTT_JOURNAL_DONE) return false;
    xmqttjournalinfo info;
    bool ok = xmqttStoreCheckpointWrite(checkpoint, target, 4096) == XMQTT_JOURNAL_DONE &&
        xmqttJournalInfo(target, &info) && info.Sequence == 2;
    return xmqttJournalDestroy(target) && ok;
}
