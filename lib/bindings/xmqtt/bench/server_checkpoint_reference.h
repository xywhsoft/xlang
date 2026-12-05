#ifndef XLANG_XMQTT_SERVER_CHECKPOINT_REFERENCE_H
#define XLANG_XMQTT_SERVER_CHECKPOINT_REFERENCE_H

#include <xlang_xmqtt_server.h>

bool xmqttCheckpointBenchPrepare(void);
bool xmqttCheckpointBenchOpen(void);
bool xmqttCheckpointBenchRestoreRetained(void);
bool xmqttCheckpointBenchRestoreSessions(void);
bool xmqttCheckpointBenchSeal(void);
int xmqttCheckpointBenchVisitFields(void);
int xmqttCheckpointBenchVisitBytes(void);
int xmqttCheckpointBenchCopyBytes(void);
bool xmqttCheckpointBenchRetire(void);
bool xmqttCheckpointBenchShutdown(void);
xbytesview xmqttCheckpointBenchSource(int row, int column);

#endif
