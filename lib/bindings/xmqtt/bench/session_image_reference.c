#include "session_image_reference.h"

static xmqttsession* session;
static xmqttsessionconfig settings;
static xmqttsessionimageconfig config;

bool xmqttImageBenchInit(void)
{
    if (!xmqttSessionConfigInit(&settings) || !xmqttSessionImageConfigInit(&config)) return false;
    settings.ClientId = (xstrview){"demo", 4};
    config.Binding = (xbytesview){(const uint8*)"service/slot", 12};
    config.MonotonicTime = 2;
    config.WallMilliseconds = 1000;
    if (!xmqttSessionCreate(&settings, &session)) return false;
    static const xmqttproperty expiry = {XMQTT_PROPERTY_SESSION_EXPIRY, XMQTT_PROPERTY_UINT32, {.Number = 12}};
    static const xmqttpacket connect = {.Type = XMQTT_PACKET_CONNECT, .Properties = {&expiry, 1},
        .Body.Connect = {.ClientId = {"demo", 4}}};
    static const xmqttpacket connack = {.Type = XMQTT_PACKET_CONNACK};
    xmqttnegotiated negotiated;
    if (xmqttSessionOpen(session, &connect, &connack, 1, &negotiated) != XMQTT_SESSION_DONE) return false;
    static const xmqttpacket publish = {.Type = XMQTT_PACKET_PUBLISH, .Flags = 2,
        .Body.Publish = {.Topic = {"topic", 5}, .Payload = {(const uint8*)"payload", 7}}};
    for (int i = 0; i < 2; ++i) {
        const xmqttsessionpacket* retained;
        if (xmqttSessionPublish(session, &publish, &retained) != XMQTT_SESSION_DONE) return false;
        xmqttSessionPacketRelease(retained);
    }
    return xmqttSessionReceivePrepare(session, 17) == XMQTT_SESSION_DONE &&
        xmqttSessionReceiveCommit(session, 17) == XMQTT_SESSION_DONE &&
        xmqttSessionEnd(session, NULL, 2) == XMQTT_SESSION_DONE;
}

void xmqttImageBenchClose(void)
{
    if (!xmqttSessionDestroy(session)) abort();
    session = NULL;
}

int64 xmqttImageBenchSize(int count, size_t expected)
{
    int64 passed = 0;
    for (int i = 0; i < count; ++i) {
        size_t measured;
        if (xmqttSessionImageSize(session, &config, &measured) != XMQTT_SESSION_DONE || measured != expected) break;
        ++passed;
    }
    return passed;
}

int64 xmqttImageBenchWrite(int count, size_t expected)
{
    uint8 output[512];
    if (expected > sizeof(output)) return 0;
    int64 passed = 0;
    for (int i = 0; i < count; ++i) {
        size_t written;
        if (xmqttSessionImageWrite(session, &config, output, expected, &written) != XMQTT_SESSION_DONE ||
            written != expected) break;
        ++passed;
    }
    return passed;
}

int64 xmqttImageBenchRestore(int count, xbytesview image)
{
    int64 passed = 0;
    for (int i = 0; i < count; ++i) {
        xmqttsession* restored;
        if (xmqttSessionImageRestore(&settings, &config, image, &restored) != XMQTT_SESSION_DONE) break;
        xmqttsessioninfo info;
        bool ok = xmqttSessionInfo(restored, &info) && info.ActiveOutgoing == 2;
        if (!xmqttSessionDestroy(restored) || !ok) break;
        ++passed;
    }
    return passed;
}
