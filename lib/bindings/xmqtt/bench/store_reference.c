#include "store_reference.h"

static const unsigned char publish[] = {0x30, 5, 0, 1, 't', 0, 'x'};
static unsigned char encoded[4096];
static size_t encodedSize;
static xmqttstoredeltaconfig delta;
static xmqttstoredelta operations[10];
static xmqttjournalconfig journal;
static xmqttstorestateconfig recovery;

bool xmqttBenchStorePrepare(void* file)
{
    if (!xmqttStoreDeltaConfigInit(&delta) || !xmqttJournalConfigInit(&journal) ||
        !xmqttStoreStateConfigInit(&recovery)) return false;
    operations[0] = (xmqttstoredelta){.Type = XMQTT_STORE_BIND, .Epoch = 1, .WallMilliseconds = 1000,
        .Data = XRT_BYTES_LITERAL("bench-reader")};
    operations[1] = (xmqttstoredelta){.Type = XMQTT_STORE_OPEN, .Flags = XMQTT_STORE_DELTA_CLEAN_START,
        .Expiry = 60, .Epoch = 1, .WallMilliseconds = 1001};
    for (size_t index = 2; index < 10; ++index) {
        operations[index] = (xmqttstoredelta){.Type = XMQTT_STORE_IN_ACCEPT, .Epoch = 1, .Key = index - 1,
            .Data = {publish, sizeof(publish)}};
    }
    xmqttproperty props[4];
    if (xmqttStoreDeltaWrite(&delta, operations, 10, props, 4, encoded, sizeof(encoded), &encodedSize) != XMQTT_STORE_DELTA_DONE)
        return false;
    journal.Binding = XRT_BYTES_LITERAL("bench/store");
    journal.Generation = 1;
    journal.PayloadSchema = XMQTT_STORE_DELTA_SCHEMA;
    recovery.Binding = journal.Binding;
    recovery.Generation = 1;
    recovery.ClientId = XRT_STR_LITERAL("bench-reader");
    recovery.WallMilliseconds = 1002;
    xmqttjournal* writer = NULL;
    if (xmqttJournalCreate(file, &journal, &writer) != XMQTT_JOURNAL_DONE) return false;
    uint64 sequence = 0;
    bool committed = xmqttJournalAppend(writer, (xbytesview){encoded, encodedSize}, &sequence) == XMQTT_JOURNAL_DONE;
    return xmqttJournalDestroy(writer) && committed && sequence == 1;
}

xbytesview xmqttBenchStoreEncoded(void) { return (xbytesview){encoded, encodedSize}; }

bool xmqttBenchStoreDecode(int count)
{
    xmqttstoredelta scratch[10];
    xmqttproperty props[4];
    xbytesview wire = {encoded, encodedSize};
    for (int i = 0; i < count; ++i) {
        xmqttstoredeltadocument doc;
        if (xmqttStoreDeltaRead(&delta, wire, scratch, 10, props, 4, &doc) != XMQTT_STORE_DELTA_DONE || doc.Count != 10)
            return false;
    }
    return true;
}

bool xmqttBenchStoreEncode(int count)
{
    xmqttproperty props[4];
    unsigned char output[4096];
    for (int i = 0; i < count; ++i) {
        size_t written;
        if (xmqttStoreDeltaWrite(&delta, operations, 10, props, 4, output, sizeof(output), &written) != XMQTT_STORE_DELTA_DONE ||
            written != encodedSize) return false;
    }
    return true;
}

bool xmqttBenchStoreRecover(void* file, int count)
{
    for (int i = 0; i < count; ++i) {
        xmqttjournal* reader = NULL;
        xmqttstorestate* state = NULL;
        xmqttstorestateinfo info;
        if (xmqttJournalOpen(file, &journal, &reader) != XMQTT_JOURNAL_DONE) return false;
        bool recovered = xmqttStoreStateRecover(reader, &recovery, &state) == XMQTT_STORE_DONE &&
            xmqttStoreStateInfo(state, &info) && info.Inbox == 8;
        xmqttStoreStateDestroy(state);
        if (!xmqttJournalDestroy(reader) || !recovered) return false;
    }
    return true;
}
