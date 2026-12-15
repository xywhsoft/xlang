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

int xrudpRecoveryReference(size_t count, int scenario, RudpSample* sample)
{
    xrudpackset history;
    xrudpack ack;
    xrudprtt timer;
    xrudpcongestion cc;
    xrudpsentwindow *held = NULL, *window = NULL;
    xrudpsentevent batch[2];
    xrudpackchange change;
    uint64_t value;
    const unsigned flags = XRUDP_SENT_ACK_ELICITING;
    unsigned char frame[28];
    size_t size, written;
    xrtRudpAckSetInit(&history);
    bool ok = xrtRudpAckSetRecord(&history, 1, 0) == XRUDP_OK &&
              xrtRudpAckSetEncode(&history, 25, frame, sizeof(frame), &size) == XRUDP_OK && size == 28 &&
              xrtRudpAckDecode(frame, size, &ack) == XRUDP_OK &&
              xrtRudpRttInit(&timer, 0, 25000) == XRUDP_OK &&
              xrtRudpCongestionInitAlgorithm(&cc, 0, XRUDP_CC_CUBIC) == XRUDP_OK &&
              xrtRudpSentCreate(2, &held) == XRUDP_OK && xrtRudpSentCreate(2, &window) == XRUDP_OK &&
              xrtRudpSentRecord(held, 1, 0, 1200, flags, 1) == XRUDP_OK;
    RudpSample before;
    xrudpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 0)
            ok = xrtRudpAckSetEncode(&history, 25, frame, sizeof(frame), &size) == XRUDP_OK && size == 28;
        else if (scenario == 1)
            ok = xrtRudpAckDecode(frame, sizeof(frame), &ack) == XRUDP_OK;
        else if (scenario == 2)
            ok = ack.Count > 0 && ack.Ranges[0].First == 1 && ack.Ranges[0].Last == 1;
        else if (scenario == 3)
            ok = xrtRudpRttSample(&timer, 40000, 2000) == XRUDP_OK;
        else if (scenario == 4)
            ok = xrtRudpRttPto(&timer, 1, &value) == XRUDP_OK && value == 2048000;
        else if (scenario == 5)
            ok = xrtRudpCongestionCanSend(&cc, i, 1000, 1200, flags, &value) == XRUDP_OK && value == i;
        else if (scenario == 6)
            ok = xrtRudpSentCheckAcknowledge(held, &ack, 100, &written, &change) == XRUDP_OK &&
                 written == 1 && change.NewlyAckedBytes == 1200;
        else if (scenario == 7)
            ok = xrtRudpSentAcknowledge(held, &ack, 100, NULL, 0, &written, &change) == XRUDP_BACKPRESSURE &&
                 written == 0;
        else if (scenario == 8) {
            xrtRudpAckSetInit(&history);
            ok = xrtRudpAckSetRecord(&history, i + 1, i) == XRUDP_OK &&
                 xrtRudpAckSetEncode(&history, i, frame, sizeof(frame), &size) == XRUDP_OK && size == 28 &&
                 xrtRudpAckDecode(frame, size, &ack) == XRUDP_OK &&
                 xrtRudpSentRecord(window, i + 1, i, 1200, flags, i) == XRUDP_OK &&
                 xrtRudpSentAcknowledge(window, &ack, i, batch, 2, &written, &change) == XRUDP_OK &&
                 written == 1 && change.NewlyAckedBytes == 1200 && batch[0].UserTag == i;
        } else if (scenario == 9 || scenario == 10) {
            uint64_t now = i * 10000;
            ok = xrtRudpSentRecord(window, i + 1, now, 1200, flags, i) == XRUDP_OK;
            if (ok && scenario == 10)
                ok = xrtRudpCongestionOnSent(&cc, i + 1, now, 1000, 1200, flags) == XRUDP_OK;
            ok = ok && xrtRudpSentDiscardPacket(window, i + 1, now, batch) == XRUDP_OK &&
                 batch[0].Kind == XRUDP_SENT_LOST;
            if (ok && scenario == 10)
                ok = xrtRudpCongestionApply(&cc, batch, 1, now, false) == XRUDP_OK;
        } else if (scenario == 11) {
            xrudpsentwindow* fresh = NULL;
            ok = xrtRudpSentCreate(2, &fresh) == XRUDP_OK;
            xrtRudpSentDestroy(fresh);
        } else {
            xrudpackset set;
            xrudpack decoded;
            xrudprtt rtt;
            xrudpcongestion state;
            xrtRudpAckSetInit(&set);
            ok = xrtRudpAckDecode(frame, sizeof(frame), &decoded) == XRUDP_OK &&
                 xrtRudpRttInit(&rtt, 0, 25000) == XRUDP_OK &&
                 xrtRudpCongestionInitAlgorithm(&state, 0, XRUDP_CC_CUBIC) == XRUDP_OK;
        }
    }
    double elapsed = xrtTimer() - start;
    xrudpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xrtRudpSentDestroy(window);
    xrtRudpSentDestroy(held);
    return ok;
}

int xrudpStreamReference(size_t count, int scenario, RudpSample* sample)
{
    static const unsigned char payload[] = "data";
    static const unsigned char input[] = {0, 0, 0, 4, 'd', 'a', 't', 'a'};
    static const unsigned char invalid[] = {0, 0, 0, 5, 'e', 'x', 't', 'r', 'a'};
    unsigned char output[8];
    xrudpreceive* rx = NULL;
    xrudptransmit* tx = NULL;
    xrudpmessage* decoder = NULL;
    xrudpreceiveframe parts[64];
    size_t n = 0;
    int ok = xrtRudpReceiveCreate(256, 256, &rx) == XRUDP_OK &&
             xrtRudpTransmitCreate(256, UINT64_MAX, &tx) == XRUDP_OK &&
             xrtRudpMessageCreate(4, &decoder) == XRUDP_OK;
    for (size_t i = 0; i < 64; ++i)
        parts[i] = (xrudpreceiveframe){rx, i, "x", 1, i == 1 || i == 63};
    if (scenario == 3) parts[1].Fin = false;
    if (ok && scenario == 7)
        ok = xrtRudpTransmitWrite(tx, payload, 4, &n) == XRUDP_OK && n == 4;
    if (ok && scenario == 11)
        ok = xrtRudpMessagePush(decoder, input, sizeof(input), &n) == XRUDP_OK && n == 8;
    RudpSample before;
    xrudpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        xrudpreceivechange rxChange;
        xrudpreceivebatchchange batch;
        xrudptransmitchange txChange;
        xrudptransmitframe frame;
        if (scenario == 0) {
            ok = xrtRudpReceiveCheck(rx, 0, payload, 4, true, &rxChange) == XRUDP_OK && rxChange.NewBytes == 4;
        } else if (scenario == 1) {
            ok = xrtRudpReceivePush(rx, 0, payload, 4, true, &rxChange) == XRUDP_OK && rxChange.NewBytes == 4 &&
                 xrtRudpReceiveRead(rx, output, sizeof(output), &n) == XRUDP_OK && n == 4 &&
                 xrtRudpReceiveRestart(rx, 256) == XRUDP_OK;
        } else if (scenario == 2 || scenario == 3) {
            size_t frames = scenario == 2 ? 2 : 64;
            ok = xrtRudpReceiveCheckBatch(parts, frames, 256, &batch) == XRUDP_OK &&
                 batch.NewBytes == frames && batch.NewFinals == 1;
        } else if (scenario == 4) {
            ok = xrtRudpReceivePushBatch(parts, 2, 2, &batch) == XRUDP_OK && batch.HighestDelta == 2 &&
                 xrtRudpReceiveRead(rx, output, sizeof(output), &n) == XRUDP_OK && n == 2 &&
                 xrtRudpReceiveRestart(rx, 256) == XRUDP_OK;
        } else if (scenario == 5) {
            ok = xrtRudpReceivePushBatch(parts, 2, 1, &batch) == XRUDP_MALFORMED;
        } else if (scenario == 6) {
            ok = xrtRudpTransmitWrite(tx, payload, 4, &n) == XRUDP_OK && n == 4 &&
                 xrtRudpTransmitCancel(tx, &txChange) == XRUDP_OK && txChange.ReleasedBytes == 4 &&
                 xrtRudpTransmitRestart(tx, UINT64_MAX) == XRUDP_OK;
        } else if (scenario == 7) {
            ok = xrtRudpTransmitPeek(tx, false, output, sizeof(output), &frame) == XRUDP_OK && frame.Size == 4;
        } else if (scenario == 8 || scenario == 9) {
            ok = scenario == 8 ? (xrtRudpTransmitWrite(tx, payload, 4, &n) == XRUDP_OK && n == 4)
                               : (xrtRudpTransmitMessageWrite(tx, payload, 4) == XRUDP_OK);
            ok = ok && xrtRudpTransmitPeek(tx, false, output, sizeof(output), &frame) == XRUDP_OK &&
                 frame.Size == (scenario == 8 ? 4u : 8u) &&
                 xrtRudpTransmitMarkSent(tx, frame.Offset, frame.Size, false, &txChange) == XRUDP_OK &&
                 txChange.HighestDelta == frame.Size &&
                 xrtRudpTransmitResolve(tx, frame.Offset, frame.Size, false, true, &txChange) == XRUDP_OK &&
                 txChange.ReleasedBytes == frame.Size;
        } else if (scenario == 10) {
            ok = xrtRudpMessagePush(decoder, input, sizeof(input), &n) == XRUDP_OK && n == 8 &&
                 xrtRudpMessageRead(decoder, output, sizeof(output), &n) == XRUDP_OK && n == 4;
        } else if (scenario == 11) {
            ok = xrtRudpMessageRead(decoder, NULL, 0, &n) == XRUDP_TRUNCATED && n == 4;
        } else if (scenario == 12) {
            ok = xrtRudpMessagePush(decoder, invalid, sizeof(invalid), &n) == XRUDP_MALFORMED && n == 4 &&
                 xrtRudpMessageRestart(decoder) == XRUDP_OK;
        } else {
            xrudpreceive* receiver = NULL;
            xrudptransmit* writer = NULL;
            xrudpmessage* reader = NULL;
            ok = xrtRudpReceiveCreate(256, 256, &receiver) == XRUDP_OK &&
                 xrtRudpTransmitCreate(256, UINT64_MAX, &writer) == XRUDP_OK &&
                 xrtRudpMessageCreate(4, &reader) == XRUDP_OK;
            xrtRudpMessageDestroy(reader);
            xrtRudpTransmitDestroy(writer);
            xrtRudpReceiveDestroy(receiver);
        }
    }
    double elapsed = xrtTimer() - start;
    xrudpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xrtRudpMessageDestroy(decoder);
    xrtRudpTransmitDestroy(tx);
    xrtRudpReceiveDestroy(rx);
    return ok;
}

int xrudpAddressReference(size_t count, int scenario, RudpSample* sample)
{
    xrudpaddress server = {4, 3478, 0, {127, 0, 0, 1}}, mapped = server;
    mapped.Port = 4040;
    unsigned char tx[12] = {1}, output[44], input[40];
    tx[11] = 7;
    xrudpaddress addresses[] = {server, mapped};
    uint16_t unknown[] = {17, 18};
    xrudpdiscovery job;
    xrudppunch sender;
    size_t n;
    uint64_t due;
    int ok = xrtRudpDiscoveryInit(&job, &server, 0, 0, true) == XRUDP_OK &&
             xrtRudpPunchInit(&sender, addresses, 2, 0, 0) == XRUDP_OK &&
             xrtRudpStunResponse(tx, &mapped, true, input, sizeof(input), &n) == XRUDP_OK && n == 40;
    if (ok && scenario == 7)
        ok = xrtRudpDiscoveryNext(&job, 1, output, sizeof(output), &n, &due) == XRUDP_OK &&
             n == 28 && xrtRudpDiscoverySent(&job, 1) == XRUDP_OK;
    RudpSample before;
    xrudpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        xrudpstunmessage packet;
        if (scenario == 0)
            ok = xrtRudpStunRequest(tx, true, output, sizeof(output), &n) == XRUDP_OK && n == 28;
        else if (scenario == 1)
            ok = xrtRudpStunIndication(tx, true, output, sizeof(output), &n) == XRUDP_OK && n == 28;
        else if (scenario == 2)
            ok = xrtRudpStunResponse(tx, &mapped, true, output, sizeof(output), &n) == XRUDP_OK && n == 40;
        else if (scenario == 3)
            ok = xrtRudpStunError(tx, 420, unknown, 2, true, output, sizeof(output), &n) == XRUDP_OK && n == 44;
        else if (scenario == 4)
            ok = xrtRudpStunDecode(input, sizeof(input), &packet) == XRUDP_OK &&
                 packet.Mapped.Port == 4040 && packet.Transaction[11] == 7;
        else if (scenario == 5)
            ok = xrtRudpStunDecode(input, sizeof(input) - 1, &packet) == XRUDP_TRUNCATED;
        else if (scenario == 6)
            ok = xrtRudpDiscoveryNext(&job, 1, output, sizeof(output), &n, &due) == XRUDP_OK && n == 28;
        else if (scenario == 7)
            ok = xrtRudpDiscoveryNext(&job, 2, output, sizeof(output), &n, &due) == XRUDP_TIMEOUT &&
                 n == 0 && due == 500001;
        else if (scenario == 8) {
            xrudpdiscoverystate state;
            ok = xrtRudpDiscoveryState(&job, &state) == XRUDP_OK &&
                 state.Server.Port == 3478 && state.DeadlineUs == 39500000;
        } else if (scenario == 9) {
            xrudpaddress target;
            uint32_t index;
            ok = xrtRudpPunchNext(&sender, 1, output, sizeof(output), &n, &target, &index, &due) == XRUDP_OK &&
                 n == 28 && target.Port == 3478 && index == 0;
        } else if (scenario == 10) {
            xrudppunchstate state;
            ok = xrtRudpPunchState(&sender, &state) == XRUDP_OK &&
                 state.Count == 2 && state.Candidates[1].Address.Port == 4040;
        } else if (scenario == 11) {
            ok = xrtRudpPunchInit(&sender, addresses, 2, 0, 0) == XRUDP_OK;
        } else if (scenario == 12) {
            xrudpdiscovery fresh;
            ok = xrtRudpDiscoveryInit(&fresh, &server, 0, 0, true) == XRUDP_OK;
            xrtSecureZero(&fresh, sizeof(fresh));
        } else {
            xrudppunch fresh;
            ok = xrtRudpPunchInit(&fresh, addresses, 2, 0, 0) == XRUDP_OK;
            xrtSecureZero(&fresh, sizeof(fresh));
        }
    }
    double elapsed = xrtTimer() - start;
    xrudpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xrtSecureZero(&sender, sizeof(sender));
    xrtSecureZero(&job, sizeof(job));
    return ok;
}

int xrudpCipherReference(size_t count, int scenario, RudpSample* sample)
{
    static const unsigned char a[32] = {1}, b[32] = {2}, idA[16] = {3}, idB[16] = {4};
    static const unsigned char ping[] = {1, 0, 0, 0}, digest[32] = {0};
    xrudpaddress address = {4, 4000, 0, {127, 0, 0, 1}};
    unsigned char packet[68], plain[4], token[40];
    xrudpcipher* sender = NULL;
    xrudpcipher* receiver = NULL;
    size_t n, m;
    int ok = xrtRudpCipherCreate(a, b, idA, idB, 0, &sender) == XRUDP_OK &&
             xrtRudpCipherCreate(b, a, idB, idA, 0, &receiver) == XRUDP_OK;
    if (ok && (scenario == 2 || scenario == 5)) {
        ok = xrtRudpCipherSeal(sender, ping, sizeof(ping), packet, sizeof(packet), &n) == XRUDP_OK && n == 68;
        if (ok && scenario == 5)
            ok = xrtRudpCipherOpen(receiver, packet, n, plain, sizeof(plain), &m) == XRUDP_OK && m == 4;
    } else if (ok && scenario >= 8 && scenario <= 10) {
        ok = xrtRudpCookieCreate(a, idA, digest, &address, 100, token, sizeof(token)) == XRUDP_OK;
    }
    RudpSample before;
    xrudpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 0) {
            xrudpcipherstate state;
            ok = xrtRudpCipherState(sender, &state) == XRUDP_OK && state.NextPacketNumber == 1;
        } else if (scenario == 1) {
            ok = xrtRudpCipherSeal(sender, ping, sizeof(ping), packet, sizeof(packet), &n) == XRUDP_OK && n == 68;
        } else if (scenario == 2) {
            ok = xrtRudpCipherInspect(receiver, packet, sizeof(packet), plain, sizeof(plain), &n) == XRUDP_OK && n == 4;
        } else if (scenario == 3) {
            ok = xrtRudpCipherSeal(sender, ping, sizeof(ping), packet, sizeof(packet), &n) == XRUDP_OK && n == 68 &&
                 xrtRudpCipherOpen(receiver, packet, n, plain, sizeof(plain), &m) == XRUDP_OK && m == 4;
        } else if (scenario == 4) {
            ok = xrtRudpCipherSeal(sender, ping, sizeof(ping), packet, sizeof(packet), &n) == XRUDP_OK && n == 68 &&
                 xrtRudpCipherOpen(receiver, packet, n, packet, sizeof(packet), &m) == XRUDP_OK && m == 4;
        } else if (scenario == 5) {
            ok = xrtRudpCipherOpen(receiver, packet, sizeof(packet), plain, sizeof(plain), &n) == XRUDP_DUPLICATE && n == 0;
        } else if (scenario == 6) {
            ok = xrtRudpCipherSeal(sender, ping, sizeof(ping), packet, sizeof(packet) - 1, &n) == XRUDP_LIMIT && n == 0;
        } else if (scenario == 7) {
            ok = xrtRudpCookieCreate(a, idA, digest, &address, 100, token, sizeof(token)) == XRUDP_OK;
        } else if (scenario == 8) {
            ok = xrtRudpCookieVerify(a, NULL, idA, digest, &address, 100, 5, token, sizeof(token)) == XRUDP_OK;
        } else if (scenario == 9) {
            ok = xrtRudpCookieVerify(b, a, idA, digest, &address, 100, 5, token, sizeof(token)) == XRUDP_OK;
        } else if (scenario == 10) {
            ok = xrtRudpCookieVerify(a, NULL, idA, digest, &address, 106, 5, token, sizeof(token)) == XRUDP_TIMEOUT;
        } else {
            xrudpcipher* fresh = NULL;
            ok = xrtRudpCipherCreate(a, b, idA, idB, 0, &fresh) == XRUDP_OK;
            if (ok && scenario == 12) ok = xrtRudpCipherUpdateKey(fresh) == XRUDP_OK;
            xrtRudpCipherDestroy(fresh);
        }
    }
    double elapsed = xrtTimer() - start;
    xrudpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xrtRudpCipherDestroy(receiver);
    xrtRudpCipherDestroy(sender);
    return ok;
}

static bool matchNoisePeer(const unsigned char* key, void* context)
{
    return xrtConstTimeEqual(key, context, XRUDP_KEY_SIZE);
}

int xrudpNoiseReference(size_t count, int scenario, RudpSample* sample)
{
    static const unsigned char a[32] = {8}, b[32] = {16}, idA[16] = {1}, idB[16] = {2};
    unsigned char pubA[32], pubB[32], first[99], second[50], small[3] = {0};
    unsigned char prologue[45] = "xlang-test-v1";
    prologue[13] = 1;
    prologue[29] = 2;
    const xrudpnoiseconfig init = { XRUDP_INITIATOR, a, pubB, prologue, sizeof(prologue), NULL, NULL };
    const xrudpnoiseconfig respond = { XRUDP_RESPONDER, b, pubA, prologue, sizeof(prologue), NULL, NULL };
    const xrudpnoiseconfig trust = { XRUDP_RESPONDER, b, NULL, prologue, sizeof(prologue), matchNoisePeer, pubA };
    const xrudpnoiseconfig decline = { XRUDP_RESPONDER, b, NULL, prologue, sizeof(prologue), matchNoisePeer, pubB };
    xrudpnoise *left = NULL, *right = NULL, *deny = NULL;
    size_t n, m;
    int ok = xrtX25519Public(a, pubA) && xrtX25519Public(b, pubB) &&
             xrtRudpNoiseCreate(&init, &left) == XRUDP_OK &&
             xrtRudpNoiseCreate(&respond, &right) == XRUDP_OK &&
             xrtRudpNoiseCreate(&decline, &deny) == XRUDP_OK;
    if (ok && (scenario == 3 || scenario == 7 || scenario == 10)) {
        ok = xrtRudpNoiseWrite(left, "one", 3, first, sizeof(first), &n) == XRUDP_OK && n == 99;
        if (ok && scenario == 3)
            ok = xrtRudpNoiseRead(right, first, n) == XRUDP_OK &&
                 xrtRudpNoiseWrite(right, "ok", 2, second, sizeof(second), &m) == XRUDP_OK && m == 50;
    }
    RudpSample before;
    xrudpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 0) {
            xrudpnoiseinfo state;
            ok = xrtRudpNoiseInfo(left, &state) == XRUDP_OK && state.MessageIndex == 0;
        } else if (scenario == 1 || scenario == 11) {
            ok = xrtRudpNoiseWrite(left, "one", 3, small, sizeof(small), &n) == XRUDP_LIMIT && n == 0;
        } else if (scenario == 2) {
            ok = xrtRudpNoiseRead(right, small, sizeof(small)) == XRUDP_TRUNCATED;
        } else if (scenario == 3) {
            ok = xrtRudpNoisePeerParameters(right, small, sizeof(small), &n) == XRUDP_OK && n == 3;
        } else if (scenario == 4) {
            ok = xrtX25519Public(a, pubA);
        } else if (scenario == 5) {
            xrudpnoise* fresh = NULL;
            ok = xrtRudpNoiseCreate(&respond, &fresh) == XRUDP_OK;
            xrtRudpNoiseDestroy(fresh);
        } else if (scenario == 6 || scenario == 10) {
            xrudpnoise* fresh = NULL;
            ok = xrtRudpNoiseCreate(&trust, &fresh) == XRUDP_OK;
            if (ok && scenario == 10) ok = xrtRudpNoiseRead(fresh, first, sizeof(first)) == XRUDP_OK;
            xrtRudpNoiseDestroy(fresh);
        } else if (scenario == 7) {
            ok = xrtRudpNoiseRead(deny, first, sizeof(first)) == XRUDP_AUTH_FAILED;
        } else {
            xrudpnoise *sender = NULL, *receiver = NULL;
            ok = xrtRudpNoiseCreate(&init, &sender) == XRUDP_OK && xrtRudpNoiseCreate(&respond, &receiver) == XRUDP_OK &&
                 xrtRudpNoiseWrite(sender, "one", 3, first, sizeof(first), &n) == XRUDP_OK && n == 99 &&
                 xrtRudpNoiseRead(receiver, first, sizeof(first)) == XRUDP_OK &&
                 xrtRudpNoiseWrite(receiver, "ok", 2, second, sizeof(second), &m) == XRUDP_OK && m == 50 &&
                 xrtRudpNoiseRead(sender, second, sizeof(second)) == XRUDP_OK;
            if (ok && scenario == 9) {
                xrudpcipher *tx = NULL, *rx = NULL;
                ok = xrtRudpNoiseCreateCipher(sender, idA, idB, 0, &tx) == XRUDP_OK &&
                     xrtRudpNoiseCreateCipher(receiver, idB, idA, 0, &rx) == XRUDP_OK;
                xrtRudpCipherDestroy(tx);
                xrtRudpCipherDestroy(rx);
            }
            xrtRudpNoiseDestroy(receiver);
            xrtRudpNoiseDestroy(sender);
        }
    }
    double elapsed = xrtTimer() - start;
    xrudpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xrtRudpNoiseDestroy(deny);
    xrtRudpNoiseDestroy(right);
    xrtRudpNoiseDestroy(left);
    return ok;
}

int xrudpHandshakeReference(size_t count, int scenario, RudpSample* sample)
{
    static const unsigned char a[32] = {8}, b[32] = {16}, key[32] = {3}, scope[16] = {7}, context[32] = {9};
    const xrudpaddress source = {4, 42000, 0, {198, 51, 100, 2}};
    xrudpaddress moved = source;
    moved.Port = 42001;
    unsigned char pubA[32], pubB[32], hello[144], retry[136], first[312], second[128], proof[76], reply[104];
    unsigned char encoded[32], small[1];
    xrudpparameters parameters;
    xrtRudpParametersDefault(&parameters);
    const xrudphandshakeconfig init = {a, NULL, pubB, scope, context, NULL, NULL, parameters, 0};
    const xrudphandshakeconfig pin = {b, pubB, pubA, scope, context, NULL, NULL, parameters, 0};
    const xrudphandshakeconfig trust = {b, pubB, NULL, scope, context, matchNoisePeer, pubA, parameters, 0};
    xrudphandshake *client = NULL, *slot = NULL;
    size_t n;
    uint64_t due;
    const uint64_t now = 100;
    int ok = xrtX25519Public(a, pubA) && xrtX25519Public(b, pubB) &&
             xrtRudpParametersEncode(&parameters, encoded, sizeof(encoded)) == XRUDP_OK &&
             xrtRudpHandshakeCreate(&init, now, &client) == XRUDP_OK;
    if (ok && (scenario == 4 || (scenario >= 6 && scenario <= 10))) {
        ok = xrtRudpHandshakeNext(client, now, hello, sizeof(hello), &n, &due) == XRUDP_OK && n == 144;
        if (ok && (scenario == 7 || scenario == 9 || scenario == 10))
            ok = xrtRudpHandshakeRetry(key, scope, pubB, &source, now, hello, n, retry, sizeof(retry), &n) == XRUDP_OK &&
                 n == 136 && xrtRudpHandshakeInput(client, retry, n, now) == XRUDP_OK &&
                 xrtRudpHandshakeNext(client, now, first, sizeof(first), &n, &due) == XRUDP_OK && n == 312;
    }
    RudpSample before;
    xrudpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 0) {
            xrudpparameters value;
            xrtRudpParametersDefault(&value);
            ok = value.StreamCredit == 65536;
        } else if (scenario == 1) {
            ok = xrtRudpParametersEncode(&parameters, encoded, sizeof(encoded)) == XRUDP_OK;
        } else if (scenario == 2) {
            xrudpparameters value;
            ok = xrtRudpParametersDecode(encoded, sizeof(encoded), &value) == XRUDP_OK && value.StreamCredit == 65536;
        } else if (scenario == 3) {
            xrudphandshakeinfo state;
            ok = xrtRudpHandshakeInfo(client, &state) == XRUDP_OK && state.Phase == XRUDP_HANDSHAKE_RETRY;
        } else if (scenario == 4) {
            ok = xrtRudpHandshakeNext(client, now, hello, sizeof(hello), &n, &due) == XRUDP_TIMEOUT && !n && due == 250100;
        } else if (scenario == 5) {
            ok = xrtRudpHandshakeNext(client, now, small, sizeof(small), &n, &due) == XRUDP_LIMIT && !n && due == now;
        } else if (scenario == 6) {
            ok = xrtRudpHandshakeRetry(key, scope, pubB, &source, now, hello, sizeof(hello), retry, sizeof(retry), &n)
                 == XRUDP_OK && n == 136;
        } else if (scenario == 7) {
            ok = xrtRudpHandshakeAccept(&pin, key, NULL, &moved, now, first, sizeof(first), &slot) == XRUDP_AUTH_FAILED;
        } else if (scenario == 8) {
            xrudphandshake* fresh = NULL;
            ok = xrtRudpHandshakeCreate(&init, now, &fresh) == XRUDP_OK;
            xrtRudpHandshakeDestroy(fresh);
        } else if (scenario == 9 || scenario == 10) {
            xrudphandshake* server = NULL;
            ok = xrtRudpHandshakeAccept(scenario == 9 ? &pin : &trust, key, NULL, &source, now,
                                        first, sizeof(first), &server) == XRUDP_OK;
            xrtRudpHandshakeDestroy(server);
        } else {
            xrudphandshake *sender = NULL, *receiver = NULL;
            ok = xrtRudpHandshakeCreate(&init, now, &sender) == XRUDP_OK &&
                 xrtRudpHandshakeNext(sender, now, hello, sizeof(hello), &n, &due) == XRUDP_OK && n == 144 &&
                 xrtRudpHandshakeRetry(key, scope, pubB, &source, now, hello, n, retry, sizeof(retry), &n) == XRUDP_OK &&
                 n == 136 && xrtRudpHandshakeInput(sender, retry, n, now) == XRUDP_OK &&
                 xrtRudpHandshakeNext(sender, now, first, sizeof(first), &n, &due) == XRUDP_OK && n == 312 &&
                 xrtRudpHandshakeAccept(&pin, key, NULL, &source, now, first, n, &receiver) == XRUDP_OK &&
                 xrtRudpHandshakeNext(receiver, now, second, sizeof(second), &n, &due) == XRUDP_OK && n == 128 &&
                 xrtRudpHandshakeInput(sender, second, n, now) == XRUDP_OK &&
                 xrtRudpHandshakeNext(sender, now, proof, sizeof(proof), &n, &due) == XRUDP_OK && n == 76 &&
                 xrtRudpHandshakeInput(receiver, proof, n, now) == XRUDP_OK &&
                 xrtRudpHandshakeNext(receiver, now, reply, sizeof(reply), &n, &due) == XRUDP_OK && n == 104 &&
                 xrtRudpHandshakeInput(sender, reply, n, now) == XRUDP_OK;
            if (ok && scenario == 12) {
                xrudpcipher *tx = NULL, *rx = NULL;
                ok = xrtRudpHandshakeTakeCipher(sender, &tx) == XRUDP_OK &&
                     xrtRudpHandshakeTakeCipher(receiver, &rx) == XRUDP_OK;
                xrtRudpCipherDestroy(tx);
                xrtRudpCipherDestroy(rx);
            }
            xrtRudpHandshakeDestroy(receiver);
            xrtRudpHandshakeDestroy(sender);
        }
    }
    double elapsed = xrtTimer() - start;
    xrudpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xrtRudpHandshakeDestroy(slot);
    xrtRudpHandshakeDestroy(client);
    return ok;
}

typedef struct SessionOutput {
    unsigned char Data[1200];
    size_t Length;
} SessionOutput;

static xrudpresult refuseSession(const void* data, size_t size, void* user)
{
    (void)data; (void)size; (void)user;
    return XRUDP_BACKPRESSURE;
}

static xrudpresult admitSession(const void* data, size_t size, void* user)
{
    SessionOutput* out = user;
    if (size > sizeof(out->Data)) return XRUDP_IO_ERROR;
    out->Length = size;
    memcpy(out->Data, data, size);
    return XRUDP_OK;
}

static bool sessionProtectors(xrudpcipher** tx, xrudpcipher** rx)
{
    static const unsigned char keys[2][32] = {{3}, {11}}, ids[2][16] = {{7}, {19}};
    static const unsigned char proof[12] = {1,0,0,0,12,0,0,4,0,0,0,1};
    unsigned char pa[76], pb[76], plain[12];
    size_t a, b, n;
    return xrtRudpCipherCreate(keys[0], keys[1], ids[0], ids[1], 0, tx) == XRUDP_OK &&
           xrtRudpCipherCreate(keys[1], keys[0], ids[1], ids[0], 0, rx) == XRUDP_OK &&
           xrtRudpCipherSeal(*tx, proof, sizeof(proof), pa, sizeof(pa), &a) == XRUDP_OK && a == 76 &&
           xrtRudpCipherSeal(*rx, proof, sizeof(proof), pb, sizeof(pb), &b) == XRUDP_OK && b == 76 &&
           xrtRudpCipherOpen(*tx, pb, b, plain, sizeof(plain), &n) == XRUDP_OK && n == 12 &&
           xrtRudpCipherOpen(*rx, pa, a, plain, sizeof(plain), &n) == XRUDP_OK && n == 12;
}

int xrudpSessionReference(size_t count, int scenario, RudpSample* sample)
{
    uint64_t now = 100;
    xrudpsessionconfig cfg, right, full;
    xrtRudpSessionConfigInit(&cfg);
    cfg.Peer.MaxStreams = 1;
    right = cfg;
    right.Role = XRUDP_RESPONDER;
    full = cfg;
    full.StreamCapacity = full.Local.MaxStreams = full.Peer.MaxStreams = 2;
    full.Local.MaxMessageSize = full.Peer.MaxMessageSize = 508;
    xrtRudpDatagramConfigInit(&full.Datagrams);
    xrudpstreamconfig stream;
    xrtRudpStreamConfigInit(&stream);
    stream.Kind = XRUDP_STREAM_MESSAGES;
    xrudpdatagramchannel channel;
    xrtRudpDatagramChannelInit(&channel);
    channel.Id = 1;
    uint32_t id = 1;
    xrudpcipher *a = NULL, *b = NULL;
    xrudpsession* slot = NULL;
    bool ok = sessionProtectors(&a, &b) &&
              xrtRudpSessionCreate(&full, a, now, refuseSession, NULL, &slot) == XRUDP_OK;
    if (!ok) xrtRudpCipherDestroy(a);
    xrtRudpCipherDestroy(b);
    if (ok) ok = xrtRudpSessionDatagramConfigure(slot, &channel) == XRUDP_OK;
    size_t n = 0;
    unsigned char scratch[3];
    const unsigned char payload[3] = {'a','b','c'};
    SessionOutput wire;
    if (ok && scenario == 8) ok = xrtRudpSessionStreamOpen(slot, &stream, &id) == XRUDP_OK;
    if (ok && scenario == 10) ok = xrtRudpSessionWrite(slot, payload, 3, &n) == XRUDP_OK && n == 3;
    RudpSample before;
    xrudpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; ok && i < count; ++i) {
        uint64_t due;
        if (scenario == 0) {
            xrudpsessionconfig config;
            xrtRudpSessionConfigInit(&config);
            ok = config.PacketCapacity == 128;
        } else if (scenario == 1) {
            ok = xrtRudpSessionAllocationSize(&full, &n) == XRUDP_OK && n > 0;
        } else if (scenario == 2) {
            xrudpsessionstate state;
            ok = xrtRudpSessionState(slot, &state) == XRUDP_OK && state.ActiveStreams == 1;
        } else if (scenario == 3) {
            xrudpstreamstate info;
            ok = xrtRudpSessionStreamState(slot, id, &info) == XRUDP_OK && info.Id == id;
        } else if (scenario == 4) {
            xrudpstreamevent event;
            ok = xrtRudpSessionStreamNextEvent(slot, &event) == XRUDP_DONE;
        } else if (scenario == 5) {
            ok = xrtRudpSessionRead(slot, scratch, sizeof(scratch), &n) == XRUDP_BACKPRESSURE && n == 0;
        } else if (scenario == 6) {
            ok = xrtRudpSessionPoll(slot, now, &due) == XRUDP_OK && due > now;
        } else if (scenario == 7) {
            ok = xrtRudpSessionWrite(slot, payload, 3, &n) == XRUDP_OK && n == 3;
        } else if (scenario == 8) {
            ok = xrtRudpSessionMessageWrite(slot, id, payload, 3) == XRUDP_OK;
        } else if (scenario == 9) {
            xrudpdatagramchannelstate current;
            ok = xrtRudpSessionDatagramChannelState(slot, channel.Id, &current) == XRUDP_OK && current.Config.Id == channel.Id;
        } else if (scenario == 10) {
            ok = xrtRudpSessionPoll(slot, now, &due) == XRUDP_OK && due > now;
            if (ok) now = due;
        } else if (scenario == 11) {
            /* A borrowed function pointer and context require no registration in C. */
            xrudpsessionsendproc send = refuseSession;
            ok = send != NULL;
        } else {
            xrudpcipher *tx = NULL, *rx = NULL;
            xrudpsession *sender = NULL, *receiver = NULL;
            ok = sessionProtectors(&tx, &rx) &&
                 xrtRudpSessionCreate(&cfg, tx, now, admitSession, &wire, &sender) == XRUDP_OK;
            if (ok) tx = NULL;
            if (ok && scenario == 13) {
                ok = xrtRudpSessionCreate(&right, rx, now, refuseSession, NULL, &receiver) == XRUDP_OK;
                if (ok) rx = NULL;
                wire.Length = 0;
                ok = ok && xrtRudpSessionWrite(sender, payload, 3, &n) == XRUDP_OK && n == 3 &&
                     xrtRudpSessionPoll(sender, now, &due) == XRUDP_OK && wire.Length > 64 &&
                     xrtRudpSessionInput(receiver, wire.Data, wire.Length, now) == XRUDP_OK &&
                     xrtRudpSessionRead(receiver, scratch, sizeof(scratch), &n) == XRUDP_OK && n == 3;
                xrtRudpSessionDestroy(receiver);
            }
            xrtRudpSessionDestroy(sender);
            xrtRudpCipherDestroy(rx);
            xrtRudpCipherDestroy(tx);
        }
    }
    double elapsed = xrtTimer() - start;
    xrudpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    if (ok && scenario == 10) {
        xrudpsessionstate state;
        ok = xrtRudpSessionState(slot, &state) == XRUDP_OK && state.OutputBackpressure == count;
    }
    xrtRudpSessionDestroy(slot);
    return ok;
}

static void unexpectedDiscovery(xrudpendpoint* e, uint64_t id, const xrudpdiscoverystate* result,
                                const xerror* error, void* context)
{
    (void)e; (void)id; (void)result; (void)error;
    *(bool*)context = true;
}

/* Called on the confirmed initiator's worker. No other operation on
 * this pair can run until this benchmark returns to the event loop. */
int xrudpEndpointReference(xrudpendpoint* endpoint, xrudppeer* peer, size_t count, int scenario, RudpSample* sample)
{
    unsigned char output[3] = {97, 98, 99};
    const char* payload = "abc";
    bool called = false;
    xnetaddr invalid;
    if (!xrtNetAddrLoopback(&invalid, XNET_FAMILY_IPV4, 0)) return 0;
    xrudpoperation request;
    xrtRudpOperationInit(&request);
    request.Capacity = 3;
    RudpSample before;
    int ok = 1;
    xrudpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        size_t n = 0;
        if (scenario == 0) {
            xrudpendpointconfig config;
            xrtRudpEndpointConfigInit(&config);
            ok = config.MaxPeers == 64 && config.Session.DiscoverMtu;
        } else if (scenario == 1) {
            xrudpoperation op;
            xrtRudpOperationInit(&op);
            ok = op.Kind == XRUDP_OPERATION_READ && op.Capacity == 4096;
        } else if (scenario == 2) {
            ok = xrtRudpEndpointState(endpoint) == XRUDP_ENDPOINT_OPEN;
        } else if (scenario == 3) {
            xrudpendpointinfo info;
            ok = xrtRudpEndpointInfo(endpoint, &info) == XRUDP_OK && info.Local.Port != 0;
        } else if (scenario == 4) {
            xrudpendpoint* owned = xrtRudpEndpointRef(endpoint);
            ok = owned != NULL;
            xrtRudpEndpointDestroy(owned);
        } else if (scenario == 5) {
            xrudpcheckstate state;
            ok = xrtRudpEndpointCheckInfo(endpoint, &state) == XRUDP_OK && !state.Active;
        } else if (scenario == 6) {
            xrudpasyncstate state;
            ok = xrtRudpEndpointAsyncState(endpoint, &state) == XRUDP_OK && state.Limit == 64;
        } else if (scenario == 7) {
            ok = xrtRudpPeerState(peer) == XRUDP_PEER_CONFIRMED;
        } else if (scenario == 8) {
            xrudphandshakeinfo info;
            xnetaddr address;
            ok = xrtRudpPeerInfo(peer, &info, &address) == XRUDP_OK && address.Port != 0;
        } else if (scenario == 9) {
            xrudpsessionstate state;
            ok = xrtRudpPeerSessionState(peer, &state) == XRUDP_OK;
        } else if (scenario == 10) {
            xrudppeer* owned = xrtRudpPeerRef(peer);
            ok = owned != NULL;
            xrtRudpPeerDestroy(owned);
        } else if (scenario == 11) {
            ok = xrtRudpPeerRead(peer, output, sizeof(output), &n) == XRUDP_BACKPRESSURE && n == 0;
        } else if (scenario == 12) {
            ok = xrtRudpPeerWrite(peer, payload, 3, &n) == XRUDP_OK && n == 3;
        } else if (scenario == 13) {
            xfuture* future = xrtRudpPeerSubmitAsync(peer, &request);
            ok = future && xrtFutureCancel(future);
            xrtFutureDestroy(future);
        } else if (scenario == 14) {
            uint64_t id = 0;
            ok = xrtRudpEndpointDiscover(endpoint, &invalid, 1000, true, unexpectedDiscovery, &called, &id) ==
                XRUDP_ARGUMENT && !id;
        } else if (scenario == 15) {
            ok = xrtRudpPeerWrite(peer, "abc", 3, &n) == XRUDP_OK && n == 3;
        } else if (scenario == 16) {
            ok = xrtRudpPeerWrite(peer, output, sizeof(output), &n) == XRUDP_OK && n == 3;
        } else ok = 0;
    }
    double elapsed = xrtTimer() - start;
    xrudpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok && !called;
}
