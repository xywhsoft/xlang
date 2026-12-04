#ifndef XLANG_XMQTT_STORE_STATE_H
#define XLANG_XMQTT_STORE_STATE_H

#include "xlang_xmqtt_journal.h"
#include "xlang_xmqtt_store_delta.h"

typedef struct XL6XmqttStoreRecovery XL6XmqttStoreRecovery;
typedef struct XL6XmqttStoreState XL6XmqttStoreState;

typedef struct XL6XmqttStoreStateConfig {
    size_t Size;
    xmqttstoredeltaconfig Delta;
    uint64 Generation, WallMilliseconds, MaxTransactions, MaxOperations, MaxReplayBytes;
    size_t MaxOutgoing, MaxIncoming, MaxInbox, MaxMemoryBytes;
} XL6XmqttStoreStateConfig;

typedef struct XL6XmqttStoreStateInfo {
    xmqttversion Version;
    size_t ClientIdSize;
    uint64 Epoch, LastKey, Transactions, Operations, ReplayBytes, LastWallMilliseconds, RemainingMilliseconds;
    bool HasSession, LiveAtCut;
    size_t Outgoing, Incoming, Inbox, MemoryBytes, PeakMemoryBytes, BaseBytes;
} XL6XmqttStoreStateInfo;

typedef struct XL6XmqttStoreView {
    uint64 Epoch, Key;
    uint16 Identifier;
    uint8 Qos, PubrecReason;
    bool Attempted, Sent, Pubrel, InboxPending;
    size_t WireSize;
} XL6XmqttStoreView;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttStoreRecoveryPolicy, xl6XmqttStoreStatePolicy,
    xl6XmqttStoreCheckpointPolicy;

int xl6XmqttStoreRecoveryDefaults(XL6XmqttStoreStateConfig* output);
int xl6XmqttStoreRecoveryOpen(XL6XmqttStoreRecovery** output);
void xl6XmqttStoreRecoveryRollback(XL6XmqttStoreRecovery* recovery);
int xl6XmqttStoreRecover(XL6XmqttStoreRecovery* recovery, XL6XmqttJournal* journal,
    const XL6XmqttStoreStateConfig* config, xbytesview binding, xbytesview clientId, XL6XmqttStoreState** output);
int xl6XmqttStoreCheckpointRecover(XL6XmqttStoreRecovery* recovery, XL6XmqttJournal* source,
    const XL6XmqttStoreStateConfig* config, xbytesview binding, xbytesview clientId, xmqttstorecheckpoint** output);
int xl6XmqttStoreCheckpointWrite(const xmqttstorecheckpoint* checkpoint, XL6XmqttJournal* destination,
    size_t maxScratchBytes);
int xl6XmqttStoreRecoveryStatus(const XL6XmqttStoreRecovery* recovery, int* output);
bool xl6XmqttStoreRecoveryRaiseError(XL6XmqttStoreRecovery* recovery);
void xl6XmqttStoreStateRollback(XL6XmqttStoreState* state);
int xl6XmqttStoreStateInfo(XL6XmqttStoreState* state, XL6XmqttStoreStateInfo* output);
xvalue* xl6XmqttStoreStateCopyClientId(XL6XmqttStoreState* state);
int xl6XmqttStoreStateView(XL6XmqttStoreState* state, xmqttstoreviewkind kind, size_t index, XL6XmqttStoreView* output);
xvalue* xl6XmqttStoreStateCopyWire(XL6XmqttStoreState* state, xmqttstoreviewkind kind, size_t index);

#endif
