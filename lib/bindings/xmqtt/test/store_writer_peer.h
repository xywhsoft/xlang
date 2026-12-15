#ifndef XMQTT_TEST_STORE_WRITER_PEER_H
#define XMQTT_TEST_STORE_WRITER_PEER_H

#include "xlang_xmqtt_store_writer.h"

void xmqttTestResetStoreRead(void);
bool xmqttTestHoldStoreRead(XL6XmqttStoreState* state);
bool xmqttTestAwaitStoreRead(void);
void xmqttTestReleaseStoreRead(void);
bool xmqttTestStoreWriterAttachOom(XL6XmqttStoreWriter* writer, XL6XmqttJournalPool* pool, XL6XmqttJournal* journal,
    XL6XmqttStoreState* state, const xmqttstorewriteconfig* config, uint64 budget);

#endif
