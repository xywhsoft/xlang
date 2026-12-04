#include "codec_reference.h"

static const xmqttproperty format = {XMQTT_PROPERTY_PAYLOAD_FORMAT, XMQTT_PROPERTY_BYTE, {.Number = 1}};
static const xmqttpacket packet5 = {.Type = XMQTT_PACKET_PUBLISH, .Properties = {&format, 1},
    .Body.Publish = {{"t", 1}, {(cbytes)"a", 1}}};
static const xmqttpacket packet311 = {.Type = XMQTT_PACKET_PUBLISH,
    .Body.Publish = {{"t", 1}, {(cbytes)"a", 1}}};

int64 xmqttCodecBenchRead(int count, xbytesview input, bool mqtt5)
{
    int64 passed = 0;
    if (mqtt5) {
        for (int i = 0; i < count; ++i) {
            xmqttproperty storage[1];
            xmqttcodecbuffers work = {.Properties = storage, .PropertyCapacity = 1};
            xmqttpacket packet;
            xmqttcodecissue issue;
            xmqttcodecstatus status = xmqttPacketRead5(input, XMQTT_CLIENT_TO_SERVER, NULL, &work, &packet, &issue);
            passed += status == XMQTT_CODEC_DONE && packet.Wire.Size == 9;
        }
    } else {
        for (int i = 0; i < count; ++i) {
            xmqttpacket packet;
            xmqttcodecissue issue;
            xmqttcodecstatus status = xmqttPacketRead311(input, XMQTT_CLIENT_TO_SERVER, NULL, NULL, &packet, &issue);
            passed += status == XMQTT_CODEC_DONE && packet.Wire.Size == 6;
        }
    }
    return passed;
}

int64 xmqttCodecBenchMeasure(int count)
{
    int64 passed = 0;
    for (int i = 0; i < count; ++i) {
        size_t written;
        passed += xmqttPacketSize5(&packet5, XMQTT_CLIENT_TO_SERVER, NULL, &written) && written == 9;
    }
    return passed;
}

int64 xmqttCodecBenchWrite(int count, void* output, size_t capacity, bool mqtt5)
{
    int64 passed = 0;
    if (mqtt5) {
        for (int i = 0; i < count; ++i) {
            size_t written;
            passed += xmqttPacketWrite5(output, capacity, &packet5, XMQTT_CLIENT_TO_SERVER, NULL, &written) && written == 9;
        }
    } else {
        for (int i = 0; i < count; ++i) {
            size_t written;
            passed += xmqttPacketWrite311(output, capacity, &packet311, XMQTT_CLIENT_TO_SERVER, NULL, &written) && written == 6;
        }
    }
    return passed;
}
