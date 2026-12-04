#include "store_writer_reference.h"

static uint8 batches[49][256];
static size_t lengths[49];
static xtaskpool* pool;
static xmqttstorewrite* writer;
static xfuture* future;

bool xmqttBenchWriterInputs(void)
{
    xmqttstoredeltaconfig config;
    if (!xmqttStoreDeltaConfigInit(&config)) return false;
    xmqttstoredelta opening[] = {
        {.Type = XMQTT_STORE_BIND, .Epoch = 1, .WallMilliseconds = 1000, .Data = XRT_BYTES_LITERAL("bench-writer")},
        {.Type = XMQTT_STORE_OPEN, .Flags = XMQTT_STORE_DELTA_CLEAN_START, .Expiry = 60, .Epoch = 1, .WallMilliseconds = 1001},
    };
    if (xmqttStoreDeltaWrite(&config, opening, 2, NULL, 0, batches[0], sizeof(batches[0]), &lengths[0]) !=
            XMQTT_STORE_DELTA_DONE) return false;
    static const uint8 wire[] = {0x30, 5, 0, 1, 't', 0, 'x'};
    for (size_t i = 1; i < sizeof(batches) / sizeof(*batches); ++i) {
        xmqttstoredelta delivery = {.Type = XMQTT_STORE_IN_ACCEPT, .Epoch = 1, .Key = i, .Data = {wire, sizeof(wire)}};
        if (xmqttStoreDeltaWrite(&config, &delivery, 1, NULL, 0, batches[i], sizeof(batches[i]), &lengths[i]) !=
                XMQTT_STORE_DELTA_DONE) return false;
    }
    return true;
}

xbytesview xmqttBenchWriterInput(int index) { return (xbytesview){batches[index], lengths[index]}; }

bool xmqttBenchWriterOpen(void* file)
{
    xtaskpoolconfig taskConfig = {.Threads = 1, .QueueLimit = 16};
    xmqttjournalconfig journalConfig;
    xmqttstorestateconfig recovery;
    xmqttstorewriteconfig config;
    if (!xmqttJournalConfigInit(&journalConfig) || !xmqttStoreStateConfigInit(&recovery) ||
        !xmqttStoreWriteConfigInit(&config)) return false;
    journalConfig.Generation = 1;
    journalConfig.PayloadSchema = XMQTT_STORE_DELTA_SCHEMA;
    journalConfig.Binding = XRT_BYTES_LITERAL("bench/writer");
    recovery.Generation = journalConfig.Generation;
    recovery.Binding = journalConfig.Binding;
    recovery.ClientId = XRT_STR_LITERAL("bench-writer");
    recovery.WallMilliseconds = 1000;
    pool = xrtTaskPoolCreate(&taskConfig);
    if (!pool) return false;
    xmqttjournal* journal = NULL;
    xmqttstorestate* state = NULL;
    if (xmqttJournalCreate(file, &journalConfig, &journal) == XMQTT_JOURNAL_DONE &&
        xmqttStoreStateRecover(journal, &recovery, &state) == XMQTT_STORE_DONE &&
        xmqttStoreWriteCreate(pool, journal, state, &config, &writer)) return true;
    xmqttStoreStateDestroy(state);
    if (journal) xmqttJournalDestroy(journal);
    xrtTaskPoolDestroy(pool);
    pool = NULL;
    return false;
}

static bool append(int index)
{
    xfuture* next = NULL;
    if (xmqttStoreWriteAppendAsync(writer, xmqttBenchWriterInput(index), 5000, &next) != XMQTT_JWORK_ACCEPTED) return false;
    xrtFutureDestroy(future);
    future = next;
    xfutureresult result;
    if (xrtFutureWaitFor(future, 5000) != XWAIT_OK || !xrtFutureResult(future, &result) ||
        result.State != XFUTURE_RESOLVED || !result.Value) return false;
    const xmqttcommitresult* commit = result.Value;
    return commit->Status == XMQTT_COMMIT_OK && commit->Effect == XMQTT_JOURNAL_COMMITTED &&
        commit->Sequence == (uint64)index + 1;
}

bool xmqttBenchWriterSeed(void) { return append(0); }

bool xmqttBenchWriterAppend(int count)
{
    for (int i = 1; i <= count; ++i) if (!append(i)) return false;
    return true;
}

bool xmqttBenchWriterRead(int count, uint64 key)
{
    uint8 buffer[16];
    for (int i = 0; i < count; ++i) {
        size_t bytes;
        xmqttstoreview view;
        if (xmqttStoreWriteRead(writer, key, buffer, sizeof(buffer), &view, &bytes) != XMQTT_STORE_DONE ||
            view.Key != key || bytes != 7 || buffer[6] != 'x') return false;
    }
    return true;
}

bool xmqttBenchWriterClose(void)
{
    if (!xmqttStoreWriteClose(writer) || xmqttStoreWriteWaitFor(writer, 5000) != XWAIT_OK ||
        !xmqttStoreWriteDestroy(writer) || !xrtTaskPoolDestroy(pool)) return false;
    xrtFutureDestroy(future);
    future = NULL;
    writer = NULL;
    pool = NULL;
    return true;
}
