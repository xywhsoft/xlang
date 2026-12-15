#ifndef XLANG_XTP_CODEC_H
#define XLANG_XTP_CODEC_H

#include "xlang_xtp.h"

typedef struct XL6XtpHeader {
    uint64_t MessageID;
    unsigned int Type, CommandKind, CommandID;
    int Status;
    bool Replayable, ResultAck;
} XL6XtpHeader;

typedef struct XL6XtpSpan {
    size_t Offset, Size;
} XL6XtpSpan;

typedef struct XL6XtpFrame {
    XL6XtpHeader Packet;
    XL6XtpSpan CommandName, Body;
    unsigned int ParamKind;
    size_t ParamCount;
} XL6XtpFrame;

int xl6XtpEncodeSize(const xtpcodecconfig* config,
    const XL6XtpHeader* header, xbytesview name, xbytesview body,
    size_t* size);
int xl6XtpEncode(void* output, size_t capacity, const xtpcodecconfig* config,
    const XL6XtpHeader* header, xbytesview name, xbytesview body,
    size_t* size);
int xl6XtpEncodeSizeArray(const xtpcodecconfig* config,
    const XL6XtpHeader* header, xbytesview name, xbytesview body,
    const xbytesview* params, size_t count, size_t* size);
int xl6XtpEncodeArray(void* output, size_t capacity, const xtpcodecconfig* config,
    const XL6XtpHeader* header, xbytesview name, xbytesview body,
    const xbytesview* params, size_t count, size_t* size);
int xl6XtpEncodeSizeTable(const xtpcodecconfig* config,
    const XL6XtpHeader* header, xbytesview name, xbytesview body,
    const xtpfield* params, size_t count, size_t* size);
int xl6XtpEncodeTable(void* output, size_t capacity, const xtpcodecconfig* config,
    const XL6XtpHeader* header, xbytesview name, xbytesview body,
    const xtpfield* params, size_t count, size_t* size);
int xl6XtpDecode(const xtpcodecconfig* config, const void* input, size_t size, XL6XtpFrame* output);
int xl6XtpParamAt(const xtpcodecconfig* config, const void* input, size_t size,
    size_t index, int* status, XL6XtpSpan* output);
int xl6XtpParamFind(const xtpcodecconfig* config, const void* input, size_t size,
    xbytesview key, int* status, XL6XtpSpan* output);
int xl6XtpSlice(xbytesview input, const XL6XtpSpan* part, xbytesview* output);
static inline int xl6XtpFrameSlice(const xtpframeview* frame, const XL6XtpSpan* part, xbytesview* output)
{
    return xl6XtpSlice(frame->Packet, part, output);
}

static inline int xl6XtpBufferSlice(const void* input, size_t size, const XL6XtpSpan* part, xbytesview* output)
{
    return xl6XtpSlice((xbytesview){input, size}, part, output);
}

typedef struct XL6XtpEntry {
    size_t Index;
    bool HasKey;
    XL6XtpSpan Key, Value;
} XL6XtpEntry;

typedef struct XL6XtpIterator {
    xtpparamiter Iter;
    const void* Base;
} XL6XtpIterator;

typedef void (*XL6XtpFrameVisitor)(const xtpframeview*, void*);
typedef void (*XL6XtpParamVisitor)(XL6XtpIterator*, void*);

int xl6XtpVisit(const xtpcodecconfig*, const void*, size_t, XL6XtpFrameVisitor, void*);
void xl6XtpFrameInfo(const xtpframeview*, XL6XtpFrame*);
int xl6XtpViewAt(const xtpframeview*, size_t, XL6XtpSpan*);
int xl6XtpViewFind(const xtpframeview*, xbytesview, XL6XtpSpan*);
void xl6XtpParams(const xtpframeview*, XL6XtpParamVisitor, void*);
int xl6XtpParamNext(XL6XtpIterator*, XL6XtpEntry*);

static inline bool xl6XtpCommandIsName(const xtpframeview* frame, xstrview name)
{
    return xtpCommandIsName(&frame->Command, name);
}

#endif
