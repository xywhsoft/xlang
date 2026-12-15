#include "xlang_xrudp_wire.h"

static uint64 readWord(const unsigned char* bytes)
{
    uint64 word = 0;
    for (size_t i = 0; i < 8; ++i) word = (word << 8) | bytes[i];
    return word;
}

static void writeWord(unsigned char* bytes, uint64 word)
{
    for (size_t i = 0; i < 8; ++i) bytes[7 - i] = (unsigned char)(word >> (8 * i));
}

int xl6RudpPacketDecode(const void* input, size_t size, XL6RudpPacket* output)
{
    xrudpwirepacket packet;
    xrudpresult result = xrtRudpPacketDecode(input, size, &packet);
    if (result == XRUDP_OK) {
        const xrudpwireheader* h = &packet.Header;
        output->Header = (XL6RudpHeader){h->Type, h->PayloadSize, h->KeyEpoch,
            readWord(h->ConnectionId), readWord(h->ConnectionId + 8), h->PacketNumber};
        output->PayloadOffset = (size_t)(packet.Payload - (const unsigned char*)input);
    }
    return result;
}

int xl6RudpPacketEncode(void* output, size_t capacity, size_t* written,
                        const XL6RudpHeader* header, const void* payload, size_t size)
{
    xrudpwireheader h = {
        .Type = (xrudppackettype)header->Type,
        .PayloadSize = header->PayloadSize, .KeyEpoch = header->KeyEpoch,
        .PacketNumber = header->PacketNumber
    };
    writeWord(h.ConnectionId, header->ConnectionHigh);
    writeWord(h.ConnectionId + 8, header->ConnectionLow);
    return xrtRudpPacketEncode(output, capacity, written, &h, payload, size);
}

int xl6RudpFrameNext(const void* input, size_t size, size_t offset, XL6RudpFrame* output)
{
    xrudpwireframe frame;
    xrudpresult result = xrtRudpFrameNext(input, size, &offset, &frame);
    output->Next = offset;
    if (result == XRUDP_OK) {
        output->Type = frame.Type;
        output->Flags = frame.Flags;
        output->Size = frame.Size;
        output->DataOffset = (size_t)(frame.Data - (const unsigned char*)input);
    }
    return result;
}

int xl6RudpSlice(xbytesview input, size_t offset, size_t size, xbytesview* output)
{
    if (offset > input.Size || size > input.Size - offset) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    *output = (xbytesview){size ? input.Data + offset : (const uint8_t*)"", size};
    return 1;
}

static bool dropReplay(void* raw)
{
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpReplayPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.replay",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropReplay, .DestroyUnadopted = dropReplay
};

int xl6RudpReplayWord(const xrudpreplay* window, size_t index, uint64* output)
{
    if (index >= XRUDP_REPLAY_WORDS) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    *output = window->Bits[index];
    return 1;
}
