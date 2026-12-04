#ifndef XL6_XMQTT_WORKER_INTERNAL_H
#define XL6_XMQTT_WORKER_INTERNAL_H

#include "xlang_xmqtt_worker.h"

struct XL6XmqttJournalPool {
    bool active;
    xtaskpool* native;
    size_t refs;
};

#endif
