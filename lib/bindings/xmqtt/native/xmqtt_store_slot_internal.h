#ifndef XL6_XMQTT_STORE_SLOT_INTERNAL_H
#define XL6_XMQTT_STORE_SLOT_INTERNAL_H

#include "xlang_xmqtt_store_slot.h"
#include "xmqtt_journal_internal.h"

struct XL6XmqttStoreSlot {
    bool active;
    bool online;
    size_t refs;
    mqttExampleJournalSlot* native;
    xlir_fs_file* files[3];
};

bool xl6XmqttStoreSlotCloseJournal(XL6XmqttStoreSlot* slot, xmqttjournal** journal);
bool xl6XmqttStoreSlotRelease(void* raw);

#endif
