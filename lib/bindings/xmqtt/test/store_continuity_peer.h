#ifndef XMQTT_STORE_CONTINUITY_PEER_H
#define XMQTT_STORE_CONTINUITY_PEER_H

#include "xlang_xmqtt_store_session.h"

bool xmqttTestWriteContinuityFixture(void* file);
bool xmqttTestContinuityOomTriggered(void);
int xmqttTestStoreCheckpointOom(XL6XmqttStoreRecovery* recovery, XL6XmqttJournal* journal,
    const XL6XmqttStoreStateConfig* config, xbytesview binding, xbytesview clientId, uint64 budget,
    xmqttstorecheckpoint** output);
int xmqttTestStoreCheckpointWriteOom(const xmqttstorecheckpoint* checkpoint, XL6XmqttJournal* destination,
    size_t maxScratch);
int xmqttTestStoreSessionOom(XL6XmqttStoreSessionRestore* restore, const xmqttstorestate* state,
    const XL6XmqttSessionConfig* sessionConfig, xbytesview clientId, const XL6XmqttStoreSessionConfig* config,
    xbytesview binding, uint64 budget, XL6XmqttSession** output);

#endif
