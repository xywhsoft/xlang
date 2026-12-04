#ifndef XL6_XMQTT_STORE_ONLINE_REFERENCE_H
#define XL6_XMQTT_STORE_ONLINE_REFERENCE_H

#include "xlang_xmqtt_online_checkpoint.h"

bool xmqttBenchOnlinePrepare(void);
xbytesview xmqttBenchOnlineInput(bool empty);
bool xmqttBenchOnlineOpen(void* control, void* first, void* second);
bool xmqttBenchOnlineSeed(void);
bool xmqttBenchOnlineRun(int count, bool publish);
bool xmqttBenchOnlineClose(void);

#endif
