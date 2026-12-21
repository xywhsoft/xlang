/* Run next to mqtt.xl with xl run mqtt_c.c. No broker is needed. */
#include "mqtt_311.h"

static void hex(const char* label, xbytesview bytes)
{
    printf("%s: ", label);
    for (size_t i = 0; i < bytes.Size; ++i) printf("%02x", (unsigned)bytes.Data[i]);
    putchar('\n');
}

int main(void)
{
    example_frame frame;
    xbytesview wire = encode(&frame, connect_packet(), XMQTT_CLIENT_TO_SERVER);
    hex("connect", wire);
    xmqttpacket value = decode(wire, XMQTT_CLIENT_TO_SERVER);
    printf("keepalive: %u\n", (unsigned)value.Body.Connect.KeepAlive);

    wire = encode(&frame, publish_packet(), XMQTT_CLIENT_TO_SERVER);
    hex("publish", wire);
    value = decode(wire, XMQTT_CLIENT_TO_SERVER);
    xstrview topic = value.Body.Publish.Topic;
    xbytesview payload = value.Body.Publish.Payload;
    printf("topic: %.*s\n", (int)topic.Size, topic.Data);
    printf("payload: %.*s\n", (int)payload.Size, (const char*)payload.Data);
    printf("packetId: %u\n", (unsigned)value.Identifier);

    xmqttsubscription entry = {xrtStrView("home/+/temp"), 1};
    value = packet(XMQTT_PACKET_SUBSCRIBE, 7);
    value.Body.Topics = (xmqttsubscriptionlist){&entry, 1};
    hex("subscribe", encode(&frame, value, XMQTT_CLIENT_TO_SERVER));
    const uint8 suback[] = {0x90, 3, 0, 7, 1};
    value = decode((xbytesview){suback, sizeof(suback)}, XMQTT_SERVER_TO_CLIENT);
    REQUIRE(value.Body.Reasons.Size == 1);
    printf("granted: %u\n", (unsigned)value.Body.Reasons.Data[0]);
    hex("puback", encode(&frame, packet(XMQTT_PACKET_PUBACK, 42), XMQTT_SERVER_TO_CLIENT));
    hex("ping", encode(&frame, packet(XMQTT_PACKET_PINGREQ, 0), XMQTT_CLIENT_TO_SERVER));
    hex("disconnect", encode(&frame, packet(XMQTT_PACKET_DISCONNECT, 0), XMQTT_CLIENT_TO_SERVER));

    /* Packet views borrow the input. Copy the binary payload before reusing frame. */
    const uint8 raw[] = {0, 0xff, 'a'};
    uint8 saved[sizeof(raw)];
    value = packet(XMQTT_PACKET_PUBLISH, 0);
    value.Body.Publish.Topic = xrtStrView("raw");
    value.Body.Publish.Payload = (xbytesview){raw, sizeof(raw)};
    wire = encode(&frame, value, XMQTT_CLIENT_TO_SERVER);
    value = decode(wire, XMQTT_CLIENT_TO_SERVER);
    REQUIRE(value.Body.Publish.Payload.Size == sizeof(saved));
    memcpy(saved, value.Body.Publish.Payload.Data, sizeof(saved));
    memset(&frame, 0, sizeof(frame));
    hex("binary", (xbytesview){saved, sizeof(saved)});

    const uint8 prefix[] = {0x30, 0x80, 1};
    xmqttwireconfig config;
    xmqttfixedheader header;
    REQUIRE(xmqttWireConfigInit(&config));
    REQUIRE(xmqttHeaderRead((xbytesview){prefix, sizeof(prefix)}, &config, &header) == XMQTT_WIRE_DONE);
    printf("frameSize: %u\n", (unsigned)header.PacketBytes);
    const uint8 ack[] = {0x20, 2, 0, 0};
    value = decode((xbytesview){ack, sizeof(ack)}, XMQTT_SERVER_TO_CLIENT);
    printf("connack: %u\n", (unsigned)value.Reason);
    puts("mqtt example: PASS");
    return 0;
}
