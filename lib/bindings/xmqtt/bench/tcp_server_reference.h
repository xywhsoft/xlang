#ifndef XMQTT_TCP_SERVER_REFERENCE_H
#define XMQTT_TCP_SERVER_REFERENCE_H
#include "xlang_xmqtt_server.h"

bool xmqttBenchServerPrepare(void);
uint16 xmqttBenchServerStart(void);
uint16 xmqttBenchServerStartTls(xtlsidentity*);
bool xmqttBenchServerInfo(int count, uint64 forwarded);
bool xmqttBenchServerRetire(void);
bool xmqttBenchServerStop(void);
#endif
