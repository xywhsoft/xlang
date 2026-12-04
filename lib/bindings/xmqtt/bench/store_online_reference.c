#include "store_online_reference.h"

static uint8 openingBytes[256], emptyBytes[32];
static size_t openingSize, emptySize;
static xtaskpool* pool;
static mqttExampleJournalSlot* slot;
static xmqttstorewrite* writer;
static xfuture* future;

bool xmqttBenchOnlinePrepare(void)
{
    xmqttstoredeltaconfig config;
    if (!xmqttStoreDeltaConfigInit(&config)) return false;
    xmqttstoredelta opening[] = {
        {.Type = XMQTT_STORE_BIND, .Epoch = 1, .WallMilliseconds = 1000, .Data = XRT_BYTES_LITERAL("bench-online")},
        {.Type = XMQTT_STORE_OPEN, .Flags = XMQTT_STORE_DELTA_CLEAN_START, .Expiry = 60, .Epoch = 1, .WallMilliseconds = 1001}
    };
    return xmqttStoreDeltaWrite(&config, opening, 2, NULL, 0, openingBytes, sizeof(openingBytes), &openingSize) ==
            XMQTT_STORE_DELTA_DONE &&
        xmqttStoreDeltaWrite(&config, NULL, 0, NULL, 0, emptyBytes, sizeof(emptyBytes), &emptySize) == XMQTT_STORE_DELTA_DONE;
}

xbytesview xmqttBenchOnlineInput(bool empty)
{
    return empty ? (xbytesview){emptyBytes, emptySize} : (xbytesview){openingBytes, openingSize};
}

bool xmqttBenchOnlineOpen(void* control, void* first, void* second)
{
    xmqttjournalconfig jc;
    xmqttstorestateconfig rc;
    xmqttstorewriteconfig wc;
    if (!xmqttJournalConfigInit(&jc) || !xmqttStoreStateConfigInit(&rc) || !xmqttStoreWriteConfigInit(&wc)) return false;
    jc.Generation = 1;
    jc.PayloadSchema = XMQTT_STORE_DELTA_SCHEMA;
    jc.Binding = XRT_BYTES_LITERAL("bench/online");
    rc.Generation = 1;
    rc.Binding = jc.Binding;
    rc.ClientId = XRT_STR_LITERAL("bench-online");
    rc.WallMilliseconds = 1000;
    const mqttExampleJournalSlotFiles files = {control, {first, second}};
    const xtaskpoolconfig pc = {.Threads = 1, .QueueLimit = 8};
    xmqttjournal* child = NULL;
    xmqttstorestate* state = NULL;
    if (mqttExampleJournalSlotCreate(&files, &jc, &slot) == XMQTT_JOURNAL_DONE &&
        mqttExampleJournalSlotOpenCurrent(slot, &child) == XMQTT_JOURNAL_DONE &&
        xmqttStoreStateRecover(child, &rc, &state) == XMQTT_STORE_DONE &&
        (pool = xrtTaskPoolCreate(&pc)) && xmqttStoreWriteCreate(pool, child, state, &wc, &writer))
        return mqttExampleJournalSlotDetach(slot, child);
    xmqttStoreStateDestroy(state);
    if (child) mqttExampleJournalSlotClose(slot, child);
    mqttExampleJournalSlotDestroy(slot);
    if (pool) xrtTaskPoolDestroy(pool);
    return false;
}

static bool waitNext(xfuture* next, xfutureresult* output)
{
    xrtFutureDestroy(future);
    future = next;
    return xrtFutureWaitFor(future, 5000) == XWAIT_OK && xrtFutureResult(future, output) &&
        output->State == XFUTURE_RESOLVED && output->Value;
}

bool xmqttBenchOnlineSeed(void)
{
    for (uint64 sequence = 1; sequence <= 25; ++sequence) {
        xfuture* next = NULL;
        xfutureresult result;
        if (xmqttStoreWriteAppendAsync(writer, xmqttBenchOnlineInput(sequence != 1), 5000, &next) != XMQTT_JWORK_ACCEPTED ||
            !waitNext(next, &result)) return false;
        const xmqttcommitresult* commit = result.Value;
        if (commit->Status != XMQTT_COMMIT_OK || commit->Effect != XMQTT_JOURNAL_COMMITTED || commit->Sequence != sequence)
            return false;
    }
    xrtFutureDestroy(future);
    future = NULL;
    return true;
}

bool xmqttBenchOnlineRun(int count, bool publish)
{
    mqttExampleCompactConfig config;
    mqttExampleCompactConfigInit(&config);
    if (publish) config.MinReclaimBytes = 0;
    for (int i = 0; i < count; ++i) {
        xfuture* next = NULL;
        xfutureresult result;
        if (mqttExampleCompactAsync(writer, slot, &config, 5000, &next) != XMQTT_JWORK_ACCEPTED ||
            !waitNext(next, &result)) return false;
        const xmqttstorecheckpointresult* commit = result.Value;
        if (commit->Status != XMQTT_COMMIT_OK || commit->Cause) return false;
        if (publish) {
            if (commit->Effect != XMQTT_JOURNAL_COMMITTED || commit->PreviousGeneration != 1 ||
                commit->Generation != 2 || commit->PreviousBytes <= commit->Bytes) return false;
        } else if (commit->Effect != XMQTT_JOURNAL_NOT_COMMITTED) return false;
    }
    return true;
}

bool xmqttBenchOnlineClose(void)
{
    if (!xmqttStoreWriteClose(writer) || xmqttStoreWriteWaitFor(writer, 5000) != XWAIT_OK ||
        !xmqttStoreWriteDestroy(writer) || !mqttExampleJournalSlotDestroy(slot) || !xrtTaskPoolDestroy(pool)) return false;
    xrtFutureDestroy(future);
    future = NULL;
    slot = NULL;
    pool = NULL;
    writer = NULL;
    return true;
}
