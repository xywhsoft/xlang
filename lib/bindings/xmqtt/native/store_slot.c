#include "xmqtt_store_slot_internal.h"
#include "xmqtt_worker_internal.h"

static bool stateError(cstr message)
{
    xrtSetErrorInfo(XERR_STATE, "xlang.xmqtt.store_slot", 1, message);
    return false;
}

int xl6XmqttStoreSlotAllocate(XL6XmqttStoreSlot** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    if (!*output) return -1;
    (*output)->refs = 1;
    return 0;
}

void xl6XmqttStoreSlotRollback(XL6XmqttStoreSlot* slot) { xrtFree(slot); }

bool xl6XmqttStoreSlotRelease(void* raw)
{
    XL6XmqttStoreSlot* slot = raw;
    if (slot->refs > 1) {
        --slot->refs;
        return true;
    }
    if (slot->online || !mqttExampleJournalSlotDestroy(slot->native)) return false;
    for (size_t i = 0; i < 3; ++i) xlir_fs_file_drop(slot->files[i]);
    xl6XmqttStoreSlotRollback(slot);
    return true;
}

bool xl6XmqttStoreSlotCloseJournal(XL6XmqttStoreSlot* slot, xmqttjournal** journal)
{
    if (*journal && !mqttExampleJournalSlotClose(slot->native, *journal)) return false;
    *journal = NULL;
    return xl6XmqttStoreSlotRelease(slot);
}

static bool trace(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    (void)visit;
    (void)context;
    const XL6XmqttStoreSlot* slot = raw;
    return !slot->native;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttStoreSlotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.store_slot", .watchAlignment = 1,
    .callBytes = sizeof(XL6XmqttCallScope), .callAlignment = _Alignof(XL6XmqttCallScope),
    .Destroy = xl6XmqttStoreSlotRelease, .TraceRaw = trace,
    .CallBegin = xl6XmqttCallScopeBegin, .CallEnd = xl6XmqttCallScopeEnd,
    .Busy = xl6XmqttCallScopeBusy, .RequestClose = xl6XmqttCallScopeAllowsClose,
    .flags = XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE | XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE |
             XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE
};

static bool open(XL6XmqttStoreSlot* slot, xvalue* control, xvalue* first, xvalue* second,
    const XL6XmqttJournalConfig* config, xbytesview binding, bool create)
{
    if (slot->native) return stateError("MQTT selector is already attached to its files");
    xvalue* inputs[] = {control, first, second};
    xlir_fs_file* files[3] = {0};
    bool ok = false;
    for (size_t i = 0; i < 3; ++i) {
        files[i] = xl6XmqttRetainFile(inputs[i]);
        if (!files[i]) goto done;
    }
    const mqttExampleJournalSlotFiles native = {files[0]->file, {files[1]->file, files[2]->file}};
    xmqttjournalconfig prepared = xl6XmqttJournalNativeConfig(config, binding);
    xmqttjournalstatus status = create ? mqttExampleJournalSlotCreate(&native, &prepared, &slot->native) :
                                        mqttExampleJournalSlotOpen(&native, &prepared, &slot->native);
    ok = status == XMQTT_JOURNAL_DONE;
done:
    for (size_t i = 0; i < 3; ++i) {
        if (ok) slot->files[i] = files[i];
        else xlir_fs_file_drop(files[i]);
    }
    return ok;
}

bool xl6XmqttStoreSlotInitialize(XL6XmqttStoreSlot* slot, xvalue* control, xvalue* first, xvalue* second,
    const XL6XmqttJournalConfig* config, xbytesview binding)
{
    return open(slot, control, first, second, config, binding, true);
}

bool xl6XmqttStoreSlotOpen(XL6XmqttStoreSlot* slot, xvalue* control, xvalue* first, xvalue* second,
    const XL6XmqttJournalConfig* config, xbytesview binding)
{
    return open(slot, control, first, second, config, binding, false);
}

static bool offline(const XL6XmqttStoreSlot* slot)
{
    return (slot->native && !slot->online) || stateError("MQTT selector requires open files and a retired writer");
}

bool xl6XmqttStoreSlotOpenCurrent(XL6XmqttStoreSlot* slot, XL6XmqttJournal* journal)
{
    if (!offline(slot)) return false;
    if (journal->native || journal->active || journal->transferred || journal->drop != xmqttJournalDestroy)
        return stateError("MQTT selector requires a fresh journal from the same native provider");
    if (slot->refs == SIZE_MAX) return stateError("MQTT selector reference limit reached");
    journal->active = true;
    xmqttjournalstatus status = mqttExampleJournalSlotOpenCurrent(slot->native, &journal->native);
    if (status == XMQTT_JOURNAL_DONE) {
        journal->slot = slot;
        ++slot->refs;
    }
    journal->active = false;
    return status == XMQTT_JOURNAL_DONE;
}

int xl6XmqttStoreSlotInfo(XL6XmqttStoreSlot* slot, mqttExampleJournalSlotInfo* output)
{
    return offline(slot) && mqttExampleJournalSlotGetInfo(slot->native, output);
}
