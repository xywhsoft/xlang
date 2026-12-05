#ifndef XMQTT_TEST_TRANSACTION_SOCKET_PEER
#define XMQTT_TEST_TRANSACTION_SOCKET_PEER
#include <xlang_xmqtt.h>
uint64 xmqttTransactionPeerOpen(uint16 port);
bool xmqttTransactionPeerSend(uint64 peer, xbytesview data);
xvalue* xmqttTransactionPeerRecv(uint64 peer, size_t count);
void xmqttTransactionPeerClose(uint64 peer);
bool xmqttTransactionObserveWorker(int slot);
bool xmqttTransactionJoinWorkers(void);
#endif
