#include "xmqtt_journal_internal.h"
#include "xlang_xmqtt_store_state.h"
#include <__xl_runtime/xl6_native_handle.h>
#if defined(XMQTT_FEATURE_XMQTT_STORE_CHECKPOINT_ONLINE)
#include "xmqtt_store_slot_internal.h"
#endif

static bool journalError(xerrkind kind, cstr message)
{
    int status = kind == XERR_STATE ? XMQTT_JOURNAL_STATE : XMQTT_JOURNAL_ERROR;
    xrtSetErrorInfo(kind, "xrt.mqtt.journal", 6200 - status, message);
    return false;
}

static bool allowClose(void* raw)
{
    const XL6XmqttJournal* value = raw;
    return !value->active || journalError(XERR_STATE, "MQTT journal operation is active");
}

void xl6XmqttJournalRollback(XL6XmqttJournal* value)
{
    xrtFree(value);
}

static bool destroy(void* raw)
{
    XL6XmqttJournal* value = raw;
#if defined(XMQTT_FEATURE_XMQTT_STORE_CHECKPOINT_ONLINE)
    if (value->slot && !xl6XmqttStoreSlotCloseJournal(value->slot, &value->native)) return false;
    value->slot = NULL;
#endif
    if (value->native && !value->drop(value->native)) return false;
    xrtErrorFree(value->error);
    xlir_fs_file_drop(value->file);
    xl6XmqttJournalRollback(value);
    return true;
}

static bool trace(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    (void)visit;
    (void)context;
    const XL6XmqttJournal* journal = raw;
    return !journal->slot;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttJournalPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.journal", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroy, .TraceRaw = trace, .RequestClose = allowClose,
    .flags = XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE | XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE
};

int xl6XmqttJournalDefaults(XL6XmqttJournalConfig* output)
{
    xmqttjournalconfig defaults;
    if (!xmqttJournalConfigInit(&defaults)) return 0;
    *output = (XL6XmqttJournalConfig){defaults.Size, defaults.Version, defaults.Generation, defaults.PayloadSchema,
        defaults.MaxTransactionBytes, defaults.MaxMemoryBytes, defaults.MaxFileBytes};
    return 1;
}

int xl6XmqttJournalAllocate(XL6XmqttJournal** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    if (!*output) return -1;
    (*output)->drop = xmqttJournalDestroy;
    return 0;
}

static bool begin(XL6XmqttJournal* value)
{
    if (!allowClose(value)) return false;
    if (value->drop != xmqttJournalDestroy)
        return journalError(XERR_STATE, "MQTT journal belongs to another native provider");
    value->active = true;
    return true;
}

static int finish(XL6XmqttJournal* value, xmqttjournalstatus status)
{
    xrtErrorFree(value->error);
    value->failed = status < XMQTT_JOURNAL_EMPTY;
    value->error = value->failed ? xrtTakeError() : NULL;
    value->active = false;
    return status;
}

xmqttjournalconfig xl6XmqttJournalNativeConfig(const XL6XmqttJournalConfig* config, xbytesview binding)
{
    return (xmqttjournalconfig){config->Size, config->Version, binding, config->Generation, config->PayloadSchema,
        config->MaxTransactionBytes, config->MaxMemoryBytes, config->MaxFileBytes};
}

xlir_fs_file* xl6XmqttRetainFile(xvalue* file)
{
    /* Use the stock File resource and the same counted native reference as
     * File.reader()/File.map(). The generic access scope ends inside this call. */
    xvalue* handle = xrtValueObjectGet(file, (xstrview){"handle", sizeof("handle") - 1});
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6NativeHandleAccessBeginV1(handle, xl6FsFileHandlePolicyV1Get(), XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access))
        return NULL;
    xlir_fs_file* owner = access.raw;
    bool retained = xlir_fs_file_get(owner) && xlir_fs_file_ref(owner);
    if (!xl6NativeHandleAccessEndV1(&access)) {
        if (retained) xlir_fs_file_drop(owner);
        return NULL;
    }
    return retained ? owner : NULL;
}

static xlir_fs_file* acquireFile(const XL6XmqttJournal* value, xvalue* file, xmqttjournalstatus* status)
{
    if (value->transferred) {
        journalError(XERR_STATE, "MQTT journal was transferred to a worker");
        *status = XMQTT_JOURNAL_STATE;
        return NULL;
    }
    if (value->native) {
        journalError(XERR_STATE, "MQTT journal already has a file");
        *status = XMQTT_JOURNAL_STATE;
        return NULL;
    }
    *status = XMQTT_JOURNAL_ERROR;
    return xl6XmqttRetainFile(file);
}

static int finishOpen(XL6XmqttJournal* value, xlir_fs_file* file, xmqttjournalstatus status)
{
    if (status == XMQTT_JOURNAL_DONE) value->file = file;
    else xlir_fs_file_drop(file);
    return finish(value, status);
}

int xl6XmqttJournalInitialize(XL6XmqttJournal* value, xvalue* file, const XL6XmqttJournalConfig* config,
    xbytesview binding)
{
    if (!begin(value)) return XMQTT_JOURNAL_STATE;
    xmqttjournalstatus status;
    xlir_fs_file* owner = acquireFile(value, file, &status);
    if (owner) {
        xmqttjournalconfig prepared = xl6XmqttJournalNativeConfig(config, binding);
        status = xmqttJournalCreate(owner->file, &prepared, &value->native);
    }
    return finishOpen(value, owner, status);
}

int xl6XmqttJournalOpen(XL6XmqttJournal* value, xvalue* file, const XL6XmqttJournalConfig* config, xbytesview binding)
{
    if (!begin(value)) return XMQTT_JOURNAL_STATE;
    xmqttjournalstatus status;
    xlir_fs_file* owner = acquireFile(value, file, &status);
    if (owner) {
        xmqttjournalconfig prepared = xl6XmqttJournalNativeConfig(config, binding);
        status = xmqttJournalOpen(owner->file, &prepared, &value->native);
    }
    return finishOpen(value, owner, status);
}

int xl6XmqttJournalOpenAtPrefix(XL6XmqttJournal* value, xvalue* file, const XL6XmqttJournalConfig* config,
    xbytesview binding, const xmqttjournalprefix* prefix)
{
    if (!begin(value)) return XMQTT_JOURNAL_STATE;
    xmqttjournalstatus status;
    xlir_fs_file* owner = acquireFile(value, file, &status);
    if (owner) {
        xmqttjournalconfig prepared = xl6XmqttJournalNativeConfig(config, binding);
        status = xmqttJournalOpenAtPrefix(owner->file, &prepared, prefix, &value->native);
    }
    return finishOpen(value, owner, status);
}

static bool attached(const XL6XmqttJournal* value)
{
    if (value->transferred) return journalError(XERR_STATE, "MQTT journal was transferred to a worker");
    return value->native || journalError(XERR_STATE, "MQTT journal has no open file");
}

xlir_fs_file* xl6XmqttJournalTransfer(XL6XmqttJournal* value)
{
    xlir_fs_file* file = value->file;
    value->native = NULL;
    value->file = NULL;
    value->transferred = true;
    value->hasCurrent = false;
    value->current = (xmqttjournalrecord){0};
    xrtErrorFree(value->error);
    value->error = NULL;
    value->failed = false;
    return file;
}

int xl6XmqttJournalNext(XL6XmqttJournal* value, XL6XmqttJournalRecordInfo* output)
{
    if (!begin(value)) return XMQTT_JOURNAL_STATE;
    value->hasCurrent = false;
    xmqttjournalstatus status = attached(value) ? xmqttJournalNext(value->native, &value->current) : XMQTT_JOURNAL_STATE;
    if (status == XMQTT_JOURNAL_DONE) {
        value->hasCurrent = true;
        *output = (XL6XmqttJournalRecordInfo){value->current.Sequence, value->current.Data.Size};
    }
    return finish(value, status);
}

static bool current(const XL6XmqttJournal* value)
{
    return value->hasCurrent || journalError(XERR_STATE, "MQTT journal has no current replay record");
}

xvalue* xl6XmqttJournalCopyCurrent(XL6XmqttJournal* value)
{
    if (!begin(value)) return NULL;
    xvalue* result = current(value) ? xrtValueBytes(value->current.Data) : NULL;
    value->active = false;
    return result;
}

int xl6XmqttJournalCopyCurrentInto(XL6XmqttJournal* value, void* output, size_t capacity, size_t* written)
{
    if (!begin(value)) return 0;
    bool ok = current(value);
    if (ok) {
        size_t n = value->current.Data.Size;
        if (n > capacity || (n && !output)) ok = journalError(XERR_RANGE, "MQTT journal record buffer is too small");
        else {
            if (n) memcpy(output, value->current.Data.Data, n);
            *written = n;
        }
    }
    value->active = false;
    return ok;
}

int xl6XmqttJournalAppend(XL6XmqttJournal* value, xbytesview payload, uint64* sequence)
{
    if (!begin(value)) return XMQTT_JOURNAL_STATE;
    value->hasCurrent = false;
    xmqttjournalstatus status = attached(value) ? xmqttJournalAppend(value->native, payload, sequence) : XMQTT_JOURNAL_STATE;
    return finish(value, status);
}

int xl6XmqttStoreCheckpointWrite(const xmqttstorecheckpoint* checkpoint, XL6XmqttJournal* destination,
    size_t maxScratchBytes)
{
    if (!begin(destination)) return XMQTT_JOURNAL_STATE;
    destination->hasCurrent = false;
    xmqttjournalstatus status = attached(destination) ?
        xmqttStoreCheckpointWrite(checkpoint, destination->native, maxScratchBytes) : XMQTT_JOURNAL_STATE;
    return finish(destination, status);
}

int xl6XmqttJournalInfo(XL6XmqttJournal* value, xmqttjournalinfo* output)
{
    if (!begin(value)) return 0;
    value->hasCurrent = false;
    bool ok = attached(value) && xmqttJournalInfo(value->native, output);
    value->active = false;
    return ok;
}

bool xl6XmqttJournalRaiseError(XL6XmqttJournal* value)
{
    if (!allowClose(value)) return false;
    xerror* error = value->error;
    bool failed = value->failed;
    value->error = NULL;
    value->failed = false;
    if (error) xrtSetErrorTake(error);
    return !failed;
}
