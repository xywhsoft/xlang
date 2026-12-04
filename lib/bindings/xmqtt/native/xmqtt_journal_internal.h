#ifndef XL6_XMQTT_JOURNAL_INTERNAL_H
#define XL6_XMQTT_JOURNAL_INTERNAL_H

#include "xlang_xmqtt_journal.h"
#include <__xl_runtime/xl6_fs_file.h>

struct XL6XmqttJournal {
    xmqttjournal* native;
    xlir_fs_file* file;
    xmqttjournalrecord current;
    xerror* error;
    bool active, hasCurrent, failed, transferred;
};

#endif
