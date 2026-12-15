#ifndef XLANG_XSSH_PACKET_H
#define XLANG_XSSH_PACKET_H

#include "xlang_xssh_wire.h"
#include <string.h>

/* The callback receives uninitialized stack storage. Restrict writes to a
 * continuous prefix. A successful short fill must never publish stack data. */
typedef struct XL6SshPadding {
    unsigned char* Data;
    size_t Size, Written;
} XL6SshPadding;

typedef bool (*XL6SshPadProc)(XL6SshPadding*, void*);

typedef struct XL6SshPaddingSource {
    XL6SshPadProc Call;
    void* User;
} XL6SshPaddingSource;

static inline bool xl6SshPaddingWrite(XL6SshPadding* output, const void* input, size_t length)
{
    if (length > output->Size - output->Written) return false;
    if (length) memcpy(output->Data + output->Written, input, length);
    output->Written += length;
    return true;
}

static inline bool xl6SshPaddingInvoke(void* data, size_t count, void* context)
{
    const XL6SshPaddingSource* source = context;
    XL6SshPadding out = {data, count, 0};
    return source->Call(&out, source->User) && out.Written == count;
}

typedef struct XL6SshPacketView {
    uint32 Sequence, PacketSize;
    uint8 PaddingSize;
    XL6SshRange Payload, Padding;
} XL6SshPacketView;

static inline int xl6SshPacketRead(const void* data, size_t length, size_t blockSize,
                                   uint32 limit, uint32 sequence, size_t position, bool track,
                                   XL6SshPacketView* value, uint32* after, size_t* next)
{
    xsshreader reader = {{data, length}, position};
    xsshpacketview packet;
    int code = xrtSshPacketRead(&reader, blockSize, limit, track ? &sequence : NULL, &packet);
    *after = sequence;
    *next = reader.Position;
    if (code == XSSH_OK) {
        *value = (XL6SshPacketView){
            packet.Sequence, packet.PacketSize, packet.PaddingSize,
            {(size_t)(packet.Payload.Data - (cbytes)data), packet.Payload.Size},
            {(size_t)(packet.Padding.Data - (cbytes)data), packet.Padding.Size}
        };
    } else {
        *value = (XL6SshPacketView){0};
    }
    return code;
}

static inline int xl6SshPacketWrite(void* data, size_t capacity, xbytesview payload, size_t blockSize,
                                    uint32 sequence, XL6SshPadProc callback, void* user, size_t size,
                                    bool track, uint32* after, size_t* next)
{
    xsshwriter writer = {data, capacity, size};
    XL6SshPaddingSource source = {callback, user};
    int code = xrtSshPacketWrite(&writer, payload, blockSize, track ? &sequence : NULL,
                                 callback ? xl6SshPaddingInvoke : NULL, &source);
    *after = sequence;
    *next = writer.Size;
    return code;
}

static inline int xl6SshPacketWriteSecure(void* data, size_t capacity, xbytesview payload, size_t blockSize,
                                          uint32 sequence, size_t size, bool track, uint32* after, size_t* next)
{
    xsshwriter writer = {data, capacity, size};
    int code = xrtSshPacketWriteSecure(&writer, payload, blockSize, track ? &sequence : NULL);
    *after = sequence;
    *next = writer.Size;
    return code;
}

#endif
