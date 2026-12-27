#include "compat_reference.h"
#include <string.h>

void mqttCompatHeap(CompatHeap* out)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *out = (CompatHeap){heap.AllocCount, heap.ReallocCount};
}

static bool publish(const xmqttcodecconfig* config, uint8_t* output, xbytesview payload, bool sizeOnly)
{
    xmqttpacket packet;
    size_t size;
    if (!xmqttPacketInit(XMQTT_PACKET_PUBLISH, &packet)) return false;
    packet.Flags = 2;
    packet.Identifier = 7;
    packet.Body.Publish.Topic = XRT_STR_LITERAL("t");
    packet.Body.Publish.Payload = payload;
    if (sizeOnly)
        return xmqttPacketSize311(&packet, XMQTT_CLIENT_TO_SERVER, config, &size) && size == 10;
    if (output)
        return xmqttPacketWrite311(output, 10, &packet, XMQTT_CLIENT_TO_SERVER, config, &size) && size == 10;
    if (!xmqttPacketSize311(&packet, XMQTT_CLIENT_TO_SERVER, config, &size) || size != 10) return false;
    xbuffer* frame = xrtBufferCreate();
    if (!frame) return false;
    bool ok = xrtBufferResize(frame, size) &&
        xmqttPacketWrite311(frame->Data, size, &packet, XMQTT_CLIENT_TO_SERVER, config, NULL);
    xrtBufferDestroy(frame);
    return ok;
}

static bool inspect(int scenario, xbytesview wire, uint8_t* output)
{
    xmqttwireconfig config;
    xmqttfixedheader header;
    if (!xmqttWireConfigInit(&config)) return false;
    config.Version = XMQTT_VERSION_311;
    config.MaxPacketBytes = XMQTT_PACKET_MAX_BYTES;
    if (scenario != 1 && (xmqttHeaderRead(wire, &config, &header) != XMQTT_WIRE_DONE ||
        header.Type != XMQTT_PACKET_PUBLISH || header.PacketBytes != wire.Size)) return false;
    if (!scenario) return true;

    xmqttcodecconfig codec;
    if (!xmqttCodecConfigInit(&codec)) return false;
    codec.MaxPacketBytes = XMQTT_PACKET_MAX_BYTES;
    codec.MaxPayloadBytes = codec.MaxTopics = XMQTT_VARIABLE_MAX;
    if (scenario == 1) return publish(&codec, NULL, (xbytesview){(cbytes)"a\0b", 3}, false);
    xmqttpacket packet;
    if (xmqttPacketRead311(wire, XMQTT_CLIENT_TO_SERVER, &codec, NULL, &packet, NULL) != XMQTT_CODEC_DONE)
        return false;
    if (scenario == 7) {
        if (packet.Body.Publish.Payload.Size != 3) return false;
        memmove(output, packet.Body.Publish.Payload.Data, 3);
        return true;
    }
    if (scenario == 6)
        return wire.Size - packet.Body.Publish.Payload.Size == 7 && packet.Body.Publish.Payload.Size == 3;
    xbuffer* data = xrtBufferFrom(packet.Body.Publish.Payload);
    if (!data) return false;
    bool ok = data->Size == 3;
    xrtBufferDestroy(data);
    return ok;
}

double mqttCompatRun(int scenario, size_t count)
{
    static const uint8_t bytes[] = {0x32, 8, 0, 1, 't', 0, 7, 'a', 0, 'b'};
    xbytesview wire = {bytes, sizeof(bytes)};
    uint8_t output[sizeof(bytes)] = {0};
    uint8_t payload[] = {'a', 0, 'b'};
    xbytesview input = {scenario == 3 ? (cbytes)"a\0b" : payload, sizeof(payload)};
    double start = xrtTimer();
    if (scenario >= 3 && scenario <= 5) {
        for (size_t i = 0; i < count; ++i) {
            xmqttcodecconfig config;
            if (!xmqttCodecConfigInit(&config)) return -1;
            config.MaxPacketBytes = XMQTT_PACKET_MAX_BYTES;
            config.MaxPayloadBytes = config.MaxTopics = XMQTT_VARIABLE_MAX;
            if (!publish(&config, output, input, scenario == 5)) return -1;
        }
        return xrtTimer() - start;
    }
    for (size_t i = 0; i < count; ++i)
        if (!inspect(scenario, wire, output)) return -1;
    double elapsed = xrtTimer() - start;
    if (scenario == 7 && memcmp(output, "a\0b", 3)) return -1;
    return elapsed;
}
