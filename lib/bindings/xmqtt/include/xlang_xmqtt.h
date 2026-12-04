#ifndef XLANG_XMQTT_H
#define XLANG_XMQTT_H

#include <xrt.h>
#define XMQTT_MODULE_XMQTT_WIRE
#define XMQTT_MODULE_XMQTT_PROPERTIES
#define XMQTT_MODULE_XMQTT_CODEC311
#define XMQTT_MODULE_XMQTT_CODEC5
#define XMQTT_MODULE_XMQTT_NEGOTIATION
#define XMQTT_MODULE_XMQTT_SESSION
#define XMQTT_MODULE_XMQTT_SESSION_IMAGE
#define XMQTT_MODULE_XMQTT_JOURNAL
#define XMQTT_MODULE_XMQTT_STORE_DELTA
#define XMQTT_MODULE_XMQTT_STORE_STATE
#define XMQTT_MODULE_XMQTT_STORE_SESSION
#define XMQTT_MODULE_XMQTT_STORE_CHECKPOINT
#include "../vendor/xmqtt.h"

typedef struct XL6XmqttByteRange {
    size_t Offset;
    size_t Size;
} XL6XmqttByteRange;

typedef struct XL6XmqttFrame {
    xmqttfixedheader Header;
    XL6XmqttByteRange Wire;
    XL6XmqttByteRange Body;
} XL6XmqttFrame;

typedef struct XL6XmqttUtf8Issue {
    bool Valid;
    bool HasOffset;
    size_t Offset;
} XL6XmqttUtf8Issue;

/* The checked result-slot declaration uses an int status. */
static inline int xl6XmqttWireDefaults(xmqttwireconfig* config)
{
    return xmqttWireConfigInit(config);
}

static inline int xl6XmqttVbiWrite(void* output, size_t capacity, unsigned int value, size_t* written)
{
    return xmqttVbiWrite(output, capacity, value, written);
}

static inline int xl6XmqttHeaderWrite(void* output, size_t capacity, xmqttpackettype type,
    uint8 flags, uint32 remaining, const xmqttwireconfig* config, size_t* written)
{
    return xmqttHeaderWrite(output, capacity, type, flags, remaining, config, written);
}

static inline int xl6XmqttUtf8Write(void* output, size_t capacity, xstrview input, uint32 flags, size_t* written)
{
    return xmqttUtf8StringWrite(output, capacity, input, flags, written);
}

static inline int xl6XmqttUtf8BytesWrite(void* output, size_t capacity, xbytesview input, uint32 flags, size_t* written)
{
    return xmqttUtf8StringWrite(output, capacity, (xstrview){(cstr)input.Data, input.Size}, flags, written);
}

static inline int xl6XmqttBinaryWrite(void* output, size_t capacity, xbytesview input, size_t* written)
{
    return xmqttBinaryWrite(output, capacity, input, written);
}

/* Project a native borrowed slice as coordinates in the input. The caller
 * continues to own that input; neither the address nor a copy escapes. */
static inline XL6XmqttByteRange xl6XmqttRange(xbytesview input, const void* data, size_t size)
{
    return (XL6XmqttByteRange){(size_t)((cbytes)data - input.Data), size};
}

static inline xmqttwirestatus xl6XmqttFrameRead(xbytesview input, const xmqttwireconfig* config,
    XL6XmqttFrame* frame)
{
    xmqttframe native;
    xmqttwirestatus status = xmqttFrameRead(input, config, &native);
    if (status == XMQTT_WIRE_DONE) {
        *frame = (XL6XmqttFrame){native.Header,
            xl6XmqttRange(input, native.Wire.Data, native.Wire.Size),
            xl6XmqttRange(input, native.Body.Data, native.Body.Size)};
    }
    return status;
}

static inline xmqttwirestatus xl6XmqttBinaryRead(xbytesview input, XL6XmqttByteRange* field,
    size_t* consumed)
{
    xbytesview native;
    xmqttwirestatus status = xmqttBinaryRead(input, &native, consumed);
    if (status == XMQTT_WIRE_DONE) *field = xl6XmqttRange(input, native.Data, native.Size);
    return status;
}

static inline xmqttwirestatus xl6XmqttUtf8Read(xbytesview input, uint32 flags,
    XL6XmqttByteRange* field, size_t* consumed)
{
    xstrview native;
    xmqttwirestatus status = xmqttUtf8StringRead(input, flags, &native, consumed);
    if (status == XMQTT_WIRE_DONE) *field = xl6XmqttRange(input, native.Data, native.Size);
    return status;
}

static inline bool xl6XmqttValidateUtf8(xbytesview input, uint32 flags, size_t* offset)
{
    return xmqttUtf8StringCheck((xstrview){(cstr)input.Data, input.Size}, flags, offset);
}

static inline void xl6XmqttDiagnoseUtf8(xbytesview input, uint32 flags, XL6XmqttUtf8Issue* issue)
{
    size_t offset = XRT_NPOS;
    xerror* saved = xrtTakeError();
    bool valid = xl6XmqttValidateUtf8(input, flags, &offset);
    xrtErrorFree(xrtTakeError());
    xrtSetErrorTake(saved);
    bool hasOffset = offset != XRT_NPOS;
    *issue = (XL6XmqttUtf8Issue){valid, hasOffset, hasOffset ? offset : 0};
}

#endif
