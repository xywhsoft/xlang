#include "reference.h"
#include <string.h>

void xsshSampleHeap(SshSample* sample)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *sample = (SshSample){0, snapshot.AllocCount, snapshot.ReallocCount};
}

int xsshSampleReference(size_t count, int scenario, SshSample* sample)
{
    static const unsigned char packet[] = {'*', 0, 0, 0, 3, 'a', 0, 'b'};
    static const unsigned char value[] = {'a', 0, 'b'};
    unsigned char output[sizeof(packet)];
    memcpy(output, packet, sizeof(packet));
    const xbytesview fields[] = {{value, sizeof(value)}, {packet, sizeof(packet)}};
    const xstrview preferred = {"green,blue,red", 14}, choices = {"red,blue", 8};
    const xstrview banner = {"info\nSSH-2.0-demo\r\n!", 20};
    SshSample before;
    bool ok = true;
    xsshSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0 || scenario == 1) {
            const unsigned char* data = scenario == 0 ? packet : output;
            xsshreader reader = {{data, sizeof(packet)}, 1};
            xbytesview result;
            ok = xrtSshReadString(&reader, &result) == XSSH_OK && result.Data == data + 5 &&
                 result.Size == 3 && reader.Position == 8;
        } else if (scenario == 2 || scenario == 3) {
            xsshwriter writer = {output, sizeof(output), 1};
            ok = xrtSshWriteString(&writer, fields[0]) == XSSH_OK && writer.Size == 8;
        } else if (scenario == 4) {
            xsshreader reader = {{packet, 6}, 1};
            xbytesview unused;
            ok = xrtSshReadString(&reader, &unused) == XSSH_NEED_MORE && reader.Position == 1;
        } else if (scenario == 5) {
            xstrview result;
            ok = xrtSshNameListFirstMatch(preferred, choices, &result) == XSSH_OK &&
                 result.Data == preferred.Data + 6 && result.Size == 4;
        } else if (scenario == 6) {
            xstrview line;
            size_t consumed;
            ok = xrtSshBannerRead(banner, &line, &consumed) == XSSH_OK &&
                 line.Data == banner.Data + 5 && line.Size == 12 && consumed == 19;
        } else if (scenario == 7) {
            xsshwriter writer = {output, sizeof(output), 1};
            ok = xrtSshWriterReserveInputs(&writer, 7, fields, 2) == XSSH_OK;
        } else if (scenario == 8) {
            xsshwriter writer = {output, sizeof(output), 0};
            ok = xrtSshWriteSignedMpint(&writer, fields[0], true) == XSSH_OK && writer.Size == 7;
        } else {
            xsshreader reader;
            ok = xrtSshReaderInit(&reader, fields[1]) && reader.Position == 0;
        }
        if (!ok) return 0;
    }
    double elapsed = xrtTimer() - start;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

static bool copyPadding(void* output, size_t length, void* context)
{
    const xbytesview* source = context;
    if (source->Size != length) return false;
    memcpy(output, source->Data, length);
    return true;
}

static bool rejectPadding(void* output, size_t length, void* context)
{
    (void)output;
    (void)length;
    (void)context;
    return false;
}

int xsshPacketReference(size_t count, int scenario, SshSample* sample)
{
    static const unsigned char packet[16] = {0, 0, 0, 12, 8, 'a', 'b', 'c', '1', '2', '3', '4', '5', '6', '7', '8'};
    unsigned char output[16];
    memcpy(output, packet, sizeof(packet));
    xbytesview payload = {packet + 5, 3}, padding = {packet + 8, 8};
    SshSample before;
    bool ok = true;
    xsshSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        uint32 sequence = 42;
        if (scenario == 0) {
            uint8 pad;
            uint32 size;
            ok = xrtSshPacketMeasure(3, 8, &pad, &size) == XSSH_OK && pad == 8 && size == 12;
        } else if (scenario == 1 || scenario == 2) {
            cbytes data = scenario == 1 ? packet : output;
            xsshreader reader = {{data, 16}, 0};
            xsshpacketview view;
            ok = xrtSshPacketRead(&reader, 8, 0, &sequence, &view) == XSSH_OK &&
                 view.Payload.Data == data + 5 && view.Padding.Size == 8 && sequence == 43 && reader.Position == 16;
        } else if (scenario == 7) {
            ok = xrtSshSecurePadding(output, sizeof(output), NULL);
        } else {
            xsshwriter writer = {output, sizeof(output), scenario == 5 ? 1u : 0u};
            if (scenario == 8) {
                ok = xrtSshPacketWriteSecure(&writer, payload, 8, &sequence) == XSSH_OK &&
                     sequence == 43 && writer.Size == 16;
            } else {
                xsshcode status = xrtSshPacketWrite(&writer, payload, 8, scenario == 9 ? NULL : &sequence,
                                                   scenario == 6 ? rejectPadding : copyPadding, &padding);
                if (scenario == 5) ok = status == XSSH_ERROR_SPACE && sequence == 42 && writer.Size == 1;
                else if (scenario == 6) ok = status == XSSH_ERROR_CALLBACK && sequence == 42 && writer.Size == 0;
                else ok = status == XSSH_OK && sequence == (scenario == 9 ? 42u : 43u) && writer.Size == 16;
            }
        }
        if (!ok) return 0;
    }
    double elapsed = xrtTimer() - start;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

int xsshCodecReference(size_t count, int scenario, SshSample* sample)
{
    static const unsigned char packet[16] = {0, 0, 0, 12, 8, 'a', 'b', 'c', '1', '2', '3', '4', '5', '6', '7', '8'};
    xbytesview payload = {packet + 5, 3}, padding = {packet + 8, 8};
    unsigned char output[16];
    xsshpacketcodec codec;
    if (xrtSshPacketCodecInit(&codec, 0) != XSSH_OK) return 0;
    SshSample before;
    xsshSampleHeap(&before);
    bool ok = true;
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        xsshpacketneed need;
        xsshreader reader = {{packet, sizeof(packet)}, 0};
        if (scenario == 0) {
            xsshpacketcodec fresh;
            ok = xrtSshPacketCodecInit(&fresh, 0) == XSSH_OK;
            xrtSshPacketCodecClear(&fresh);
        } else if (scenario == 1) {
            ok = xrtSshPacketCodecWriteMeasure(&codec, 3, &need) == XSSH_OK && need.WireSize == 16;
        } else if (scenario == 2) {
            ok = xrtSshPacketCodecInspect(&codec, &reader, &need) == XSSH_OK &&
                 need.WireSize == 16 && !need.PlainSize;
        } else if (scenario == 3) {
            xsshpacketview view;
            ok = xrtSshPacketCodecRead(&codec, &reader, &view, NULL, 0) == XSSH_OK &&
                 view.Payload.Data == packet + 5 && view.Payload.Size == 3 && reader.Position == 16;
        } else {
            xsshwriter writer = {output, sizeof(output), 0};
            ok = xrtSshPacketCodecWritePrepareWithPadding(&codec, &writer, payload, copyPadding, &padding) == XSSH_OK &&
                 writer.Size == 16 && (scenario == 4 ? xrtSshPacketCodecWriteCommit(&codec)
                                                    : xrtSshPacketCodecWriteAbort(&codec)) == XSSH_OK;
        }
    }
    double elapsed = xrtTimer() - start;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    ok = ok && !codec.WritePending && codec.ReadSequence == (scenario == 3 ? count : 0) &&
         codec.WriteSequence == (scenario == 4 ? count : 0);
    xrtSshPacketCodecClear(&codec);
    return ok;
}

int xsshChannelReference(size_t count, int scenario, SshSample* sample)
{
    xsshchannelwindow initial;
    xsshchannelstate opened;
    if (!xrtSshChannelWindowInit(&initial, 128, 32, 128, 32, 16) || !xrtSshChannelStateInit(&opened)) return 0;
    SshSample before;
    xsshSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xsshchannelwindow window = initial;
        xsshchannelstate state = opened;
        if (scenario == 0) {
            if (xrtSshChannelSendLimit(&window) != 32) return 0;
        } else if (scenario == 1) {
            if (xrtSshChannelSendCommit(&window, 24) != XSSH_OK ||
                xrtSshChannelSendAdjust(&window, 24) != XSSH_OK || window.SendWindow != 128) return 0;
        } else if (scenario == 2) {
            if (xrtSshChannelReceiveCommit(&window, 32) != XSSH_OK ||
                xrtSshChannelReceiveConsume(&window, 32) != XSSH_OK ||
                xrtSshChannelReceiveAdjustCommit(&window, 32) != XSSH_OK || window.ReceiveWindow != 128) return 0;
        } else if (scenario == 3) {
            if (xrtSshChannelLocalEofCommit(&state) != XSSH_OK ||
                xrtSshChannelRemoteCloseCommit(&state) != XSSH_OK ||
                xrtSshChannelLocalCloseCommit(&state) != XSSH_OK || !xrtSshChannelClosed(&state)) return 0;
        } else if (xrtSshChannelSendCommit(&window, 33) != XSSH_ERROR_ARGUMENT || window.SendWindow != 128) {
            return 0;
        }
    }
    double elapsed = xrtTimer() - start;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

/* Use a heap-owned queue and replaceable token storage on both sides. */
static xsshreplyqueue* openReplyQueue(void)
{
    xsshreplyqueue* queue = xrtMalloc(sizeof(*queue));
    if (!queue) return NULL;
    uint64* tokens = xrtMalloc(2 * sizeof(*tokens));
    if (!tokens || !xrtSshReplyQueueInit(queue, tokens, 2)) {
        if (tokens) xrtFree(tokens);
        xrtFree(queue);
        return NULL;
    }
    return queue;
}

static void closeReplyQueue(xsshreplyqueue* queue)
{
    xrtFree(queue->Tokens);
    xrtFree(queue);
}

static int resizeReplyQueue(xsshreplyqueue* queue, size_t size)
{
    uint64* previous = queue->Tokens;
    uint64* next = xrtMalloc(size * sizeof(*next));
    if (!next) return 0;
    if (xrtSshReplyQueueRebind(queue, next, size) != XSSH_OK) {
        xrtFree(next);
        return 0;
    }
    xrtFree(previous);
    return 1;
}

int xsshReplyQueueReference(size_t count, int scenario, SshSample* sample)
{
    SshSample before;
    xsshreplyqueue* queue = openReplyQueue();
    if (!queue) return 0;
    if ((scenario == 1 || scenario == 3) && xrtSshReplyQueuePush(queue, 17) != XSSH_OK) goto fail;
    xsshSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        uint64 token = 0;
        if (scenario == 0) {
            xsshreplyqueue* current = openReplyQueue();
            if (!current) goto fail;
            closeReplyQueue(current);
        } else if (scenario == 1) {
            if (xrtSshReplyQueueFront(queue, &token) != XSSH_OK || token != 17) goto fail;
        } else if (scenario == 2) {
            if (xrtSshReplyQueuePush(queue, 35) != XSSH_OK ||
                xrtSshReplyQueuePop(queue, &token) != XSSH_OK || token != 35) goto fail;
        } else if (scenario == 3) {
            if (!resizeReplyQueue(queue, 4) || !resizeReplyQueue(queue, 2)) goto fail;
        } else if (xrtSshReplyQueuePop(queue, &token) != XSSH_ERROR_PROTOCOL || token != 0) goto fail;
    }
    double elapsed = xrtTimer() - start;
    xsshSampleHeap(sample);
    if (scenario == 3) {
        uint64 token;
        if (xrtSshReplyQueuePop(queue, &token) != XSSH_OK || token != 17) goto fail;
    }
    closeReplyQueue(queue);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
fail:
    closeReplyQueue(queue);
    return 0;
}

int xsshCoreReference(size_t count, int scenario, SshSample* sample)
{
    SshSample before;
    const xsshchannelconfirmation confirmation = {.Recipient = 2, .Sender = 10, .Window = 64, .MaxPacket = 16};
    xsshchannelcore active;
    if (!xrtSshChannelCoreOpenInit(&active, 2, 128, 32, 16) ||
        xrtSshChannelCoreConfirmationCommit(&active, &confirmation) != XSSH_OK) return 0;
    xsshSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xsshchannelcore channel = active;
        if (scenario == 0) {
            if (!xrtSshChannelCoreOpenInit(&channel, 2, 128, 32, 16) ||
                xrtSshChannelCoreConfirmationCommit(&channel, &confirmation) != XSSH_OK ||
                !xrtSshChannelCoreOpen(&channel)) return 0;
        } else if (scenario == 1) {
            if (xrtSshChannelCoreSendLimit(&active) != 16) return 0;
        } else if (scenario == 2) {
            if (xrtSshChannelCoreDataReceiveCommit(&channel, 2, 16) != XSSH_OK ||
                xrtSshChannelCoreDataConsume(&channel, 16) != XSSH_OK ||
                xrtSshChannelCoreAdjustSendCommit(&channel, 16) != XSSH_OK ||
                channel.Window.ReceiveWindow != 128) return 0;
        } else if (scenario == 3) {
            if (xrtSshChannelCoreDataReceiveCommit(&channel, 10, 16) != XSSH_ERROR_PROTOCOL ||
                channel.Window.ReceiveWindow != 128) return 0;
        } else if (xrtSshChannelCoreCloseReceiveCommit(&channel, 2) != XSSH_OK ||
                   xrtSshChannelCoreCloseSendCommit(&channel) != XSSH_OK ||
                   !xrtSshChannelCoreClosed(&channel)) return 0;
    }
    double elapsed = xrtTimer() - start;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

int xsshMessageReference(size_t count, int scenario, SshSample* sample)
{
    const uint8 raw[] = {94, 0, 0, 0, 7, 0, 0, 0, 3, 'A', 0, 'B'};
    const uint8 failure[] = {82};
    const xbytesview payload = {raw, sizeof(raw)};
    const xbytesview body = {raw + 9, 3};
    const xstrview name = {"demo", 4};
    uint8 wire[24] = {0};
    memcpy(wire + 2, raw, sizeof(raw));
    SshSample before;
    xsshSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0 || scenario == 1 || scenario == 6 || scenario == 7) {
            xsshchanneldata msg;
            xbytesview part = (scenario == 0 || scenario == 7) ? payload : (xbytesview){wire + 2, sizeof(raw)};
            if (xrtSshChannelDataRead(part, &msg) != XSSH_OK || msg.Recipient != 7 ||
                msg.Data.Data != part.Data + 9 || msg.Data.Size != 3) return 0;
        } else if (scenario == 2) {
            xsshwriter writer = {wire, sizeof(wire), 2};
            if (xrtSshChannelDataWrite(&writer, 7, body) != XSSH_OK || writer.Size != 14) return 0;
        } else if (scenario == 3) {
            xsshwriter writer = {wire, sizeof(wire), 0};
            xsshglobalrequest request;
            if (xrtSshGlobalRequestWrite(&writer, name, true, body) != XSSH_OK || writer.Size != 13 ||
                xrtSshGlobalRequestRead((xbytesview){wire, writer.Size}, &request) != XSSH_OK ||
                !request.WantReply || request.Fields.Data != wire + 10 || request.Fields.Size != 3) return 0;
        } else if (scenario == 4) {
            uint32 id = 0;
            if (xrtSshChannelEofRead(payload, &id) != XSSH_ERROR_PROTOCOL || id != 0) return 0;
        } else if (xrtSshGlobalFailureRead((xbytesview){failure, 1}) != XSSH_OK) return 0;
    }
    double elapsed = xrtTimer() - start;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

static void countRelease(ptr context, cbytes data, size_t size)
{
    if (data && size == 4) ++*(size_t*)context;
}

int xsshIoReference(size_t count, int scenario, SshSample* sample)
{
    const xsshchannelconfirmation confirmation = {.Recipient = 2, .Sender = 10, .Window = 64, .MaxPacket = 16};
    const xsshchanneladjust credit = {.Recipient = 2, .Bytes = 4};
    const xsshchanneliostream stream = XSSH_CHANNEL_IO_DATA;
    const xbytesview bytes = {(cbytes)"ABCD", 4};
    xsshchannelcore active;
    xsshchannelio io;
    xsshchannelioconfig config;
    xrtSshChannelIoConfigInit(&config);
    if (!xrtSshChannelCoreOpenInit(&active, 2, 128, 32, 16) ||
        xrtSshChannelCoreConfirmationCommit(&active, &confirmation) != XSSH_OK ||
        !xrtSshChannelIoInit(&io, NULL, &active, &config)) return 0;
    uint8 output[32];
    size_t released = 0;
    int ok = 0;
    if (scenario == 3 && xrtSshChannelIoWrite(&io, stream, bytes.Data, bytes.Size) != XSSH_OK) goto done;
    SshSample before;
    xsshSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0) {
            xsshchannelcore snapshot = active;
            xsshchannelio fresh;
            if (!xrtSshChannelIoInit(&fresh, NULL, &snapshot, &config)) goto done;
            xrtSshChannelIoClear(&fresh);
        } else if (scenario == 1) {
            if (xrtSshChannelIoWritable(&io) != XSSH_CHANNEL_IO_LIMIT_DEFAULT) goto done;
        } else if (scenario == 2) {
            if (xrtSshChannelIoReceivePrepare(&io, stream, 2, bytes) != XSSH_OK ||
                xrtSshChannelCoreDataReceiveCommit(&active, 2, 4) != XSSH_OK ||
                xrtSshChannelIoReceiveCommit(&io) != XSSH_OK ||
                xrtSshChannelIoConsume(&io, stream, 4) != XSSH_OK ||
                xrtSshChannelCoreAdjustSendCommit(&active, 4) != XSSH_OK) goto done;
        } else {
            if (scenario == 4 && xrtSshChannelIoWrite(&io, stream, bytes.Data, 4) != XSSH_OK) goto done;
            if (scenario == 5 && xrtSshChannelIoWriteBorrow(&io, stream, bytes.Data, 4) != XSSH_OK) goto done;
            if (scenario == 6 && xrtSshChannelIoWriteRef(&io, stream, bytes.Data, 4, countRelease, &released) != XSSH_OK)
                goto done;
            xsshwriter writer = {output, sizeof(output), 0};
            xbytesview payload;
            if (xrtSshChannelIoSendPrepare(&io, stream, &writer, &payload) != XSSH_OK ||
                payload.Size != 13 || payload.Data != output || writer.Size != 13) goto done;
            if (scenario == 3) {
                if (xrtSshChannelIoSendAbort(&io) != XSSH_OK) goto done;
            } else if (xrtSshChannelCoreDataSendCommit(&active, 4) != XSSH_OK ||
                       xrtSshChannelIoSendCommit(&io) != XSSH_OK ||
                       xrtSshChannelCoreAdjustReceiveCommit(&active, &credit) != XSSH_OK) goto done;
        }
    }
    double elapsed = xrtTimer() - start;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    ok = active.Window.SendWindow == 64 && active.Window.ReceiveWindow == 128 &&
         xrtSshChannelIoQueued(&io, stream) == (scenario == 3 ? 4u : 0u) &&
         released == (scenario == 6 ? count : 0);
done:
    xrtSshChannelIoClear(&io);
    return ok;
}

int xsshPtyReference(size_t count, int scenario, SshSample* sample)
{
    const uint8 mode[] = {53, 0, 0, 0, 1, 0};
    const xbytesview modes = {mode, sizeof(mode)};
    const xbytesview terminal = {(cbytes)"xterm", 5};
    uint8 output[64];
    xsshwriter prepared = {output, sizeof(output), 0};
    if (xrtSshChannelPtyWrite(&prepared, 7, true, terminal, 80, 24, 0, 0, modes) != XSSH_OK ||
        prepared.Size != 52) return 0;
    uint8 many[161];
    xsshwriter buffer = {many, sizeof(many), 0};
    for (uint32 i = 0; i < 32; ++i) {
        if (xrtSshTerminalModeWrite(&buffer, 53, i) != XSSH_OK) return 0;
    }
    if (xrtSshTerminalModeEnd(&buffer) != XSSH_OK || buffer.Size != sizeof(many)) return 0;
    SshSample before;
    xsshSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xsshwriter writer = {output, sizeof(output), 0};
        xsshterminalmodes cursor;
        xsshterminalmode item;
        if (scenario == 0) {
            if (xrtSshTerminalModesRead(modes, &cursor) != XSSH_OK || cursor.Count != 1 ||
                !xrtSshTerminalModesNext(&cursor, &item) || item.Opcode != 53 || item.Value != 1) return 0;
        } else if (scenario == 1) {
            if (xrtSshTerminalModeWrite(&writer, 53, 1) != XSSH_OK ||
                xrtSshTerminalModeEnd(&writer) != XSSH_OK || writer.Size != 6) return 0;
        } else if (scenario == 2) {
            if (xrtSshChannelPtyWrite(&writer, 7, true, terminal, 80, 24, 0, 0, modes) != XSSH_OK ||
                writer.Size != 52) return 0;
        } else if (scenario == 3) {
            xsshchannelrequest request;
            xsshchannelpty pty;
            if (xrtSshChannelRequestRead((xbytesview){output, 52}, &request) != XSSH_OK ||
                xrtSshChannelPtyRead(&request, &pty) != XSSH_OK || request.Recipient != 7 ||
                pty.Columns != 80 || pty.Modes.Data != output + 46) return 0;
        } else if (scenario == 4) {
            if (xrtSshTerminalModesRead((xbytesview){mode, 5}, &cursor) != XSSH_ERROR_PROTOCOL) return 0;
        } else {
            if (xrtSshTerminalModesRead((xbytesview){many, sizeof(many)}, &cursor) != XSSH_OK ||
                cursor.Count != 32) return 0;
            uint32 total = 0;
            while (cursor.Index < cursor.Count) {
                if (!xrtSshTerminalModesNext(&cursor, &item)) return 0;
                total += item.Value;
            }
            if (total != 496) return 0;
        }
    }
    double elapsed = xrtTimer() - start;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

int xsshRequestReference(size_t count, int scenario, SshSample* sample)
{
    const xbytesview name = {(cbytes)"ITEM", 4}, data = {(cbytes)"a\0b", 3};
    const xstrview signal = {"TERM", 4}, message = {"done", 4}, language = {"en", 2};
    uint8 output[64];
    xsshwriter source = {output, sizeof(output), 0};
    if (xrtSshChannelEnvWrite(&source, 7, true, name, data) != XSSH_OK || source.Size != 28) return 0;
    SshSample before;
    xsshSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xsshwriter writer = {output, sizeof(output), 0};
        xsshchannelrequest request;
        if (scenario == 0) {
            if (!xrtSshChannelSignalValid(signal)) return 0;
        } else if (scenario == 1) {
            if (xrtSshChannelEnvWrite(&writer, 7, true, name, data) != XSSH_OK || writer.Size != 28) return 0;
        } else if (scenario == 2 || scenario == 3) {
            xsshchannelenv env;
            if (xrtSshChannelRequestRead((xbytesview){output, 28}, &request) != XSSH_OK ||
                xrtSshChannelEnvRead(&request, &env) != XSSH_OK || request.Recipient != 7 ||
                env.Value.Data != output + 25 || env.Value.Size != 3) return 0;
        } else if (scenario == 4) {
            xsshchannelexitsignal result;
            if (xrtSshChannelExitSignalWrite(&writer, 7, signal, false, message, language) != XSSH_OK ||
                xrtSshChannelRequestRead((xbytesview){output, writer.Size}, &request) != XSSH_OK ||
                xrtSshChannelExitSignalRead(&request, &result) != XSSH_OK ||
                result.Language.Size != 2 || result.Message.Size != 4) return 0;
        } else {
            xsshchannelenv env;
            if (xrtSshChannelRequestRead((xbytesview){output, 27}, &request) != XSSH_OK ||
                xrtSshChannelEnvRead(&request, &env) != XSSH_NEED_MORE) return 0;
        }
    }
    double elapsed = xrtTimer() - start;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

/* Each comparison runs in a fresh process on the calling thread. */
static volatile size_t notifications;

size_t xsshReadAndResetNotifications(void)
{
    size_t result = notifications;
    notifications = 0;
    return result;
}

void xsshCountNotification(uint32 local)
{
    if (local) ++notifications;
}

static void countNative(xsshchannels* table, uint32 local, ptr context)
{
    (void)table;
    (void)context;
    xsshCountNotification(local);
}

static void countRemoved(xsshchannels* table, uint32 local, ptr context)
{
    (void)table;
    if (local) ++*(size_t*)context;
}

int xsshChannelsReference(size_t count, int scenario, SshSample* sample)
{
    xsshchannelsconfig config;
    xsshchannels table;
    xrtSshChannelsConfigInit(&config);
    if (!xrtSshChannelsInit(&table, NULL, &config)) return 0;
    xsshchannel* first = NULL;
    size_t removed = 0;
    int ok = 0;
    if (xrtSshChannelsOpen(&table, &first) != XSSH_OK) goto done;
    uint32 id = first->Core.Local;
    xsshReadAndResetNotifications();
    if (scenario == 7 && !xrtSshChannelsOnRemoved(&table, countNative, NULL)) goto done;
    if (scenario == 6 && !xrtSshChannelsOnRemoved(&table, countRemoved, &removed)) goto done;
    SshSample before;
    xsshSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0) {
            if (xrtSshChannelsCount(&table) != 1) goto done;
        } else if (scenario == 1) {
            const xsshchannel* item = xrtSshChannelsConstGet(&table, id);
            if (!item || item->Core.Local != id || item->Incoming) goto done;
        } else if (scenario == 2) {
            xsshchannelcore* core;
            xsshreplyqueue* replies;
            if (!xrtSshChannelsResolve(&table, id, &core, &replies) ||
                core->Local != id || xrtSshReplyQueueCount(replies) != 0) goto done;
        } else if (scenario == 3) {
            xsshchannel* item = xrtSshChannelsGet(&table, id);
            if (!item || xrtSshChannelReplyReserve(item, 0) != XSSH_OK) goto done;
        } else if (scenario == 4) {
            xsshchannelsiter iterator;
            uint32 local;
            if (!xrtSshChannelsIterBegin(&table, &iterator)) goto done;
            xsshchannel* item = xrtSshChannelsIterNext(&iterator, &local);
            bool valid = item && item->Core.Local == local && !xrtSshChannelsIterNext(&iterator, &local);
            xrtSshChannelsIterEnd(&iterator);
            if (!valid) goto done;
        } else if (scenario == 8) {
            ++removed;
        } else {
            xsshchannel* item;
            if (xrtSshChannelsOpen(&table, &item) != XSSH_OK || !xrtSshChannelsDiscard(&table, item->Core.Local))
                goto done;
        }
    }
    double elapsed = xrtTimer() - start;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    ok = xrtSshChannelsCount(&table) == 1 && removed == ((scenario == 6 || scenario == 8) ? count : 0) &&
         xsshReadAndResetNotifications() == (scenario == 7 ? count : 0);
done:
    xrtSshChannelsClear(&table);
    return ok;
}

int xsshTransportReference(size_t count, int scenario, SshSample* sample)
{
    const xstrview message = {"done", 4}, language = {"en", 2};
    const xsshextension entries[2] = {
        {{"one", 3}, {(cbytes)"", 0}},
        {{"x", 1}, {(cbytes)"\0V", 2}}
    };
    uint8 output[64];
    xsshwriter source = {output, sizeof(output), 0};
    if (xrtSshDebugWrite(&source, true, message, language) != XSSH_OK || source.Size != 16) return 0;
    xbytesview debug = {output, source.Size};
    xsshwriter list = {output, sizeof(output), source.Size};
    if (xrtSshExtInfoWrite(&list, entries, 2) != XSSH_OK || list.Size != 43) return 0;
    xbytesview input = {output + 16, 27};
    SshSample before;
    xsshSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xsshwriter writer = {output, sizeof(output), 0};
        if (scenario == 0) {
            uint8 tag = 0;
            if (xrtSshMessageType(debug, &tag) != XSSH_OK || tag != XSSH_MSG_DEBUG) return 0;
        } else if (scenario == 1) {
            if (xrtSshDebugWrite(&writer, true, message, language) != XSSH_OK || writer.Size != 16) return 0;
        } else if (scenario == 2 || scenario == 3) {
            xsshdebug view;
            if (xrtSshDebugRead(debug, &view) != XSSH_OK || !view.AlwaysDisplay ||
                view.Message.Data != (const char*)output + 6 || view.Message.Size != 4) return 0;
        } else if (scenario == 4) {
            writer.Size = 16;
            if (xrtSshExtInfoWrite(&writer, entries, 2) != XSSH_OK || writer.Size != 43) return 0;
        } else {
            xsshextinfo reader;
            xsshextension a, b;
            if (xrtSshExtInfoRead(input, &reader) != XSSH_OK || reader.Count != 2 ||
                !xrtSshExtInfoNext(&reader, &a) || !xrtSshExtInfoNext(&reader, &b) ||
                a.Name.Size != 3 || b.Value.Size != 2 || reader.Index != 2) return 0;
        }
    }
    double elapsed = xrtTimer() - start;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

int xsshKexReference(size_t count, int scenario, SshSample* sample)
{
    uint8 one[512], two[512];
    const xbytesview cookie = {(cbytes)"0123456789abcdef", 16};
    xsshwriter a = {one, sizeof(one), 0}, b = {two, sizeof(two), 0};
    xsshkexinitconfig client, server;
    if (!xrtSshKexInitConfigInit(&client, XSSH_ROLE_CLIENT, true) ||
        !xrtSshKexInitConfigInit(&server, XSSH_ROLE_SERVER, true) ||
        xrtSshKexInitWrite(&a, cookie, &client) != XSSH_OK ||
        xrtSshKexInitWrite(&b, cookie, &server) != XSSH_OK) return 0;
    const xbytesview first = {one, a.Size}, second = {two, b.Size};
    SshSample before;
    xsshSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xsshkexinit left, right;
        xsshkexinitconfig defaults;
        if (scenario == 0) {
            if (!xrtSshKexInitConfigInit(&defaults, XSSH_ROLE_CLIENT, true) ||
                defaults.ServerHostKeyAlgorithms.Size != 11 || defaults.CompressionClientToServer.Size != 4) return 0;
        } else if (scenario == 1) {
            xsshwriter output = {one, a.Size, 0};
            if (!xrtSshKexInitConfigInit(&defaults, XSSH_ROLE_CLIENT, true) ||
                xrtSshKexInitWrite(&output, cookie, &defaults) != XSSH_OK || output.Size != a.Size) return 0;
        } else if (scenario == 2 || scenario == 3) {
            if (xrtSshKexInitRead(first, &left) != XSSH_OK ||
                left.Cookie.Size != 16 || left.KexAlgorithms.Data != (const char*)one + 21) return 0;
        } else {
            if (xrtSshKexInitRead(first, &left) != XSSH_OK || xrtSshKexInitRead(second, &right) != XSSH_OK) return 0;
            if (scenario == 4) {
                xsshkexnegotiation selection;
                if (xrtSshKexNegotiate(&left, &right, &selection) != XSSH_OK ||
                    selection.KexAlgorithm.Size != 17 || selection.MacClientToServer.Size != 0) return 0;
            } else {
                xsshkexfeatures flags;
                if (xrtSshKexFeatures(&left, &right, XSSH_ROLE_CLIENT, true, &flags) != XSSH_OK ||
                    !flags.Strict || !flags.SendExtInfo) return 0;
            }
        }
    }
    double elapsed = xrtTimer() - start;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

int xsshStateReference(size_t count, int scenario, SshSample* sample)
{
    xsshtransportstate base, ready;
    xsshtransportkexrules rules;
    if (!xrtSshTransportStateInit(&base, XSSH_ROLE_CLIENT) ||
        !xrtSshTransportKexRulesInit(&rules)) return 0;
    ready = base;
    if (xrtSshTransportIdentificationCommit(&ready, XSSH_TRANSPORT_LOCAL) != XSSH_OK ||
        xrtSshTransportIdentificationCommit(&ready, XSSH_TRANSPORT_PEER) != XSSH_OK ||
        xrtSshTransportKexInitCommit(&ready, XSSH_TRANSPORT_PEER, false) != XSSH_OK) return 0;
    SshSample before;
    xsshSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xsshtransportstate state;
        if (scenario == 0) {
            if (!xrtSshTransportStateInit(&state, XSSH_ROLE_CLIENT) ||
                state.Phase != XSSH_TRANSPORT_IDENTIFICATION) return 0;
        } else if (scenario == 1) {
            xsshtransportkexrules updated = rules;
            if (!xrtSshTransportKexRuleSet(&updated, XSSH_TRANSPORT_LOCAL, 30, 1) ||
                updated.Local[0] != 1) return 0;
        } else if (scenario == 2) {
            if (xrtSshTransportKexInitCheck(&ready, XSSH_TRANSPORT_LOCAL) != XSSH_OK) return 0;
        } else if (scenario == 3) {
            state = ready;
            if (xrtSshTransportKexInitCommit(&state, XSSH_TRANSPORT_LOCAL, false) != XSSH_OK ||
                !state.LocalKexInit || state.LocalPackets != 1) return 0;
        } else if (scenario == 4) {
            state = base;
            uint32 actions = 0;
            if (xrtSshTransportNewKeysCommit(&state, XSSH_TRANSPORT_LOCAL, &actions) != XSSH_ERROR_STATE ||
                actions || state.KexCount != 0) return 0;
        } else {
            state = ready;
            xrtSshTransportClose(&state);
            if (state.Phase != XSSH_TRANSPORT_CLOSED) return 0;
        }
    }
    double elapsed = xrtTimer() - start;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

int xsshRekeyReference(size_t count, int scenario, SshSample* sample)
{
    xsshrekeystate start, pending;
    if (!xrtSshRekeyInit(&start, NULL, 1.0)) return 0;
    pending = start;
    if (!xrtSshRekeyRequest(&pending)) return 0;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xsshrekeydecision decision;
        xsshrekeystate next;
        if (scenario == 0) {
            xsshrekeypolicy policy;
            xrtSshRekeyPolicyInit(&policy);
            if (policy.HardPacketLimit != XSSH_REKEY_HARD_PACKET_LIMIT) return 0;
        } else if (scenario == 1) {
            if (!xrtSshRekeyInit(&next, NULL, 1.0) || next.SendStartedTimer != 1.0) return 0;
        } else if (scenario == 2) {
            if (xrtSshRekeyCheck(&start, 3601.0, &decision) != XSSH_OK ||
                decision != XSSH_REKEY_RECOMMENDED) return 0;
        } else if (scenario == 3) {
            next = start;
            if (xrtSshRekeyReserveSend(&next, 64, 4, 2.0, &decision) != XSSH_OK ||
                decision != XSSH_REKEY_NONE || next.Sent.Bytes != 64) return 0;
        } else if (scenario == 4) {
            next = start;
            if (xrtSshRekeyReserveReceive(&next, 48, 3, 2.0, &decision) != XSSH_OK ||
                decision != XSSH_REKEY_NONE || next.Received.Blocks != 3) return 0;
        } else {
            next = pending;
            if (!xrtSshRekeyResetSend(&next, 3.0) || !next.Requested ||
                next.ReceiveStartedTimer != 1.0 || next.SendStartedTimer != 3.0) return 0;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

int xsshTransportCoreReference(size_t count, int scenario, SshSample* sample)
{
    xsshtransportcore core;
    if (!xrtSshTransportCoreInit(&core, XSSH_ROLE_CLIENT, 0, NULL, 1.0) ||
        xrtSshTransportCoreIdentificationCommit(&core, XSSH_TRANSPORT_LOCAL) != XSSH_OK ||
        xrtSshTransportCoreIdentificationCommit(&core, XSSH_TRANSPORT_PEER) != XSSH_OK) return 0;
    uint8 input[2] = {0};
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xsshrekeydecision decision = XSSH_REKEY_NONE;
        if (scenario == 0) {
            xsshtransportcore fresh;
            if (!xrtSshTransportCoreInit(&fresh, XSSH_ROLE_CLIENT, 0, NULL, 1.0)) return 0;
            xrtSshTransportCoreClear(&fresh);
        } else if (scenario == 1) {
            if (xrtSshTransportCoreCanApplication(&core, XSSH_TRANSPORT_LOCAL)) return 0;
        } else if (scenario == 2) {
            if (xrtSshTransportCoreRekeyCheck(&core, 3601.0, &decision) != XSSH_OK ||
                decision != XSSH_REKEY_RECOMMENDED) return 0;
        } else if (scenario == 3) {
            xsshtransportstate state = core.State;
            if (state.Role != XSSH_ROLE_CLIENT || state.LocalKexInit) return 0;
        } else if (scenario == 4) {
            xsshreader reader = {{input, sizeof(input)}, 0};
            xsshpacketneed need;
            if (xrtSshTransportCoreInspect(&core, &reader, &need) != XSSH_NEED_MORE) return 0;
        } else {
            if (xrtSshTransportCoreWriteCommit(&core, 1.0, &decision) != XSSH_ERROR_STATE ||
                decision != XSSH_REKEY_NONE) return 0;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    xrtSshTransportCoreClear(&core);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

int xsshHostKeyReference(size_t count, int scenario, SshSample* sample)
{
    /* RFC 8032 public test vector in SSH format, also used by the xlang loop. */
    xstrview line = XRT_STR_LITERAL("ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAINdamAGCsQq31Uv+08lkBzoO4XLz2qYjJa8CGmj3B1Ea");
    xbytesview key = XRT_BYTES_LITERAL("\x00\x00\x00\x0b\x73\x73\x68\x2d\x65\x64\x32\x35\x35\x31\x39\x00\x00\x00\x20\xd7\x5a\x98\x01\x82\xb1\x0a\xb7\xd5\x4b\xfe\xd3\xc9\x64\x07\x3a\x0e\xe1\x72\xf3\xda\xa6\x23\x25\xaf\x02\x1a\x68\xf7\x07\x51\x1a");
    xbytesview signature = XRT_BYTES_LITERAL("\x00\x00\x00\x0b\x73\x73\x68\x2d\x65\x64\x32\x35\x35\x31\x39\x00\x00\x00\x40\xe5\x56\x43\x00\xc3\x60\xac\x72\x90\x86\xe2\xcc\x80\x6e\x82\x8a\x84\x87\x7f\x1e\xb8\xe5\xd9\x74\xd8\x73\xe0\x65\x22\x49\x01\x55\x5f\xb8\x82\x15\x90\xa3\x3b\xac\xc6\x1e\x39\x70\x1c\xf9\xb4\x6b\xd2\x5b\xf5\xf0\x59\x5b\xbe\x24\x65\x51\x41\x43\x8e\x7a\x10\x0b");
    xbytesview message = {NULL, 0};
    uint8 output[51];
    xsshopensshkeyline fields;
    if (xrtSshPublicKeyLineRead(line, &fields) != XSSH_OK || fields.BlobSize != 51) return 0;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0) {
            xbytesview view;
            if (xrtSshEd25519PublicKeyRead(key, &view) != XSSH_OK || view.Size != 32) return 0;
        } else if (scenario == 1) {
            xsshopensshkeyline row;
            if (xrtSshPublicKeyLineRead(line, &row) != XSSH_OK || row.BlobSize != 51) return 0;
        } else if (scenario == 2) {
            xsshpublickey view;
            if (xrtSshPublicKeyLineDecode(&fields, output, sizeof(output), &view) != XSSH_OK ||
                view.Parameters.Size != 36) return 0;
        } else if (scenario == 3) {
            bool equal;
            if (xrtSshPublicKeyLineMatch(&fields, key, &equal) != XSSH_OK || !equal) return 0;
        } else if (scenario == 4) {
            size_t n;
            if (xrtSshHostKeyFingerprintSha256(key, (char*)output, sizeof(output), &n) != XSSH_OK || n != 50)
                return 0;
        } else if (xrtSshEd25519HostKeyVerify(key, signature, message) != XSSH_OK) {
            return 0;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

int xsshKnownHostsReference(size_t count, int scenario, SshSample* sample)
{
    xstrview host = XRT_STR_LITERAL("app.example");
    xstrview line = XRT_STR_LITERAL("app.example ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAINdamAGCsQq31Uv+08lkBzoO4XLz2qYjJa8CGmj3B1Ea");
    xstrview patterns = XRT_STR_LITERAL("*.example,!old.example");
    xstrview source = XRT_STR_LITERAL("# comment\napp.example ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAINdamAGCsQq31Uv+08lkBzoO4XLz2qYjJa8CGmj3B1Ea\n");
    xbytesview key = XRT_BYTES_LITERAL("\x00\x00\x00\x0b\x73\x73\x68\x2d\x65\x64\x32\x35\x35\x31\x39\x00\x00\x00\x20\xd7\x5a\x98\x01\x82\xb1\x0a\xb7\xd5\x4b\xfe\xd3\xc9\x64\x07\x3a\x0e\xe1\x72\xf3\xda\xa6\x23\x25\xaf\x02\x1a\x68\xf7\x07\x51\x1a");
    xsshknownhostline fields;
    xsshknownhostdb cursor;
    if (xrtSshKnownHostLineRead(line, &fields) != XSSH_OK ||
        xrtSshKnownHostDbInit(&cursor, source, XSSH_KNOWN_HOST_DB_STRICT) != XSSH_OK) return 0;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0) {
            xsshknownhostline view;
            if (xrtSshKnownHostLineRead(line, &view) != XSSH_OK || view.BlobSize != 51) return 0;
        } else if (scenario == 1) {
            xsshknownhostmatch result;
            if (xrtSshKnownHostPatternsMatch(patterns, host, 22, &result) != XSSH_OK ||
                result != XSSH_KNOWN_HOST_MATCH) return 0;
        } else if (scenario == 2) {
            bool equal;
            if (xrtSshKnownHostLineKeyMatch(&fields, key, &equal) != XSSH_OK || !equal) return 0;
        } else if (scenario == 3) {
            xsshknownhostdb current = cursor;
            xsshknownhostentry entry;
            if (xrtSshKnownHostDbNext(&current, &entry) != XSSH_OK || current.LineNumber != 2 || !entry.Valid)
                return 0;
        } else {
            xsshknownhostcheck check = {.Trust = XSSH_KNOWN_HOST_TRUST_INVALID};
            int code = xrtSshKnownHostDbCheck(source, host, scenario == 4 ? 22 : 65536, key,
                                               XSSH_KNOWN_HOST_DB_STRICT, &check);
            if (scenario == 4) {
                if (code != XSSH_OK || check.Trust != XSSH_KNOWN_HOST_TRUST_MATCH) return 0;
            } else if (code != XSSH_ERROR_ARGUMENT || check.Trust != XSSH_KNOWN_HOST_TRUST_INVALID) {
                return 0;
            }
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

int xsshKexMethodReference(size_t count, int scenario, SshSample* sample)
{
    xbytesview cv = XRT_BYTES_LITERAL("SSH-2.0-client"), sv = XRT_BYTES_LITERAL("SSH-2.0-server");
    xbytesview ci = XRT_BYTES_LITERAL("\024client"), si = XRT_BYTES_LITERAL("\024server");
    xbytesview host = XRT_BYTES_LITERAL("host"), input = XRT_BYTES_LITERAL("\036\000\000\000\003abc");
    xbytesview hash = XRT_BYTES_LITERAL("0123456789abcdef0123456789abcdef");
    uint8 buf[48], shared[32];
    memcpy(shared, hash.Data, sizeof(shared));
    xbytesview secret = {shared, sizeof(shared)};
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0) {
            xsshecdhinit view;
            if (xrtSshEcdhInitRead(input, &view) != XSSH_OK || view.ClientPublic.Size != 3) return 0;
        } else if (scenario == 1) {
            xsshwriter writer = {buf, sizeof(buf), 0};
            if (xrtSshEcdhReplyWrite(&writer, host, ci, si) != XSSH_OK || writer.Size != 31) return 0;
        } else if (scenario == 2) {
            xsshkextranscript transcript = {cv, sv, ci, si};
            size_t n;
            if (xrtSshKexTranscriptMeasure(&transcript, &n) != XSSH_OK || n != 42) return 0;
        } else if (scenario == 3) {
            xsshkextranscript transcript = {cv, sv, ci, si}, packed;
            xsshwriter writer = {buf, sizeof(buf), 0};
            if (xrtSshKexTranscriptWrite(&writer, &transcript, &packed) != XSSH_OK ||
                writer.Size != 42 || packed.ServerKexInit.Data != buf + 35) return 0;
        } else if (scenario == 4) {
            xsshkexhashsha256 data = {cv, sv, ci, si, host, ci, si, secret};
            if (xrtSshKexHashSha256(&data, buf) != XSSH_OK) return 0;
        } else if (xrtSshKexDeriveSha256(buf, sizeof(buf), secret, hash.Data, hash.Data, 'A') != XSSH_OK) {
            return 0;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    xrtSecureZero(shared, sizeof(shared));
    xrtSecureZero(buf, sizeof(buf));
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

static int sessionProposal(xsshrole role, uint8* data, size_t length, xbytesview* view)
{
    xsshkexinitconfig settings;
    xsshwriter writer = {data, length, 0};
    if (!xrtSshKexInitConfigInit(&settings, role, true) ||
        xrtSshKexInitWriteSecure(&writer, &settings) != XSSH_OK) return 0;
    *view = (xbytesview){data, writer.Size};
    return 1;
}

int xsshKexSessionReference(size_t count, int scenario, SshSample* sample)
{
    uint8 left[512], right[512], output[37];
    xsshkextranscript transcript = {
        {(const uint8*)"SSH-2.0-client", 14}, {(const uint8*)"SSH-2.0-server", 14}, {0}, {0}
    };
    xsshtransportcore core;
    xsshkexsession session;
    if (!sessionProposal(XSSH_ROLE_CLIENT, left, sizeof(left), &transcript.ClientKexInit) ||
        !sessionProposal(XSSH_ROLE_SERVER, right, sizeof(right), &transcript.ServerKexInit) ||
        !xrtSshTransportCoreInit(&core, XSSH_ROLE_CLIENT, 0, NULL, 0.0) ||
        xrtSshTransportCoreIdentificationCommit(&core, XSSH_TRANSPORT_LOCAL) != XSSH_OK ||
        xrtSshTransportCoreIdentificationCommit(&core, XSSH_TRANSPORT_PEER) != XSSH_OK ||
        xrtSshTransportKexInitCommit(&core.State, XSSH_TRANSPORT_LOCAL, false) != XSSH_OK ||
        xrtSshTransportKexInitCommit(&core.State, XSSH_TRANSPORT_PEER, false) != XSSH_OK ||
        !xrtSshKexSessionInit(&session, XSSH_ROLE_CLIENT)) return 0;
    int ok = 0;
    if (xrtSshKexSessionBegin(&session, &core, &transcript, (xbytesview){0}) != XSSH_OK) goto cleanup;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0) {
            xsshkexsession fresh;
            if (!xrtSshKexSessionInit(&fresh, XSSH_ROLE_CLIENT)) goto cleanup;
            xrtSshKexSessionClear(&fresh);
        } else if (scenario == 1) {
            if (xrtSshKexSessionEvent(&session) != XSSH_KEX_EVENT_WRITE_ECDH_INIT) goto cleanup;
        } else if (scenario == 2) {
            xsshkexnegotiation result;
            if (xrtSshKexSessionNegotiation(&session, &result) != XSSH_OK || !result.KexAlgorithm.Size) goto cleanup;
        } else if (scenario == 3) {
            xsshwriter writer = {output, sizeof(output), 0};
            if (xrtSshKexSessionEcdhInitPrepare(&session, &writer) != XSSH_OK || writer.Size != 37 ||
                xrtSshKexSessionWriteAbort(&session) != XSSH_OK) goto cleanup;
        } else if (scenario == 4) {
            if (xrtSshKexSessionComplete(&session, &core)) goto cleanup;
        } else if (xrtSshKexSessionReadAbort(&session) != XSSH_ERROR_STATE) goto cleanup;
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    ok = 1;
cleanup:
    xrtSshKexSessionClear(&session);
    xrtSshTransportCoreClear(&core);
    return ok;
}

int xsshKexExchangeReference(size_t count, int scenario, SshSample* sample)
{
    xsshtransportcore core;
    xsshkexexchange ex;
    uint8 proposal[512];
    xbytesview input;
    if (!sessionProposal(XSSH_ROLE_CLIENT, proposal, sizeof(proposal), &input) ||
        !xrtSshTransportCoreInit(&core, XSSH_ROLE_CLIENT, 0, NULL, 0.0) ||
        !xrtSshKexExchangeInit(&ex, NULL, XSSH_ROLE_CLIENT)) return 0;
    int ok = 0;
    if (xrtSshKexExchangeVersionPrepare(&ex, &core, XSSH_TRANSPORT_LOCAL, (xstrview){"SSH-2.0-client", 14}) ||
        xrtSshTransportCoreIdentificationCommit(&core, XSSH_TRANSPORT_LOCAL) ||
        xrtSshKexExchangeVersionCommit(&ex, &core) ||
        xrtSshKexExchangeVersionPrepare(&ex, &core, XSSH_TRANSPORT_PEER, (xstrview){"SSH-2.0-server", 14}) ||
        xrtSshTransportCoreIdentificationCommit(&core, XSSH_TRANSPORT_PEER) ||
        xrtSshKexExchangeVersionCommit(&ex, &core)) goto cleanup;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0) {
            xsshkexexchange fresh;
            if (!xrtSshKexExchangeInit(&fresh, NULL, XSSH_ROLE_CLIENT)) goto cleanup;
            xrtSshKexExchangeClear(&fresh);
        } else if (scenario == 1) {
            if (xrtSshKexExchangeReady(&ex, &core)) goto cleanup;
        } else if (scenario == 2) {
            if (ex.Phase != XSSH_KEX_EXCHANGE_KEXINIT) goto cleanup;
        } else if (scenario == 3) {
            if (xrtSshKexExchangeKexInitPrepare(&ex, &core, XSSH_TRANSPORT_LOCAL, input) != XSSH_OK ||
                xrtSshKexExchangeKexInitAbort(&ex, &core) != XSSH_OK) goto cleanup;
        } else if (scenario == 4) {
            if (xrtSshKexExchangeSessionConst(&ex)) goto cleanup;
        } else if (xrtSshKexExchangeVersionCommit(&ex, &core) != XSSH_ERROR_STATE) goto cleanup;
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    ok = 1;
cleanup:
    xrtSshKexExchangeClear(&ex);
    xrtSshTransportCoreClear(&core);
    return ok;
}

int xsshAuthReference(size_t count, int scenario, SshSample* sample)
{
    uint8 data[128], input[128];
    xstrview text = {"Demo", 4}, empty = {"", 0};
    xstrview labels[] = {{"One", 3}, {"Two", 3}};
    xsshauthkeyboardprompt prompts[] = {{labels[0], true}, {labels[1], false}};
    xsshwriter seed = {input, sizeof(input), 0};
    xsshauthkeyboardchallenge cursor;
    xsshauthguard state;
    if (xrtSshAuthKeyboardChallengeWrite(&seed, text, empty, empty, prompts, 2) || seed.Size != 37 ||
        xrtSshAuthKeyboardChallengeRead((xbytesview){input, seed.Size}, &cursor) ||
        !xrtSshAuthGuardInit(&state, NULL, 0.0)) return 0;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xsshwriter writer = {data, sizeof(data), 0};
        if (scenario == 0) {
            if (xrtSshAuthNoneWrite(&writer, text) || writer.Size != 35) return 0;
        } else if (scenario == 1) {
            if (xrtSshAuthKeyboardChallengeWrite(&writer, text, empty, empty, prompts, 2) || writer.Size != 37) return 0;
        } else if (scenario == 2) {
            xsshauthkeyboardchallenge message;
            if (xrtSshAuthKeyboardChallengeRead((xbytesview){input, seed.Size}, &message) || message.Count != 2) return 0;
        } else if (scenario == 3) {
            xsshauthkeyboardchallenge next = cursor;
            xsshauthkeyboardprompt prompt;
            if (!xrtSshAuthKeyboardChallengeNext(&next, &prompt) || !prompt.Echo || next.Index != 1) return 0;
        } else if (scenario == 4) {
            if (xrtSshAuthKeyboardResponseWrite(&writer, labels, 2) || writer.Size != 19) return 0;
        } else {
            xsshauthguard next = state;
            xsshauthguarddecision decision;
            if (xrtSshAuthGuardReserve(&next, XSSH_AUTH_EVENT_MESSAGE, 37, 1.0, &decision) ||
                decision != XSSH_AUTH_GUARD_ALLOW || next.Messages != 1) return 0;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

int xsshMethodsReference(size_t count, int scenario, SshSample* sample)
{
    uint8 data[128], input[128];
    uint8 blob[] = {0,0,0,4,'d','e','m','o',1};
    uint8 sig[] = {0,0,0,4,'d','e','m','o',0,0,0,2,'A','B'};
    xbytesview key = {blob, sizeof(blob)}, signature = {sig, sizeof(sig)};
    xstrview host = {"demo.test", 9}, name = {"test", 4}, algo = {"demo", 4}, lang = {"en", 2};
    xsshwriter seed = {input, sizeof(input), 0};
    if (xrtSshAuthPublicKeySignedWrite(&seed, name, algo, key, signature) || seed.Size != 80) return 0;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xsshwriter writer = {data, sizeof(data), 0};
        if (scenario == 0) {
            if (!xrtSshAuthHostNameValid(host)) return 0;
        } else if (scenario == 1) {
            if (xrtSshAuthPasswordPromptWrite(&writer, algo, lang) || writer.Size != 15) return 0;
        } else if (scenario == 2) {
            if (xrtSshAuthPublicKeyOkWrite(&writer, algo, key) || writer.Size != 22) return 0;
        } else if (scenario == 3) {
            if (xrtSshAuthPublicKeySignedWrite(&writer, name, algo, key, signature) || writer.Size != 80) return 0;
        } else if (scenario == 4) {
            xsshauthpublickey row;
            if (xrtSshAuthPublicKeyRead((xbytesview){input, seed.Size}, &row) ||
                !row.HasSignature || row.Signature.Size != 14) return 0;
        } else {
            if (xrtSshAuthHostBasedWrite(&writer, name, algo, key, host, name, signature) || writer.Size != 100) return 0;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

int xsshLoginReference(size_t count, int scenario, SshSample* sample)
{
    xsshauthsession session;
    xsshtransportcore core;
    xsshauthguardpolicy policy;
    xrtSshAuthGuardPolicyInit(&policy);
    const uint8 text[] = {'t', 'e', 's', 't'};
    if (!xrtSshAuthSessionInit(&session, XSSH_ROLE_CLIENT)) return 0;
    if (!xrtSshTransportCoreInit(&core, XSSH_ROLE_CLIENT, 0, NULL, 0.0)) return 0;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    int ok = 1;
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 0) {
            xsshauthsession other;
            ok = xrtSshAuthSessionInit(&other, XSSH_ROLE_CLIENT);
            if (ok) xrtSshAuthSessionClear(&other);
        } else if (scenario == 1) {
            ok = xrtSshAuthSessionEvent(&session) == XSSH_AUTH_SESSION_EVENT_NONE;
        } else if (scenario == 2) {
            ok = session.Phase == XSSH_AUTH_SESSION_IDLE;
        } else if (scenario == 3) {
            ok = xrtSshAuthSessionBegin(&session, &core, &policy, 0.0) == XSSH_ERROR_STATE;
        } else if (scenario == 4) {
            xsshauthrequest req = {0};
            ok = xrtSshAuthSessionRequest(&session, &req) == XSSH_ERROR_STATE && req.User.Size == 0;
        } else {
            ok = xrtSshAuthSessionWritePrepare(&session, &core, (xbytesview){text, sizeof(text)}, 0.0) == XSSH_ERROR_STATE;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xrtSshAuthSessionClear(&session);
    xrtSshTransportCoreClear(&core);
    return ok;
}

int xsshForwardReference(size_t count, int scenario, SshSample* sample)
{
    uint8 data[96], first[96], second[96];
    xbytesview address = {(cbytes)"demo", 4}, origin = {(cbytes)"from", 4};
    xsshwriter request = {first, sizeof(first), 0}, packet = {second, sizeof(second), 0};
    if (xrtSshTcpipForwardWrite(&request, address, 0) || request.Size != 31 ||
        xrtSshDirectTcpipOpenWrite(&packet, 7, 2048, 512, address, 10, origin, 0) || packet.Size != 53) return 0;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xsshwriter writer = {data, sizeof(data), 0};
        if (scenario == 0) {
            if (xrtSshTcpipForwardWrite(&writer, address, 0) || writer.Size != 31) return 0;
        } else if (scenario == 1) {
            xsshglobalrequest envelope;
            xsshtcpipforward view;
            if (xrtSshGlobalRequestRead((xbytesview){first, request.Size}, &envelope) ||
                xrtSshTcpipForwardRead(&envelope, &view) || view.Address.Size != 4) return 0;
        } else if (scenario == 2) {
            if (xrtSshTcpipForwardSuccessWrite(&writer, 65535) || writer.Size != 5) return 0;
        } else if (scenario == 3) {
            if (xrtSshForwardedTcpipOpenWrite(&writer, 7, 2048, 512, address, 10, origin, 0) || writer.Size != 56) return 0;
        } else if (scenario == 4) {
            xsshchannelopen envelope;
            xsshtcpipopen view;
            if (xrtSshChannelOpenRead((xbytesview){second, packet.Size}, &envelope) ||
                xrtSshDirectTcpipOpenRead(&envelope, &view) || envelope.Sender != 7 || view.Port != 10) return 0;
        } else {
            writer.Size = 1;
            if (!xrtSshTcpipForwardCancelWrite(&writer, address, 65536) || writer.Size != 1) return 0;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

typedef struct XsshConnectionFixture {
    xsshconnectionsession session;
    xsshchannels channels;
    xsshreplyqueue queue;
    uint64 tokens[32];
} XsshConnectionFixture;

static int xsshConnectionFixtureInit(XsshConnectionFixture* state)
{
    if (!xrtSshReplyQueueInit(&state->queue, state->tokens, 32) ||
        !xrtSshConnectionSessionInit(&state->session, XSSH_ROLE_CLIENT, xrtSshChannelsResolve,
                                     &state->channels, &state->queue)) return 0;
    if (!xrtSshChannelsInit(&state->channels, NULL, NULL)) {
        xrtSshConnectionSessionClear(&state->session);
        return 0;
    }
    return 1;
}

static void xsshConnectionFixtureClear(XsshConnectionFixture* state)
{
    xrtSshConnectionSessionClear(&state->session);
    xrtSshChannelsClear(&state->channels);
}

int xsshConnectionReference(size_t count, int scenario, SshSample* sample)
{
    XsshConnectionFixture state = {0};
    xsshtransportcore core;
    if (!xrtSshTransportCoreInit(&core, XSSH_ROLE_CLIENT, 0, NULL, 0.0)) return 0;
    if (!xsshConnectionFixtureInit(&state)) {
        xrtSshTransportCoreClear(&core);
        return 0;
    }
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    int ok = 1;
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 0) {
            XsshConnectionFixture other = {0};
            ok = xsshConnectionFixtureInit(&other);
            if (ok) xsshConnectionFixtureClear(&other);
        } else if (scenario == 1) {
            ok = !xrtSshConnectionSessionActive(&state.session);
        } else if (scenario == 2) {
            ok = xrtSshReplyQueueCount(&state.queue) == 0;
        } else if (scenario == 3) {
            ok = xrtSshConnectionSessionBegin(&state.session, &core) == XSSH_ERROR_STATE;
        } else if (scenario == 4) {
            ok = xrtSshChannelsCount(&state.channels) == 0;
        } else {
            ok = xrtSshConnectionSessionReadAbort(&state.session) == XSSH_ERROR_STATE;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xsshConnectionFixtureClear(&state);
    xrtSshTransportCoreClear(&core);
    return ok;
}

typedef struct XsshSessionFixture {
    xsshsessioncore session;
    xsshchannels channels;
    xsshreplyqueue queue;
    uint64 tokens[32];
} XsshSessionFixture;

static int xsshSessionFixtureInit(XsshSessionFixture* state)
{
    if (!xrtSshReplyQueueInit(&state->queue, state->tokens, 32) ||
        !xrtSshSessionCoreInit(&state->session, NULL, XSSH_ROLE_CLIENT, xrtSshChannelsResolve,
                               &state->channels, &state->queue)) return 0;
    if (!xrtSshChannelsInit(&state->channels, NULL, NULL)) {
        xrtSshSessionCoreClear(&state->session);
        return 0;
    }
    return 1;
}

static void xsshSessionFixtureClear(XsshSessionFixture* state)
{
    xrtSshSessionCoreClear(&state->session);
    xrtSshChannelsClear(&state->channels);
}

int xsshSessionCoreReference(size_t count, int scenario, SshSample* sample)
{
    XsshSessionFixture state = {0};
    xsshtransportcore core;
    uint8 proposal[512], wire[1024];
    xbytesview input;
    if (!sessionProposal(XSSH_ROLE_CLIENT, proposal, sizeof(proposal), &input) ||
        !xrtSshTransportCoreInit(&core, XSSH_ROLE_CLIENT, 0, NULL, 0.0)) return 0;
    if (!xsshSessionFixtureInit(&state)) {
        xrtSshTransportCoreClear(&core);
        return 0;
    }
    int ok = 0;
    xsshsessioncore* session = &state.session;
    if (xrtSshSessionCoreVersionPrepare(session, &core, XSSH_TRANSPORT_LOCAL, (xstrview){"SSH-2.0-client", 14}) ||
        xrtSshTransportCoreIdentificationCommit(&core, XSSH_TRANSPORT_LOCAL) ||
        xrtSshSessionCoreVersionCommit(session, &core) ||
        xrtSshSessionCoreVersionPrepare(session, &core, XSSH_TRANSPORT_PEER, (xstrview){"SSH-2.0-server", 14}) ||
        xrtSshTransportCoreIdentificationCommit(&core, XSSH_TRANSPORT_PEER) ||
        xrtSshSessionCoreVersionCommit(session, &core)) goto cleanup;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0) {
            XsshSessionFixture other = {0};
            if (!xsshSessionFixtureInit(&other)) goto cleanup;
            xsshSessionFixtureClear(&other);
        } else if (scenario == 1) {
            if (xrtSshSessionCoreAction(session, &core) != XSSH_SESSION_ACTION_WRITE_KEXINIT) goto cleanup;
        } else if (scenario == 2) {
            if (xrtSshSessionCorePhase(session, &core) != XSSH_SESSION_KEY_EXCHANGE) goto cleanup;
        } else if (scenario == 3 || scenario == 4) {
            /* Direct C keeps its input on the stack throughout both variants. */
            xsshsessionpacketkind kind;
            xsshwriter writer = {wire, sizeof(wire), 0};
            if (xrtSshSessionCoreWritePrepare(session, &core, input, NULL, NULL, 0, 1.0, &kind) ||
                kind != XSSH_SESSION_PACKET_KEXINIT ||
                xrtSshTransportCoreWritePrepareWithPadding(&core, &writer, input, xrtSshSecurePadding, NULL, 1.0) ||
                !writer.Size || xrtSshSessionCoreWriteBind(session, &core, input) ||
                xrtSshSessionCoreWriteAbort(session, &core) || xrtSshTransportCoreWriteAbort(&core)) goto cleanup;
        } else {
            if (xrtSshSessionCoreWriteAbort(session, &core) != XSSH_ERROR_STATE) goto cleanup;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    ok = 1;
cleanup:
    xsshSessionFixtureClear(&state);
    xrtSshTransportCoreClear(&core);
    return ok;
}

static bool xsshTcpFeed(xnetbuf* input, const void* data, size_t size)
{
    xnetwspan span;
    if (!xrtNetBufReserve(input, size, &span)) return false;
    memcpy(span.Data, data, size);
    return xrtNetBufCommit(input, size);
}

int xsshTransportTcpReference(size_t count, int scenario, SshSample* sample)
{
    xsshtransporttcpconfig config;
    xsshtransporttcp tcp;
    xnetbuf input;
    xstrview version;
    uint8 data[14];
    int ok = 0;
    if (!xrtSshTransportTcpConfigInit(&config, XSSH_ROLE_CLIENT) ||
        !xrtSshTransportTcpInit(&tcp, NULL, &config, 0.0)) return 0;
    if (!xrtNetBufInit(&input, NULL)) {
        xrtSshTransportTcpClear(&tcp);
        return 0;
    }
    if (scenario == 3 &&
        (!xsshTcpFeed(&input, "SSH-2.0-server\r\n", 16) ||
         xrtSshTransportTcpIdentificationReadPrepare(&tcp, &input, &version) || version.Size != 14)) goto cleanup;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0) {
            xsshtransporttcp fresh;
            xnetbuf queue;
            if (!xrtSshTransportTcpConfigInit(&config, XSSH_ROLE_CLIENT) ||
                !xrtSshTransportTcpInit(&fresh, NULL, &config, 0.0)) goto cleanup;
            if (!xrtNetBufInit(&queue, NULL)) {
                xrtSshTransportTcpClear(&fresh);
                goto cleanup;
            }
            xrtSshTransportTcpClear(&fresh);
            xrtNetBufClear(&queue);
        } else if (scenario == 1) {
            if (xrtNetBufSize(&input) != 0) goto cleanup;
        } else if (scenario == 2) {
            if (!xsshTcpFeed(&input, "!", 1)) goto cleanup;
        } else if (scenario == 3) {
            if (xrtNetBufPeek(&input, 0, data, version.Size) != version.Size) goto cleanup;
        } else if (scenario == 4) {
            if (xrtSshTransportTcpIdentificationPrepare(&tcp, (xstrview){"SSH-2.0-client", 14}) ||
                xrtSshTransportTcpWriteSize(&tcp) != 16 || xrtSshTransportTcpWriteAbort(&tcp)) goto cleanup;
        } else {
            if (xrtSshTransportTcpWriteAbort(&tcp) != XSSH_ERROR_STATE) goto cleanup;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    ok = 1;
cleanup:
    xrtSshTransportTcpClear(&tcp);
    xrtNetBufClear(&input);
    return ok;
}

typedef struct XsshTcpSessionFixture {
    xsshsessiontcp tcp;
    xnetbuf input;
    xsshchannels channels;
    xsshreplyqueue replies;
    uint64 tokens[32];
} XsshTcpSessionFixture;

static bool xsshTcpSessionOpen(XsshTcpSessionFixture* fixture)
{
    xsshsessiontcpconfig config;
    if (!xrtSshSessionTcpConfigInit(&config, XSSH_ROLE_CLIENT) ||
        !xrtSshReplyQueueInit(&fixture->replies, fixture->tokens, 32)) return false;
    config.ChannelResolve = xrtSshChannelsResolve;
    config.ChannelUserData = &fixture->channels;
    config.GlobalReplies = &fixture->replies;
    if (!xrtNetBufInit(&fixture->input, NULL)) return false;
    if (!xrtSshSessionTcpInit(&fixture->tcp, NULL, &config, 0.0) ||
        !xrtSshChannelsInit(&fixture->channels, NULL, NULL)) {
        xrtSshSessionTcpClear(&fixture->tcp);
        xrtNetBufClear(&fixture->input);
        return false;
    }
    return true;
}

static void xsshTcpSessionClose(XsshTcpSessionFixture* fixture)
{
    xrtSshSessionTcpClear(&fixture->tcp);
    xrtSshChannelsClear(&fixture->channels);
    xrtNetBufClear(&fixture->input);
}

int xsshSessionTcpReference(size_t count, int scenario, SshSample* sample)
{
    XsshTcpSessionFixture state = {0};
    xstrview version;
    uint8 data[14];
    int ok = 0;
    if (!xsshTcpSessionOpen(&state)) return 0;
    if (scenario == 3 &&
        (!xsshTcpFeed(&state.input, "SSH-2.0-server\r\n", 16) ||
         xrtSshSessionTcpIdentificationReadPrepare(&state.tcp, &state.input, &version) || version.Size != 14)) goto cleanup;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0) {
            XsshTcpSessionFixture fresh = {0};
            if (!xsshTcpSessionOpen(&fresh)) goto cleanup;
            xsshTcpSessionClose(&fresh);
        } else if (scenario == 1) {
            if (xrtSshSessionTcpAction(&state.tcp) != XSSH_SESSION_ACTION_WRITE_IDENTIFICATION) goto cleanup;
        } else if (scenario == 2) {
            if (!xsshTcpFeed(&state.input, "!", 1)) goto cleanup;
        } else if (scenario == 3) {
            if (xrtNetBufPeek(&state.input, 0, data, version.Size) != version.Size) goto cleanup;
        } else if (scenario == 4) {
            if (xrtSshSessionTcpIdentificationWritePrepare(&state.tcp, (xstrview){"SSH-2.0-client", 14}) ||
                xrtSshSessionTcpWriteSize(&state.tcp) != 16 || xrtSshSessionTcpWriteAbort(&state.tcp)) goto cleanup;
        } else {
            if (xrtSshSessionTcpWriteAbort(&state.tcp) != XSSH_ERROR_STATE) goto cleanup;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    ok = 1;
cleanup:
    xsshTcpSessionClose(&state);
    return ok;
}

int xsshSessionReaderReference(size_t count, int scenario, SshSample* sample)
{
    XsshTcpSessionFixture state = {0};
    xsshsessionreader reader = {0};
    xsshsessiontcppacket packet;
    int ok = 0;
    if (!xsshTcpSessionOpen(&state)) return 0;
    if (scenario != 0 && !xrtSshSessionReaderInit(&reader, NULL, &state.tcp)) goto cleanup;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0) {
            if (!xrtSshSessionReaderInit(&reader, NULL, &state.tcp)) goto cleanup;
            xrtSshSessionReaderClear(&reader);
        } else if (scenario == 1) {
            if (xrtSshSessionReaderState(&reader) != XSSH_SESSION_READER_IDLE) goto cleanup;
        } else if (scenario == 2) {
            if (xrtSshSessionTcpPhase(xrtSshSessionReaderSessionConst(&reader)) != XSSH_SESSION_IDENTIFICATION) goto cleanup;
        } else if (scenario == 3) {
            if (xrtSshSessionReaderHostKey(&reader).Size != 0) goto cleanup;
        } else if (scenario == 4) {
            if (xrtSshSessionReaderPrepare(&reader, &state.input, 1.0, &packet) != XSSH_NEED_MORE) goto cleanup;
        } else {
            if (xrtSshSessionReaderAbort(&reader) != XSSH_ERROR_STATE) goto cleanup;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    ok = 1;
cleanup:
    xrtSshSessionReaderClear(&reader);
    xsshTcpSessionClose(&state);
    return ok;
}

int xsshIdentityReference(size_t count, int scenario, SshSample* sample)
{
    /* Public XRT test fixture, also used in identity.xl. */
    static const char pem[] =
        "-----BEGIN OPENSSH PRIVATE KEY-----\n"
        "b3BlbnNzaC1rZXktdjEAAAAABG5vbmUAAAAEbm9uZQAAAAAAAAABAAAAMwAAAAtz\n"
        "c2gtZWQyNTUxOQAAACAlQ7kv8QlVEUdq3INp223ckzZloRl43aFATuEGbKlVnQAA\n"
        "AJgSNFZ4EjRWeAAAAAtzc2gtZWQyNTUxOQAAACAlQ7kv8QlVEUdq3INp223ckzZl\n"
        "oRl43aFATuEGbKlVnQAAAEBAQUJDREVGR0hJSktMTU5PUFFSU1RVVldYWVpbXF1e\n"
        "XyVDuS/xCVURR2rcg2nbbdyTNmWhGXjdoUBO4QZsqVWdAAAAD2ZpeHR1cmVAZXhh\n"
        "bXBsZQECAwQFBg==\n"
        "-----END OPENSSH PRIVATE KEY-----\n";
    xstrview text = {pem, sizeof(pem) - 1};
    unsigned char binary[250];
    size_t size = 0;
    xsshopensshprivatekey key, decoded;
    xsshprivatekeypublics cursor, list;
    int ok = 0;
    if (xrtSshPrivateKeyPemRead(text, binary, sizeof(binary), &size, &key) != XSSH_OK ||
        xrtSshPrivateKeyPublicsInit(&key, &cursor) != XSSH_OK) goto cleanup;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0) {
            if (xrtSshPrivateKeyPemRead(text, NULL, 0, &size, NULL) != XSSH_OK || size != sizeof(binary)) goto cleanup;
        } else if (scenario == 1) {
            if (xrtSshPrivateKeyPemRead(text, binary, sizeof(binary), &size, &decoded) != XSSH_OK ||
                decoded.KeyCount != 1) goto cleanup;
        } else if (scenario == 2) {
            if (xrtSshPrivateKeyRead((xbytesview){binary, sizeof(binary)}, &decoded) != XSSH_OK ||
                decoded.KeyCount != 1) goto cleanup;
        } else if (scenario == 3) {
            bool encrypted;
            if (xrtSshPrivateKeyIsEncrypted(&key, &encrypted) != XSSH_OK || encrypted) goto cleanup;
        } else if (scenario == 4) {
            if (xrtSshPrivateKeyPublicsInit(&key, &list) != XSSH_OK || list.Remaining != 1) goto cleanup;
        } else {
            xbytesview item;
            list = cursor;
            if (xrtSshPrivateKeyPublicsNext(&list, &item) != XSSH_OK || list.Remaining || item.Size != 51) goto cleanup;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    ok = 1;
cleanup:
    xrtSecureZero(binary, sizeof(binary));
    return ok;
}

int xsshClientCoreReference(size_t count, int scenario, SshSample* sample)
{
    XsshTcpSessionFixture state = {0};
    xsshsessionreader reader = {0};
    xsshclientcore core = {0};
    xsshclientcoreconfig config;
    xsshclientnext next;
    int ok = 0;
    if (!xsshTcpSessionOpen(&state)) return 0;
    if (!xrtSshSessionReaderInit(&reader, NULL, &state.tcp)) goto cleanup;
    if (scenario != 1) {
        if (!xrtSshClientCoreConfigInit(&config)) goto cleanup;
        config.User = XRT_STR_LITERAL("demo");
        if (!xrtSshClientCoreInit(&core, &config)) goto cleanup;
    }
    if (scenario == 4 && (xrtSshClientCoreNext(&core, &state.tcp, &reader, 0.0, &next) != XSSH_OK ||
        xrtSshSessionTcpIdentificationWritePrepare(&state.tcp, next.Text) != XSSH_OK)) goto cleanup;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0) {
            if (!xrtSshClientCoreConfigInit(&config) || config.OutputInitial != 4096) goto cleanup;
        } else if (scenario == 1) {
            if (!xrtSshClientCoreConfigInit(&config)) goto cleanup;
            config.User = XRT_STR_LITERAL("demo");
            if (!xrtSshClientCoreInit(&core, &config)) goto cleanup;
            xrtSshClientCoreClear(&core);
        } else if (scenario == 2) {
            bool partial;
            if (xrtSshClientCoreAuthMethods(&core, &partial).Size || partial) goto cleanup;
        } else if (scenario == 3) {
            if (xrtSshClientCoreNext(&core, &state.tcp, &reader, 1.0, &next) != XSSH_OK ||
                next.Kind != XSSH_CLIENT_NEXT_IDENTIFICATION ||
                xrtSshSessionTcpIdentificationWritePrepare(&state.tcp, next.Text) != XSSH_OK ||
                xrtSshSessionTcpWriteAbort(&state.tcp) != XSSH_OK) goto cleanup;
        } else if (scenario == 4) {
            if (xrtSshClientCoreNext(&core, &state.tcp, &reader, 1.0, &next) != XSSH_OK ||
                next.Kind != XSSH_CLIENT_NEXT_TRANSACTION) goto cleanup;
        } else {
            if (xrtSshClientCoreHostKeyAccept(&core, &state.tcp) != XSSH_ERROR_STATE) goto cleanup;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    ok = 1;
cleanup:
    xrtSshClientCoreClear(&core);
    xrtSshSessionReaderClear(&reader);
    xsshTcpSessionClose(&state);
    return ok;
}

#include "xlang_xssh_stream.h"

/* Both sides measure the same live Worker event. No connection setup,
 * thread signalling or output occurs in the timed region. */
int xsshStreamReference(XL6SshStreamEvent* event, size_t count, int scenario, SshSample* sample)
{
    xsshsessionstream* stream = event->stream->session;
    unsigned char output[12];
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0) {
            if (xrtSshSessionStreamState(stream) != XSSH_SESSION_STREAM_OPEN) return 0;
        } else if (scenario == 1) {
            if (!xrtSshSessionStreamTcp(stream)) return 0;
        } else if (scenario == 2) {
            xsshsessiontcp* session = xrtSshSessionStreamSession(stream);
            if (!session || xrtSshSessionTcpPhase(session) != XSSH_SESSION_IDENTIFICATION) return 0;
        } else if (scenario == 3) {
            xsshsessionreader* reader = xrtSshSessionStreamReader(stream);
            if (!reader || xrtSshSessionReaderState(reader) != XSSH_SESSION_READER_IDLE) return 0;
        } else if (scenario == 4) {
            xstrview text = event->version;
            if (!text.Data || text.Size != sizeof(output)) return 0;
            memcpy(output, text.Data, text.Size);
        } else {
            if (xrtSshSessionStreamPacket(stream)) return 0;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return scenario != 4 || (output[0] == 'S' && output[11] == 'r');
}

#include "xlang_xssh_client.h"

int xsshClientReference(XL6SshClientEvent* event, size_t count, int scenario, SshSample* sample)
{
    xsshclient* client = &event->client->value;
    if (xrtSshClientGlobalReplyReserve(client, 8) != XSSH_OK) return 0;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0) {
            if (xrtSshClientState(client) != XSSH_CLIENT_HANDSHAKE) return 0;
        } else if (scenario == 1) {
            if (!xrtSshClientIsCurrent(client)) return 0;
        } else if (scenario == 2) {
            xsshsessiontcp* session = xrtSshClientSession(client);
            if (!session || xrtSshSessionTcpPhase(session) != XSSH_SESSION_IDENTIFICATION) return 0;
        } else if (scenario == 3) {
            xsshchannels* channels = xrtSshClientChannels(client);
            if (!channels || xrtSshChannelsCount(channels)) return 0;
        } else if (scenario == 4) {
            if (xrtSshReplyQueueCount(xrtSshClientGlobalReplies(client))) return 0;
        } else {
            if (xrtSshClientGlobalReplyReserve(client, 8) != XSSH_OK) return 0;
        }
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

static xsshcode xsshWriterMessage(xsshwriter* writer, void* context)
{
    (void)context;
    xsshcode code = xrtSshWriteByte(writer, 80);
    if (code == XSSH_OK) code = xrtSshWriteString(writer, (xbytesview){(const uint8*)"test", 4});
    if (code == XSSH_OK) code = xrtSshWriteByte(writer, 1);
    if (code == XSSH_OK) code = xrtSshWriteU32(writer, 7);
    if (code == XSSH_OK) code = xrtSshWriteBytes(writer, (xbytesview){(const uint8*)"abc", 3});
    return code;
}

static xsshcode xsshWriterOpen(xsshwriter* writer, const xsshchannelcore* channel, void* context)
{
    (void)context;
    return xrtSshChannelOpenWrite(writer, (xstrview){"session", 7}, channel->Local,
        channel->Window.ReceiveWindow, channel->Window.ReceiveMaxPacket, (xbytesview){0});
}

int xsshWriterReference(size_t count, int scenario, SshSample* sample)
{
    xsshchannelcore core;
    if (!xrtSshChannelCoreOpenInit(&core, 2, 128, 64, 16)) return 0;
    xsshclientbuildproc message = xsshWriterMessage;
    xsshclientchannelopenproc open = xsshWriterOpen;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        uint8 scratch[XSSH_CLIENT_CONTROL_INITIAL_DEFAULT];
        size_t limit = scenario == 0 ? 17 : (scenario == 1 ? 16 : (scenario == 2 ? 24 : sizeof(scratch)));
        xsshwriter writer;
        if (!xrtSshWriterInit(&writer, scratch, limit)) return 0;
        xsshcode code;
        if (scenario == 2) {
            if (xrtSshChannelCorePhase(&core) != XSSH_CHANNEL_CORE_OPENING) return 0;
            code = open(&writer, &core, NULL);
        } else {
            code = message(&writer, NULL);
        }
        xrtSecureZero(scratch, limit);
        if (scenario == 1) {
            if (code != XSSH_ERROR_SPACE) return 0;
        } else if (code != XSSH_OK || writer.Size != (scenario == 2 ? 24u : 17u)) return 0;
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

int xsshSessionRequestReference(struct XL6SshClientEvent* event, uint32 local, size_t count, int scenario, SshSample* sample)
{
    xsshclient* client = &event->client->value;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (xrtSshClientState(client) != XSSH_CLIENT_READY) return 0;
        xsshchannel* channel = xrtSshChannelsGet(xrtSshClientChannels(client), local);
        if (!channel || !xrtSshClientOwnsChannel(client, channel)) return 0;
        xsshcode code;
        if (scenario == 0) {
            code = xrtSshClientSessionResize(client, channel, 80, 24, 640, 384);
        } else if (scenario == 1) {
            code = xrtSshClientSessionBreak(client, channel, 100u, false, 0u);
        } else {
            code = xrtSshClientSessionRequest(client, channel, (xstrview){"test@local", 10},
                (xbytesview){(const uint8*)"abc", 3}, false, 0u);
        }
        if (code != XSSH_OK) return 0;
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

int xsshFutureReference(struct XL6SshClientEvent* event, size_t count, int scenario, SshSample* sample)
{
    xsshclient* client = &event->client->value;
    SshSample before;
    xsshSampleHeap(&before);
    double started = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xfuture* future;
        if (scenario == 0) future = xrtSshClientWaitAsync(client, XSSH_CLIENT_WAIT_READY);
        else if (scenario == 1) future = xrtSshClientWaitAsync(client, XSSH_CLIENT_WAIT_DRAIN);
        else if (scenario == 2) future = xrtSshClientWaitAsync(client, XSSH_CLIENT_WAIT_CLOSE);
        else future = xrtSshClientGlobalReplyAsync(client, 11u);
        if (!future) return 0;
        if (xrtFutureState(future) == XFUTURE_PENDING) (void)xrtFutureCancel(future);
        xrtFutureDestroy(future);
    }
    double elapsed = xrtTimer() - started;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}
