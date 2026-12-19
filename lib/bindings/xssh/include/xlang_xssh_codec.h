#ifndef XLANG_XSSH_CODEC_H
#define XLANG_XSSH_CODEC_H

#include "xlang_xssh_packet.h"
#include <__xl_runtime/xl6_foreign_view.h>

/* The first member is the call guard for both views. A padding callback
 * cannot use the state again while its packet is under construction. */
typedef bool* XL6SshScope;
typedef struct XL6SshCipher { bool active; xsshaesgcm value; } XL6SshCipher;
typedef struct XL6SshCodec { bool active; xsshpacketcodec value; } XL6SshCodec;

extern const XL6_ForeignViewDescriptorV1 xl6SshCipherPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6SshCodecPolicy;

int xl6SshCipherOpen(XL6SshCipher** output);
void xl6SshCipherDrop(XL6SshCipher* state);
static inline void xl6SshCipherClear(XL6SshCipher* state) { xrtSshAesGcmClear(&state->value); }
static inline int xl6SshCipherInit(XL6SshCipher* state, xbytesview key, xbytesview iv)
{
    return xrtSshAesGcmInit(&state->value, key, iv);
}
static inline int xl6SshCipherInvocation(XL6SshCipher* state, uint64* invocation)
{
    *invocation = 0;
    return xrtSshAesGcmInvocation(&state->value, invocation);
}

static inline XL6SshPacketView xl6SshOffsets(const xsshpacketview* packet, const void* base)
{
    return (XL6SshPacketView){
        packet->Sequence, packet->PacketSize, packet->PaddingSize,
        {(size_t)(packet->Payload.Data - (cbytes)base), packet->Payload.Size},
        {(size_t)(packet->Padding.Data - (cbytes)base), packet->Padding.Size}
    };
}

static inline int xl6SshCipherWrite(XL6SshCipher* state, void* data, size_t capacity, xbytesview payload,
                                   uint32 sequence, XL6SshPadProc callback, void* user, size_t size,
                                   bool track, uint32* after, size_t* next)
{
    xsshwriter writer = {data, capacity, size};
    XL6SshPaddingSource source = {callback, user};
    int code = size > capacity ? XSSH_ERROR_ARGUMENT :
        xrtSshAesGcmWrite(&writer, payload, &state->value, track ? &sequence : NULL,
                                  callback ? xl6SshPaddingInvoke : xrtSshSecurePadding, &source);
    *after = sequence;
    *next = writer.Size;
    return code;
}

/* Decryption also sets a thread-local crypto error for a rejected tag.
 * Project that one diagnostic to the packet status without hiding other errors. */
static inline void xl6SshReadStatus(int code, bool clean)
{
    if (code == XSSH_ERROR_AUTHENTICATION && clean &&
        xrtErrorFind(xrtGetError(), "xrt.crypto", XCRYPTO_ERROR_AUTHENTICATION))
        xrtClearError();
}

static inline int xl6SshCipherRead(XL6SshCipher* state, const void* data, size_t length,
                                  void* plain, size_t capacity, uint32 limit, uint32 sequence,
                                  size_t position, bool track, XL6SshPacketView* out, uint32* after, size_t* next)
{
    xsshreader reader = {{data, length}, position};
    xsshpacketview packet;
    bool clean = !xrtGetError();
    int code = position > length ? XSSH_ERROR_ARGUMENT :
        xrtSshAesGcmRead(&reader, &state->value, limit, track ? &sequence : NULL, &packet, plain, capacity);
    *after = sequence;
    xl6SshReadStatus(code, clean);
    *next = reader.Position;
    *out = code == XSSH_OK ? xl6SshOffsets(&packet, plain) : (XL6SshPacketView){0};
    return code;
}

int xl6SshCodecOpen(XL6SshCodec** output);
void xl6SshCodecDrop(XL6SshCodec* state);
static inline int xl6SshCodecInit(XL6SshCodec* codec, uint32 limit)
{
    return xrtSshPacketCodecInit(&codec->value, limit);
}

static inline void xl6SshCodecClear(XL6SshCodec* codec) { xrtSshPacketCodecClear(&codec->value); }

static inline int xl6SshCodecSetReadAesGcm(XL6SshCodec* codec, xbytesview key, xbytesview iv)
{
    return xrtSshPacketCodecSetReadAesGcm(&codec->value, key, iv);
}

static inline int xl6SshCodecSetWriteAesGcm(XL6SshCodec* codec, xbytesview key, xbytesview iv)
{
    return xrtSshPacketCodecSetWriteAesGcm(&codec->value, key, iv);
}

static inline int xl6SshCodecResetReadSequence(XL6SshCodec* codec)
{
    return xrtSshPacketCodecResetReadSequence(&codec->value);
}

static inline int xl6SshCodecResetWriteSequence(XL6SshCodec* codec)
{
    return xrtSshPacketCodecResetWriteSequence(&codec->value);
}

static inline int xl6SshCodecWriteCommit(XL6SshCodec* codec)
{
    return xrtSshPacketCodecWriteCommit(&codec->value);
}

static inline int xl6SshCodecWriteAbort(XL6SshCodec* codec)
{
    return xrtSshPacketCodecWriteAbort(&codec->value);
}

static inline int xl6SshCodecInspect(XL6SshCodec* codec, const void* data, size_t length,
                                    size_t position, xsshpacketneed* need)
{
    xsshreader reader = {{data, length}, position};
    *need = (xsshpacketneed){0};
    if (position > length) return XSSH_ERROR_ARGUMENT;
    return xrtSshPacketCodecInspect(&codec->value, &reader, need);
}

static inline int xl6SshCodecWriteMeasure(XL6SshCodec* codec, size_t size, xsshpacketneed* need)
{
    *need = (xsshpacketneed){0};
    return xrtSshPacketCodecWriteMeasure(&codec->value, size, need);
}

static inline int xl6SshCodecRead(XL6SshCodec* codec, const void* data, size_t length,
                                  void* plain, size_t capacity, size_t position,
                                  XL6SshPacketView* out, size_t* next)
{
    xsshreader reader = {{data, length}, position};
    xsshpacketview packet;
    bool clean = !xrtGetError();
    int code = position > length ? XSSH_ERROR_ARGUMENT :
        xrtSshPacketCodecRead(&codec->value, &reader, &packet, plain, capacity);
    xl6SshReadStatus(code, clean);
    *next = reader.Position;
    const void* base = codec->value.ReadMode == XSSH_PACKET_MODE_PLAIN ? data : plain;
    *out = code == XSSH_OK ? xl6SshOffsets(&packet, base) : (XL6SshPacketView){0};
    return code;
}

static inline int xl6SshCodecWrite(XL6SshCodec* codec, void* data, size_t capacity,
    xbytesview payload, size_t size, size_t* next)
{
    xsshwriter writer = {data, capacity, size};
    int code = size > capacity ? XSSH_ERROR_ARGUMENT :
        xrtSshPacketCodecWrite(&codec->value, &writer, payload);
    *next = writer.Size;
    return code;
}

static inline int xl6SshCodecWritePrepare(XL6SshCodec* codec, void* data, size_t capacity,
    xbytesview payload, size_t size, size_t* next)
{
    xsshwriter writer = {data, capacity, size};
    int code = size > capacity ? XSSH_ERROR_ARGUMENT :
        xrtSshPacketCodecWritePrepare(&codec->value, &writer, payload);
    *next = writer.Size;
    return code;
}

static inline int xl6SshCodecWriteWithPadding(XL6SshCodec* codec, void* data, size_t capacity,
    xbytesview payload, XL6SshPadProc callback, void* user, size_t size, size_t* next)
{
    xsshwriter writer = {data, capacity, size};
    XL6SshPaddingSource source = {callback, user};
    int code = size > capacity ? XSSH_ERROR_ARGUMENT :
        xrtSshPacketCodecWriteWithPadding(&codec->value, &writer, payload, xl6SshPaddingInvoke, &source);
    *next = writer.Size;
    return code;
}

static inline int xl6SshCodecWritePrepareWithPadding(XL6SshCodec* codec, void* data, size_t capacity,
    xbytesview payload, XL6SshPadProc callback, void* user, size_t size, size_t* next)
{
    xsshwriter writer = {data, capacity, size};
    XL6SshPaddingSource source = {callback, user};
    int code = size > capacity ? XSSH_ERROR_ARGUMENT :
        xrtSshPacketCodecWritePrepareWithPadding(&codec->value, &writer, payload, xl6SshPaddingInvoke, &source);
    *next = writer.Size;
    return code;
}

static inline uint32 xl6SshCodecReadSequence(XL6SshCodec* state) { return state->value.ReadSequence; }
static inline uint32 xl6SshCodecWriteSequence(XL6SshCodec* state) { return state->value.WriteSequence; }
static inline uint32 xl6SshCodecMaxPacketSize(XL6SshCodec* state) { return state->value.MaxPacketSize; }
static inline int xl6SshCodecReadMode(XL6SshCodec* state) { return state->value.ReadMode; }
static inline int xl6SshCodecWriteMode(XL6SshCodec* state) { return state->value.WriteMode; }
static inline bool xl6SshCodecWritePending(XL6SshCodec* state) { return state->value.WritePending; }

#endif
