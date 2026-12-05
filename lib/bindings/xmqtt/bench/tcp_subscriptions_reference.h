#ifndef XMQTT_TCP_SUBSCRIPTIONS_REFERENCE_H
#define XMQTT_TCP_SUBSCRIPTIONS_REFERENCE_H
#include "xlang_xmqtt.h"

bool xmqttBenchSubscriptionsPrepare(void);
bool xmqttBenchSubscriptionsStart(void);
bool xmqttBenchSubscriptionsWaiting(void);
bool xmqttBenchSubscriptionsLookup(int count);
bool xmqttBenchSubscriptionsSubmit(int count);
bool xmqttBenchSubscriptionsRetire(void);
bool xmqttBenchSubscriptionsStop(void);
#endif
