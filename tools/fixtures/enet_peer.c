/* Independent upstream ENet peer. This program does not include the xlang binding. */
#include <enet/enet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int reply(ENetPeer *peer, unsigned char channel, const void *data, size_t length) {
    ENetPacket *packet = enet_packet_create(data, length, ENET_PACKET_FLAG_RELIABLE);
    if (!packet) return 0;
    if (enet_peer_send(peer, channel, packet) == 0) return 1;
    enet_packet_destroy(packet);
    return 0;
}

static int serve(ENetHost *server) {
    const unsigned char pattern[] = {0, 255, 'e', 'n', 'e', 't', '/', '\n'};
    const char marker[] = "xlang-enet-prove-retry";
    unsigned step = 0, ordered = 0;
    ENetEvent event;
    enet_uint32 start = enet_time_get();
    while (enet_time_get() - start < 120000) {
        int code = enet_host_service(server, &event, 100);
        if (code < 0) return 2;
        if (!code) continue;
        if (event.type == ENET_EVENT_TYPE_CONNECT) {
            if (step || event.data != 0xf1234567u || event.peer->channelCount != 3) return 3;
            step = 1;
        } else if (event.type == ENET_EVENT_TYPE_RECEIVE) {
            ENetPacket *packet = event.packet;
            int valid = (packet->flags & ENET_PACKET_FLAG_RELIABLE) != 0;
            if (step == 1) {
                valid = valid && event.channelID == 1 && packet->dataLength == sizeof(marker) - 1 &&
                    !memcmp(packet->data, marker, sizeof(marker) - 1) && reply(event.peer, 1, "ack", 3);
                step = 2;
            } else if (step == 2) {
                valid = valid && event.channelID == 2 && packet->dataLength == 131072;
                for (size_t i = 0; valid && i < packet->dataLength; ++i)
                    valid = packet->data[i] == pattern[i % sizeof(pattern)];
                if (valid) valid = reply(event.peer, 2, packet->data, packet->dataLength);
                step = 3;
            } else if (step == 3) {
                char expected[32];
                int n = snprintf(expected, sizeof(expected), "seq/%u", ordered);
                valid = valid && event.channelID == 0 && packet->dataLength == (size_t)n &&
                    !memcmp(packet->data, expected, (size_t)n);
                if (++ordered == 128) {
                    valid = valid && reply(event.peer, 0, "ordered", 7);
                    step = 4;
                }
            } else valid = 0;
            enet_packet_destroy(packet);
            if (!valid) return 4;
        } else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
            if (step != 4 || event.data != 0xfedcba98u) return 5;
            enet_host_flush(server);
            printf("OK bytes=131072 ordered=%u\n", ordered);
            return 0;
        }
    }
    return 6;
}

int main(int argc, char **argv) {
    if (argc != 2 || enet_initialize() != 0) return 7;
    ENetAddress addr = {0};
    if (enet_address_set_host_ip(&addr, "127.0.0.1") < 0) return 8;
    ENetHost *host = enet_host_create(&addr, 1, 3, 0, 0);
    if (!host || host->address.port == 0) return 9;
    FILE *ready = fopen(argv[1], "wb");
    if (!ready) return 10;
    fprintf(ready, "%u\n", (unsigned)host->address.port);
    if (fclose(ready)) return 11;
    int code = serve(host);
    enet_host_destroy(host);
    enet_deinitialize();
    return code;
}
