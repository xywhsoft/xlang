#ifndef XLANG_XMQTT_STORE_WRITER_H
#define XLANG_XMQTT_STORE_WRITER_H

#include "xlang_xmqtt_store_state.h"
#include "xlang_xmqtt_worker.h"

typedef struct XL6XmqttStoreWriter XL6XmqttStoreWriter;

typedef struct XL6XmqttStoreWriterInfo {
    size_t Size, ScratchBytes;
    XL6XmqttStoreStateInfo State;
    xmqttjournalworkerinfo Worker;
} XL6XmqttStoreWriterInfo;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttStoreWriterPolicy;

int xl6XmqttStoreWriterDefaults(xmqttstorewriteconfig* output);
int xl6XmqttStoreWriterAllocate(XL6XmqttStoreWriter** output);
void xl6XmqttStoreWriterRollback(XL6XmqttStoreWriter* writer);
bool xl6XmqttStoreWriterAttach(XL6XmqttStoreWriter* writer, XL6XmqttJournalPool* pool, XL6XmqttJournal* journal,
    XL6XmqttStoreState* state, const xmqttstorewriteconfig* config);
xmqttjournaladmission xl6XmqttStoreWriterAppend(XL6XmqttStoreWriter* writer, xbytesview data, XL6XmqttCommit* slot, int64 timeout);
int xl6XmqttStoreWriterInfo(XL6XmqttStoreWriter* writer, XL6XmqttStoreWriterInfo* output);
xvalue* xl6XmqttStoreWriterCopyClientId(XL6XmqttStoreWriter* writer);
xmqttstorestatus xl6XmqttStoreWriterRead(XL6XmqttStoreWriter* writer, uint64 key, void* data, size_t capacity,
    XL6XmqttStoreView* view, size_t* required);
bool xl6XmqttStoreWriterStop(XL6XmqttStoreWriter* writer);
xwaitresult xl6XmqttStoreWriterWaitFor(XL6XmqttStoreWriter* writer, int64 timeout);

#endif
