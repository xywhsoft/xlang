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

/* Each offset is in entries of the selected array or table, never bytes. */
typedef struct XL6XtpParamRange {
    unsigned int Kind;
    size_t Offset, Count;
} XL6XtpParamRange;

typedef struct XL6XtpPacket {
    XL6XtpHeader Header;
    xbytesview Name, Body;
} XL6XtpPacket;

typedef struct XL6XtpPacketParams {
    XL6XtpPacket Packet;
    XL6XtpParamRange Params;
} XL6XtpPacketParams;

/* Validate against the actual projected column lengths before doing pointer
 * arithmetic. The native encoder validates the kind and all wire constraints. */
static inline bool xl6XtpBatchRange(const XL6XtpParamRange* part,
    const xbytesview* values, size_t valueCount, const xtpfield* fields, size_t fieldCount, xtpparams* params)
{
    if (part->Kind != XTP_PARAMS_ARRAY && part->Kind != XTP_PARAMS_TABLE) {
        *params = (xtpparams){(xtpparamkind)part->Kind, part->Count, {NULL}};
        return true;
    }
    size_t available = part->Kind == XTP_PARAMS_ARRAY ? valueCount : fieldCount;
    if (part->Offset > available || part->Count > available - part->Offset) return false;
    if (part->Kind == XTP_PARAMS_ARRAY)
        *params = xtpArray(part->Count ? values + part->Offset : NULL, part->Count);
    else
        *params = xtpTable(part->Count ? fields + part->Offset : NULL, part->Count);
    return true;
}

int xl6XtpEncodeSizeBatch(const xtpcodecconfig* config,
    const XL6XtpPacket* items, size_t count, size_t* size);
int xl6XtpEncodeBatch(void* output, size_t capacity, const xtpcodecconfig* config,
    const XL6XtpPacket* items, size_t count, size_t* size);
int xl6XtpEncodeSizeBatchParams(const xtpcodecconfig* config,
    const XL6XtpPacketParams* items, size_t count,
    const xbytesview* values, size_t valueCount, const xtpfield* fields, size_t fieldCount, size_t* size);
int xl6XtpEncodeBatchParams(void* output, size_t capacity, const xtpcodecconfig* config,
    const XL6XtpPacketParams* items, size_t count,
    const xbytesview* values, size_t valueCount, const xtpfield* fields, size_t fieldCount, size_t* size);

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

static inline XL6XtpSpan xl6XtpSpan(const void* input, xbytesview view)
{
    return (XL6XtpSpan){view.Data ? (size_t)(view.Data - (const unsigned char*)input) : 0, view.Size};
}

/* Only take offsets into the packet that owns these validated parameters.
 * The iterator and native storage stay inside a synchronous visitor. */
static inline int xl6XtpLookupAt(const xtpparamsview* params, const void* base, size_t index, XL6XtpSpan* output)
{
    xbytesview value = {0};
    xtpparamresult status = xtpParamAt(params, index, &value);
    *output = xl6XtpSpan(base, value);
    return status;
}

static inline int xl6XtpLookupFind(const xtpparamsview* params, const void* base, xbytesview key, XL6XtpSpan* output)
{
    xbytesview value = {0};
    xtpparamresult status = xtpParamFind(params, (xstrview){(const char*)key.Data, key.Size}, &value);
    *output = xl6XtpSpan(base, value);
    return status;
}

static inline void xl6XtpVisitParams(const xtpparamsview* params, const void* base, XL6XtpParamVisitor visit, void* user)
{
    XL6XtpIterator iter = {xtpParams(params), base};
    visit(&iter, user);
}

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
