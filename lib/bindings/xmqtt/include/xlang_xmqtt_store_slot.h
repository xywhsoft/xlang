#ifndef XLANG_XMQTT_STORE_SLOT_H
#define XLANG_XMQTT_STORE_SLOT_H

#include "xlang_xmqtt_worker.h"
#include "../vendor/store_compact_online.h"

typedef struct XL6XmqttStoreSlot XL6XmqttStoreSlot;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttStoreSlotPolicy;

int xl6XmqttStoreSlotAllocate(XL6XmqttStoreSlot** output);
void xl6XmqttStoreSlotRollback(XL6XmqttStoreSlot* slot);
bool xl6XmqttStoreSlotInitialize(XL6XmqttStoreSlot* slot, xvalue* control, xvalue* first, xvalue* second,
    const XL6XmqttJournalConfig* config, xbytesview binding);
bool xl6XmqttStoreSlotOpen(XL6XmqttStoreSlot* slot, xvalue* control, xvalue* first, xvalue* second,
    const XL6XmqttJournalConfig* config, xbytesview binding);
bool xl6XmqttStoreSlotOpenCurrent(XL6XmqttStoreSlot* slot, XL6XmqttJournal* journal);
int xl6XmqttStoreSlotInfo(XL6XmqttStoreSlot* slot, mqttExampleJournalSlotInfo* output);

#endif
