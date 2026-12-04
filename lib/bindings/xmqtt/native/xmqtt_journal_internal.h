#ifndef XL6_XMQTT_JOURNAL_INTERNAL_H
#define XL6_XMQTT_JOURNAL_INTERNAL_H

#include "xlang_xmqtt_journal.h"
#include <__xl_runtime/xl6_fs_file.h>

typedef struct XL6XmqttStoreSlot XL6XmqttStoreSlot;

struct XL6XmqttJournal {
    xmqttjournal* native;
    bool (*drop)(xmqttjournal*);
    xlir_fs_file* file;
    XL6XmqttStoreSlot* slot;
    xmqttjournalrecord current;
    xerror* error;
    bool active, hasCurrent, failed, transferred;
};

static inline bool xl6XmqttJournalHasNative(const XL6XmqttJournal* value)
{
    return value->native && value->drop == xmqttJournalDestroy;
}

xlir_fs_file* xl6XmqttJournalTransfer(XL6XmqttJournal* value);
xlir_fs_file* xl6XmqttRetainFile(xvalue* file);
xmqttjournalconfig xl6XmqttJournalNativeConfig(const XL6XmqttJournalConfig* config, xbytesview binding);

#endif
