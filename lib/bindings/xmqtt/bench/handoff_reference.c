#include "handoff_reference.h"

int64 xmqttHandoffBenchDefaults(int count)
{
    int64 passed = 0;
    for (int i = 0; i < count; ++i) {
        xmqttclientwsconfig ws;
        xmqttauthconfig auth;
        passed += xmqttClientWsConfigInit(&ws) && xmqttAuthConfigInit(&auth) &&
            ws.MaxStagedBytes >= ws.Stream.FrameLimit && ws.KeepStagedBytes <= ws.MaxStagedBytes &&
            auth.MaxRounds > 0;
    }
    return passed;
}
