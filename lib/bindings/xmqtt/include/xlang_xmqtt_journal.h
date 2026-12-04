#ifndef XLANG_XMQTT_JOURNAL_H
#define XLANG_XMQTT_JOURNAL_H

#include "xlang_xmqtt_properties.h"

typedef struct XL6XmqttJournal XL6XmqttJournal;

typedef struct XL6XmqttJournalConfig {
    size_t Size;
    xmqttversion Version;
    uint64 Generation;
    uint32 PayloadSchema;
    size_t MaxTransactionBytes, MaxMemoryBytes;
    uint64 MaxFileBytes;
} XL6XmqttJournalConfig;

typedef struct XL6XmqttJournalRecordInfo {
    uint64 Sequence;
    size_t Size;
} XL6XmqttJournalRecordInfo;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttJournalPolicy;

int xl6XmqttJournalDefaults(XL6XmqttJournalConfig* output);
int xl6XmqttJournalAllocate(XL6XmqttJournal** output);
void xl6XmqttJournalRollback(XL6XmqttJournal* value);
int xl6XmqttJournalInitialize(XL6XmqttJournal* value, xvalue* file, const XL6XmqttJournalConfig* config,
    xbytesview binding);
int xl6XmqttJournalOpen(XL6XmqttJournal* value, xvalue* file, const XL6XmqttJournalConfig* config, xbytesview binding);
int xl6XmqttJournalOpenAtPrefix(XL6XmqttJournal* value, xvalue* file, const XL6XmqttJournalConfig* config,
    xbytesview binding, const xmqttjournalprefix* prefix);
int xl6XmqttJournalNext(XL6XmqttJournal* value, XL6XmqttJournalRecordInfo* output);
xvalue* xl6XmqttJournalCopyCurrent(XL6XmqttJournal* value);
int xl6XmqttJournalCopyCurrentInto(XL6XmqttJournal* value, void* output, size_t capacity, size_t* written);
int xl6XmqttJournalAppend(XL6XmqttJournal* value, xbytesview payload, uint64* sequence);
int xl6XmqttJournalInfo(XL6XmqttJournal* value, xmqttjournalinfo* output);
bool xl6XmqttJournalRaiseError(XL6XmqttJournal* value);

#endif
