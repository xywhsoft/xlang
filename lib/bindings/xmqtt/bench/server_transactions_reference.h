#ifndef XLANG_XMQTT_BENCH_SERVER_TRANSACTIONS_REFERENCE_H
#define XLANG_XMQTT_BENCH_SERVER_TRANSACTIONS_REFERENCE_H
#include <xlang_xmqtt_server.h>
bool xmqttTransactionsBenchPrepare(void);
uint16 xmqttTransactionsBenchStart(void);
bool xmqttTransactionsBenchPending(void);
bool xmqttTransactionsBenchVisit(void);
bool xmqttTransactionsBenchComplete(void);
bool xmqttTransactionsBenchRetire(void);
bool xmqttTransactionsBenchShutdown(void);
#endif
