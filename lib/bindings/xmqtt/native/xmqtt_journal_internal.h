#ifndef XL6_XMQTT_JOURNAL_INTERNAL_H
#define XL6_XMQTT_JOURNAL_INTERNAL_H

#include "xlang_xmqtt_journal.h"
#include <__xl_runtime/xl6_fs_file.h>

struct XL6XmqttJournal {
    xmqttjournal* native;
    bool (*drop)(xmqttjournal*);
    xlir_fs_file* file;
    xmqttjournalrecord current;
    xerror* error;
    bool active, hasCurrent, failed, transferred;
};

static inline bool xl6XmqttJournalHasNative(const XL6XmqttJournal* value)
{
    return value->native && value->drop == xmqttJournalDestroy;
}

xlir_fs_file* xl6XmqttJournalTransfer(XL6XmqttJournal* value);

#endif
