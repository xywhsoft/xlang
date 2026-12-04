#ifndef XMQTT_STORE_FAULT_PEER_H
#define XMQTT_STORE_FAULT_PEER_H

#include "xlang_xmqtt_store_state.h"

int xmqttTestStoreRecoverOom(XL6XmqttStoreRecovery* recovery, XL6XmqttJournal* journal,
    const XL6XmqttStoreStateConfig* config, xbytesview binding, xbytesview clientId, uint64 budget, XL6XmqttStoreState** output);
bool xmqttTestStoreOomTriggered(void);

#endif
