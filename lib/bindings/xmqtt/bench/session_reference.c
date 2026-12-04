#include "session_reference.h"

static xmqttsession* session;
static xmqttsessionconfig config;
static const xmqttpacket connect = {.Type = XMQTT_PACKET_CONNECT,
    .Body.Connect = {.CleanStart = true, .ClientId = {"demo", 4}}};
static const xmqttpacket connack = {.Type = XMQTT_PACKET_CONNACK};
static const xmqttpacket publish = {.Type = XMQTT_PACKET_PUBLISH, .Flags = 2, .Identifier = 7,
    .Body.Publish = {.Topic = {"status", 6}, .Payload = {(const uint8*)"online", 6}}};
static const xmqttpacket puback = {.Type = XMQTT_PACKET_PUBACK, .Identifier = 7};

bool xmqttSessionBenchInit(int workload)
{
    if (!xmqttSessionConfigInit(&config)) return false;
    config.ClientId = (xstrview){"demo", 4};
    if (workload == 3) return true;
    if (!xmqttSessionCreate(&config, &session)) return false;
    if (workload == 2) return true;
    xmqttnegotiated negotiated;
    return xmqttSessionOpen(session, &connect, &connack, 1, &negotiated) == XMQTT_SESSION_DONE;
}

void xmqttSessionBenchClose(void)
{
    if (!session) return;
    xmqttsessioninfo info;
    if (!xmqttSessionInfo(session, &info) ||
        (info.Connected && xmqttSessionEnd(session, NULL, 1) != XMQTT_SESSION_DONE) ||
        !xmqttSessionDestroy(session)) abort();
    session = NULL;
}

int64 xmqttSessionBenchIncoming(int count)
{
    int64 passed = 0;
    for (int i = 0; i < count; ++i) {
        uint8 reason;
        if (xmqttSessionReceivePrepare(session, 11) != XMQTT_SESSION_DONE ||
            xmqttSessionReceiveCommit(session, 11) != XMQTT_SESSION_DONE ||
            xmqttSessionReceiveRelease(session, 11, &reason) != XMQTT_SESSION_DONE || reason != 0 ||
            xmqttSessionReceiveComplete(session, 11) != XMQTT_SESSION_DONE) break;
        ++passed;
    }
    return passed;
}

int64 xmqttSessionBenchQos1(int count)
{
    int64 passed = 0;
    for (int i = 0; i < count; ++i) {
        const xmqttsessionpacket* packet;
        if (xmqttSessionPublish(session, &publish, &packet) != XMQTT_SESSION_DONE) break;
        xmqttSessionPacketRelease(packet);
        xmqttsessionframe frame;
        if (xmqttSessionNext(session, &frame) != XMQTT_SESSION_DONE) break;
        bool done = xmqttSessionSent(session, &frame) == XMQTT_SESSION_DONE &&
            xmqttSessionAcknowledge(session, &puback) == XMQTT_SESSION_DONE;
        xmqttSessionPacketRelease(frame.Packet);
        if (!done) break;
        ++passed;
    }
    return passed;
}

static bool connectAndEnd(xmqttsession* value)
{
    xmqttnegotiated negotiated;
    return xmqttSessionOpen(value, &connect, &connack, 1, &negotiated) == XMQTT_SESSION_DONE &&
        negotiated.Accepted && xmqttSessionEnd(value, NULL, 1) == XMQTT_SESSION_DONE;
}

int64 xmqttSessionBenchConnect(int count)
{
    int64 passed = 0;
    for (int i = 0; i < count; ++i) {
        if (!connectAndEnd(session)) break;
        ++passed;
    }
    return passed;
}

int64 xmqttSessionBenchFactory(int count)
{
    int64 passed = 0;
    for (int i = 0; i < count; ++i) {
        xmqttsession* value;
        if (!xmqttSessionCreate(&config, &value) || !connectAndEnd(value) || !xmqttSessionDestroy(value)) break;
        ++passed;
    }
    return passed;
}
