/* A single client and a loopback peer, one outstanding packet at a time. */
#include "mqtt_311.h"

/* TCP may split a packet. Read just the fixed header, then its exact remaining
 * length. The returned views borrow the caller's receive buffer. */
static xmqttpacket exchange(xnetstream* sender, xnetstream* receiver,
    xmqttdirection from, xmqttpacket value, example_frame* input)
{
    example_frame output;
    xbytesview wire = encode(&output, value, from);
    REQUIRE(xrtNetStreamSend(sender, wire.Data, wire.Size) == XNET_RESULT_OK);

    xmqttwireconfig config;
    xmqttfixedheader header;
    REQUIRE(xmqttWireConfigInit(&config));
    config.MaxPacketBytes = sizeof(input->bytes);
    input->size = 0;
    size_t total = 0;
    do {
        size_t count = total ? total - input->size : 1;
        REQUIRE(count <= sizeof(input->bytes) - input->size);
        xnetbytes* bytes = xrtNetStreamRecv(receiver, count, 5000, NULL);
        REQUIRE(bytes != NULL);
        xbytesview part = xrtNetBytesView(bytes);
        REQUIRE(part.Size > 0 && part.Size <= count);
        memcpy(input->bytes + input->size, part.Data, part.Size);
        input->size += part.Size;
        xrtNetBytesDestroy(bytes);
        if (!total) {
            xbytesview prefix = {input->bytes, input->size};
            xmqttwirestatus status = xmqttHeaderRead(prefix, &config, &header);
            REQUIRE(status != XMQTT_WIRE_ERROR);
            if (status == XMQTT_WIRE_DONE) total = header.PacketBytes;
        }
    } while (input->size != total);
    xmqttpacket result = decode((xbytesview){input->bytes, total}, from);
    REQUIRE(result.Type == value.Type);
    return result;
}

int main(void)
{
    xnetengineconfig config;
    xnetlistenconfig settings;
    xnetaddr address;
    xrtNetEngineConfigInit(&config);
    config.Workers = 1;
    xnetengine* engine = xrtNetEngineCreate(&config);
    REQUIRE(engine && xrtNetEngineStart(engine));
    xrtNetListenConfigInit(&settings);
    REQUIRE(xrtNetAddrLoopback(&settings.Address, XNET_FAMILY_IPV4, 0));
    xnetlistener* listener = xrtNetListen(engine, &settings, NULL, NULL, NULL);
    REQUIRE(listener && xrtNetListenerLocal(listener, &address));
    xnetstream* client = xrtNetStreamConnect(engine, &address, 0, &settings.Stream, NULL, NULL);
    REQUIRE(client && xrtNetStreamWait(client, XNET_STREAM_WAIT_OPEN, 5000, NULL));
    xnetstream* peer = xrtNetListenerAcceptWait(listener, 5000, NULL);
    REQUIRE(peer != NULL);

    example_frame input;
    xmqttpacket value = exchange(client, peer, XMQTT_CLIENT_TO_SERVER, connect_packet(), &input);
    xstrview id = value.Body.Connect.ClientId;
    printf("connect: %.*s\n", (int)id.Size, id.Data);
    value = exchange(peer, client, XMQTT_SERVER_TO_CLIENT, packet(XMQTT_PACKET_CONNACK, 0), &input);
    REQUIRE(value.Reason == 0);

    value = exchange(client, peer, XMQTT_CLIENT_TO_SERVER, publish_packet(), &input);
    xstrview topic = value.Body.Publish.Topic;
    xbytesview body = value.Body.Publish.Payload;
    printf("publish: %.*s=%.*s\n", (int)topic.Size, topic.Data, (int)body.Size, (const char*)body.Data);
    value = exchange(peer, client, XMQTT_SERVER_TO_CLIENT, packet(XMQTT_PACKET_PUBACK, value.Identifier), &input);
    REQUIRE(value.Identifier == 42);
    printf("puback: %u\n", (unsigned)value.Identifier);
    exchange(client, peer, XMQTT_CLIENT_TO_SERVER, packet(XMQTT_PACKET_DISCONNECT, 0), &input);

    /* The engine finishes asynchronous closes before it can be stopped. */
    REQUIRE(xrtNetStreamClose(client) && xrtNetStreamClose(peer));
    REQUIRE(xrtNetListenerClose(listener));
    xrtNetStreamDestroy(client);
    xrtNetStreamDestroy(peer);
    xrtNetListenerDestroy(listener);
    for (int i = 0; ; ++i) {
        xnetenginestats stats;
        REQUIRE(xrtNetEngineStats(engine, &stats));
        if (!stats.LiveObjects) break;
        REQUIRE(i < 5000);
        xrtSleep(1);
    }
    REQUIRE(xrtNetEngineStop(engine) && xrtNetEngineDestroy(engine));
    puts("mqtt TCP example: PASS");
    return 0;
}
