#include "reference.h"
#include <string.h>

void xrudpSampleHeap(RudpSample* sample)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *sample = (RudpSample){0, snapshot.AllocCount, snapshot.ReallocCount};
}

int xrudpSampleReference(size_t count, int scenario, RudpSample* sample)
{
    static const unsigned char golden[] = {
        'X','R','U','D','P','0','0','1',1,0,0,3,0,0,0,0,
        1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,
        1,2,3,4,5,6,7,8,0,0,0,0,0,0,0,0,'a','b','c'
    };
    static const unsigned char frames[] = {1,0,0,0,0,0,0,2,0,0};
    unsigned char encoded[sizeof(golden)], received[3];
    xrudpwireheader header = {
        .Type = XRUDP_PACKET_HELLO, .PayloadSize = 3,
        .ConnectionId = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16},
        .PacketNumber = UINT64_C(0x0102030405060708)
    };
    xrudpreplay replay;
    xrtRudpReplayInit(&replay);
    xrudpdatagramconfig config;
    xrtRudpDatagramConfigInit(&config);
    config.Channels = config.SendCapacity = config.ReceiveCapacity = 1;
    config.PayloadCapacity = 8;
    xrudpdatagramchannel channel;
    xrtRudpDatagramChannelInit(&channel);
    channel.Id = 1;
    channel.Mode = XRUDP_DATAGRAM_ORDERED;
    xrudpdatagrams *held = NULL, *queue = NULL;
    uint64_t sequence;
    bool ok = xrtRudpDatagramCreate(&config, &held) == XRUDP_OK &&
              xrtRudpDatagramCreate(&config, &queue) == XRUDP_OK &&
              xrtRudpDatagramConfigure(held, &channel) == XRUDP_OK &&
              xrtRudpDatagramConfigure(queue, &channel) == XRUDP_OK &&
              xrtRudpDatagramWrite(held, 1, "abc", 3, 0, 0, &sequence) == XRUDP_OK && sequence == 1;
    RudpSample before;
    xrudpdatagramview view;
    xrudpdatagraminfo info;
    xrudpwirepacket packet;
    size_t size;
    xrudpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 0)
            ok = xrtRudpPacketDecode(golden, sizeof(golden), &packet) == XRUDP_OK &&
                 packet.Header.PacketNumber == header.PacketNumber && packet.Payload == golden + 48;
        else if (scenario == 1)
            ok = xrtRudpPacketEncode(encoded, sizeof(encoded), &size, &header, "abc", 3) == XRUDP_OK && size == 51;
        else if (scenario == 2)
            ok = xrtRudpFramesValidate(frames, sizeof(frames), &size) == XRUDP_OK && size == 2;
        else if (scenario == 3)
            ok = xrtRudpReplayAccept(&replay, i + 1) == XRUDP_OK;
        else if (scenario == 4) {
            xrudpreplay fresh;
            xrtRudpReplayInit(&fresh);
            ok = xrtRudpReplayAccept(&fresh, 1) == XRUDP_OK;
        } else if (scenario == 5)
            ok = xrtRudpDatagramPeekSend(held, &view) == XRUDP_OK && view.Info.Ticket == 1;
        else if (scenario == 6)
            ok = xrtRudpDatagramPeekSend(held, &view) == XRUDP_OK && view.Info.Ticket == 1 &&
                 view.Info.Size == 3 && !memcmp(view.Data, "abc", 3);
        else if (scenario == 7)
            ok = xrtRudpDatagramWrite(queue, 1, "abc", 3, i, 0, &sequence) == XRUDP_OK && sequence == i + 1 &&
                 xrtRudpDatagramPeekSend(queue, &view) == XRUDP_OK &&
                 xrtRudpDatagramSent(queue, view.Info.Ticket, 91) == XRUDP_OK;
        else if (scenario == 8)
            ok = xrtRudpDatagramInput(queue, 1, true, i + 1, "abc", 3, i) == XRUDP_OK &&
                 xrtRudpDatagramRead(queue, received, sizeof(received), i, &info) == XRUDP_OK && info.Sequence == i + 1;
        else if (scenario == 9)
            ok = xrtRudpDatagramWrite(held, 1, "abc", 3, i, 0, &sequence) == XRUDP_BACKPRESSURE;
        else if (scenario == 10)
            ok = xrtRudpPacketDecode("XRUDP000", 8, &packet) == XRUDP_PROTOCOL_MISMATCH;
        else {
            xrudpdatagrams* fresh = NULL;
            ok = xrtRudpDatagramCreate(&config, &fresh) == XRUDP_OK;
            xrtRudpDatagramDestroy(fresh);
        }
    }
    double elapsed = xrtTimer() - start;
    xrudpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xrtRudpDatagramDestroy(queue);
    xrtRudpDatagramDestroy(held);
    return ok;
}
