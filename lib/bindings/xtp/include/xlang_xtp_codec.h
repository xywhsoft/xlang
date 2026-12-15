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

#endif
