#define XRT_MODULE_FILE_TEMP
#include "journal_reference.h"

static xfile storage;
static str path;
static xmqttjournal* journal;
static xmqttjournalconfig settings;
static const uint8 record[] = "benchmark";

static bool appendOne(xmqttjournal* value)
{
    uint64 sequence = 0;
    return xmqttJournalAppend(value, (xbytesview){record, sizeof(record) - 1}, &sequence) == XMQTT_JOURNAL_DONE &&
        sequence > 0;
}

bool xmqttJournalBenchInit(int workload)
{
    if (!xmqttJournalConfigInit(&settings)) return false;
    settings.Generation = 1;
    settings.Binding = (xbytesview){(const uint8*)"broker/bench", 12};
    settings.MaxTransactionBytes = 1024;
    settings.MaxMemoryBytes = 16384;
    storage = xrtFileTemp(NULL, "xmqtt-benchmark-", ".wal", &path);
    if (!storage) return false;
    if (workload == 3) return true;
    if (xmqttJournalCreate(storage, &settings, &journal) != XMQTT_JOURNAL_DONE) return false;
    if (workload == 2) {
        for (int i = 0; i < 128; ++i) if (!appendOne(journal)) return false;
    }
    return true;
}

bool xmqttJournalBenchClose(void)
{
    if (!xmqttJournalDestroy(journal)) return false;
    journal = NULL;
    bool deleted = xrtFileDeleteOpen(storage, path);
    bool closed = xrtClose(storage);
    xrtFree(path);
    return deleted && closed;
}

bool xmqttJournalBenchReopen(void)
{
    if (!xmqttJournalDestroy(journal)) return false;
    journal = NULL;
    return xmqttJournalOpen(storage, &settings, &journal) == XMQTT_JOURNAL_DONE;
}

int64 xmqttJournalBenchInfo(int count)
{
    int64 result = 0;
    for (int i = 0; i < count; ++i) {
        xmqttjournalinfo info;
        if (!xmqttJournalInfo(journal, &info) || info.State != XMQTT_JOURNAL_READY) break;
        ++result;
    }
    return result;
}

int64 xmqttJournalBenchAppend(int count)
{
    int64 result = 0;
    for (int i = 0; i < count; ++i) {
        if (!appendOne(journal)) break;
        ++result;
    }
    return result;
}

int64 xmqttJournalBenchReplay(int count)
{
    int64 result = 0;
    for (int i = 0; i < count; ++i) {
        xmqttjournalrecord current;
        if (xmqttJournalNext(journal, &current) != XMQTT_JOURNAL_DONE || current.Sequence != (uint64)i + 1 ||
            current.Data.Size != sizeof(record) - 1) break;
        ++result;
    }
    return result;
}

int64 xmqttJournalBenchInitialize(int count)
{
    int64 result = 0;
    for (int i = 0; i < count; ++i) {
        xmqttjournal* value;
        if (!xrtFileResize(storage, 0) || xmqttJournalCreate(storage, &settings, &value) != XMQTT_JOURNAL_DONE ||
            !xmqttJournalDestroy(value)) break;
        ++result;
    }
    return result;
}
