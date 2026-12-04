#include "worker_reference.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

static xtaskpool* pool;
static xmqttjournalworker* worker;
static xfuture* current;
static uint64 sequence;
static xmemdebugsnapshot snapshots[4];

void xmqttBenchWorkerMarkCounts(int index)
{
    xrtMemDebugSnapshot(&snapshots[index]);
    if (!snapshots[index].Enabled) abort();
}

void xmqttBenchWorkerPrintCounts(int mode, int count)
{
    for (int phase = 0; phase < 3; ++phase) {
        const xmemdebugsnapshot* before = &snapshots[phase];
        const xmemdebugsnapshot* after = &snapshots[phase + 1];
        printf("counts %d %d %d %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRId64 " %" PRId64 "\n", phase, mode, count,
            after->AllocCount - before->AllocCount, after->FreeCount - before->FreeCount,
            after->ReallocCount - before->ReallocCount, (int64_t)after->LiveCount - (int64_t)before->LiveCount,
            (int64_t)after->LiveBytes - (int64_t)before->LiveBytes);
    }
}

bool xmqttBenchWorkerOpen(void* file)
{
    xtaskpoolconfig poolConfig = {.Threads = 1, .QueueLimit = 8};
    xmqttjournalconfig journalConfig;
    xmqttjournalworkerconfig workerConfig;
    xmqttjournal* journal = NULL;
    sequence = 0;
    if (!xmqttJournalConfigInit(&journalConfig) || !xmqttJournalWorkerConfigInit(&workerConfig)) return false;
    journalConfig.Binding = XRT_BYTES_LITERAL("bench/worker");
    journalConfig.Generation = 1;
    workerConfig.WorkTransactions = 4096;
    pool = xrtTaskPoolCreate(&poolConfig);
    if (!pool) return false;
    if (xmqttJournalCreate(file, &journalConfig, &journal) == XMQTT_JOURNAL_DONE &&
        xmqttJournalWorkerCreate(pool, journal, &workerConfig, &worker)) return true;
    xmqttJournalDestroy(journal);
    xrtTaskPoolDestroy(pool);
    pool = NULL;
    return false;
}

bool xmqttBenchWorkerAppend(int count, xbytesview payload)
{
    for (int i = 0; i < count; ++i) {
        xfuture* next = NULL;
        if (xmqttJournalWorkerAppendAsync(worker, payload, 5000, &next) != XMQTT_JWORK_ACCEPTED) return false;
        xrtFutureDestroy(current);
        current = next;
        xfutureresult observed;
        if (xrtFutureWaitFor(current, 5000) != XWAIT_OK || !xrtFutureResult(current, &observed) ||
            observed.State != XFUTURE_RESOLVED || !observed.Value) return false;
        const xmqttcommitresult* result = observed.Value;
        if (result->Status != XMQTT_COMMIT_OK || result->Effect != XMQTT_JOURNAL_COMMITTED ||
            result->Sequence != ++sequence || result->Data.Size != payload.Size) return false;
    }
    return true;
}

bool xmqttBenchWorkerClose(void)
{
    if (!xmqttJournalWorkerClose(worker) || xmqttJournalWorkerWaitFor(worker, 5000) != XWAIT_OK ||
        !xmqttJournalWorkerDestroy(worker) || !xrtTaskPoolDestroy(pool)) return false;
    xrtFutureDestroy(current);
    current = NULL;
    worker = NULL;
    pool = NULL;
    return true;
}
