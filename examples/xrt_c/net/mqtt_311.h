/* Both examples use MQTT 3.1.1 and keep the backing bytes alive while decoding. */
#ifndef XL_EXAMPLE_MQTT_311_H
#define XL_EXAMPLE_MQTT_311_H

#define XRT_MODULE_ALL
#include "xrt.h"
#define XMQTT_MODULE_XMQTT_WIRE
#define XMQTT_MODULE_XMQTT_CODEC311
#define XMQTT_IMPLEMENTATION
#include "../../../extlibs/xmqtt/vendor/xmqtt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(expr) do { if (!(expr)) { \
    fprintf(stderr, "MQTT example failed at line %d: %s\n", __LINE__, #expr); \
    exit(1); \
} } while (0)

typedef struct example_frame {
    uint8 bytes[4096];
    size_t size;
} example_frame;

static xmqttpacket packet(xmqttpackettype type, uint16 id)
{
    xmqttpacket value;
    REQUIRE(xmqttPacketInit(type, &value));
    value.Identifier = id;
    return value;
}

static xmqttpacket connect_packet(void)
{
    xmqttpacket value = packet(XMQTT_PACKET_CONNECT, 0);
    value.Body.Connect.ClientId = xrtStrView("sensor-1");
    value.Body.Connect.CleanStart = true;
    value.Body.Connect.KeepAlive = 0;
    return value;
}

static xmqttpacket publish_packet(void)
{
    xmqttpacket value = packet(XMQTT_PACKET_PUBLISH, 42);
    value.Flags = 2; /* QoS 1 */
    value.Body.Publish.Topic = xrtStrView("home/temp");
    value.Body.Publish.Payload = (xbytesview){(cbytes)"22.5", 4};
    return value;
}

static xbytesview encode(example_frame* frame, xmqttpacket value, xmqttdirection from)
{
    xmqttcodecconfig config;
    REQUIRE(xmqttCodecConfigInit(&config));
    REQUIRE(xmqttPacketWrite311(frame->bytes, sizeof(frame->bytes), &value, from, &config, &frame->size));
    return (xbytesview){frame->bytes, frame->size};
}

static xmqttpacket decode(xbytesview bytes, xmqttdirection from)
{
    xmqttcodecconfig config;
    xmqttpacket value;
    REQUIRE(xmqttCodecConfigInit(&config));
    REQUIRE(xmqttPacketRead311(bytes, from, &config, NULL, &value, NULL) == XMQTT_CODEC_DONE);
    return value;
}

#endif
