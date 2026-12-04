#include "native_worker_contract.h"
#include <stdlib.h>
#include <string.h>

static bool resultMatches(xfuture* future, const uint8* payload, size_t length)
{
    xfutureresult result;
    if (!xrtFutureResult(future, &result) || result.State != XFUTURE_RESOLVED || !result.Value) return false;
    const xmqttcommitresult* commit = result.Value;
    return commit->Status == XMQTT_COMMIT_OK && commit->AppendStatus == XMQTT_JOURNAL_DONE &&
        commit->Effect == XMQTT_JOURNAL_COMMITTED && commit->Sequence == 1 && commit->AttemptSequence == 1 &&
        commit->AppendCalled && commit->Data.Size == length && !memcmp(commit->Data.Data, payload, length) && !commit->Cause;
}

bool xl6XmqttExerciseNativeWorker(void* first, void* second)
{
    const xfile files[] = {first, second};
    static const uint8 records[][3] = {{'a', 0, 'b'}, {'x', 0, 'y'}};
    xmqttjournalconfig journalConfig;
    xmqttjournalworkerconfig workerConfig;
    if (!xmqttJournalConfigInit(&journalConfig) || !xmqttJournalWorkerConfigInit(&workerConfig)) return false;
    journalConfig.Generation = 1;
    journalConfig.MaxTransactionBytes = 1024;
    journalConfig.Binding = (xbytesview){(const uint8*)"foreign-worker", 14};
    xtaskpoolconfig poolConfig = {.Threads = 2, .QueueLimit = 8};
    xtaskpool* pool = xrtTaskPoolCreate(&poolConfig);
    if (!pool) return false;
    xmqttjournal* journals[2] = {0};
    xmqttjournalworker* workers[2] = {0};
    xfuture* futures[2] = {0};
    bool ok = false;
    for (size_t i = 0; i < 2; ++i) {
        if (xmqttJournalCreate(files[i], &journalConfig, &journals[i]) != XMQTT_JOURNAL_DONE ||
            !xmqttJournalWorkerCreate(pool, journals[i], &workerConfig, &workers[i])) goto cleanup;
        if (xmqttJournalDestroy(journals[i])) abort();
        xrtClearError();
        journals[i] = NULL;
        uint8 input[3];
        memcpy(input, records[i], sizeof(input));
        if (xmqttJournalWorkerAppendAsync(workers[i], (xbytesview){input, sizeof(input)}, 5000,
                &futures[i]) != XMQTT_JWORK_ACCEPTED) goto cleanup;
        memset(input, 0x5a, sizeof(input));
    }
    for (size_t i = 0; i < 2; ++i) {
        if (xrtFutureWaitFor(futures[i], 5000) != XWAIT_OK || !resultMatches(futures[i], records[i], sizeof(records[i])))
            goto cleanup;
        xmqttjournalworkerinfo info;
        if (!xmqttJournalWorkerClose(workers[i]) || xmqttJournalWorkerWaitFor(workers[i], 5000) != XWAIT_OK ||
            !xmqttJournalWorkerInfo(workers[i], &info) || !info.Closed || info.Tasks || info.Requests ||
            info.Objects != 1 || info.Journal.Sequence != 1) goto cleanup;
    }
    ok = true;
cleanup:
    for (size_t i = 0; i < 2; ++i) {
        if (!xmqttJournalWorkerDestroy(workers[i]) || !xmqttJournalDestroy(journals[i])) abort();
    }
    if (!xrtTaskPoolClose(pool) || xrtTaskPoolWait(pool) != XWAIT_OK || !xrtTaskPoolDestroy(pool)) abort();
    if (ok) {
        /* Result credit and immutable bytes survive worker and host pool destruction. */
        for (size_t i = 0; i < 2; ++i) {
            ok = ok && resultMatches(futures[i], records[i], sizeof(records[i]));
            xmqttjournal* replay = NULL;
            if (xmqttJournalOpen(files[i], &journalConfig, &replay) != XMQTT_JOURNAL_DONE) {
                ok = false;
                continue;
            }
            xmqttjournalrecord record;
            ok = ok && xmqttJournalNext(replay, &record) == XMQTT_JOURNAL_DONE &&
                record.Sequence == 1 && record.Data.Size == sizeof(records[i]) &&
                !memcmp(record.Data.Data, records[i], sizeof(records[i])) &&
                xmqttJournalNext(replay, &record) == XMQTT_JOURNAL_EMPTY;
            if (!xmqttJournalDestroy(replay)) abort();
        }
    }
    for (size_t i = 0; i < 2; ++i) xrtFutureDestroy(futures[i]);
    return ok;
}
