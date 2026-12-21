#ifndef XLANG_XHTTP_BODY_STREAM_H
#define XLANG_XHTTP_BODY_STREAM_H

#include "xlang_xhttp_body.h"

typedef struct XL6XhttpBodyStreamPair XL6XhttpBodyStreamPair;

extern const XL6_ForeignViewDescriptorV1 xl6XhttpBodyStreamPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpBodyStreamPairPolicy;

int xl6XhttpBodyStreamCreate(const xhttpbodystreamconfig*, XL6XhttpBodyStreamPair**);
void xl6XhttpBodyStreamPairDrop(XL6XhttpBodyStreamPair*);
int xl6XhttpBodyStreamPairTakeBody(XL6XhttpBodyStreamPair*, xhttpbody**);
int xl6XhttpBodyStreamPairTakeProducer(XL6XhttpBodyStreamPair*, xhttpbodystream**);
int xl6XhttpBodyStreamWriteBytes(xhttpbodystream*, const xvalue*);

static inline int xl6XhttpBodyStreamRetain(xhttpbodystream* stream, xhttpbodystream** output)
{
    *output = xrtHttpBodyStreamRef(stream);
    return *output ? 0 : -1;
}

static inline int xl6XhttpBodyStreamWaitWritable(xhttpbodystream* stream, xfuture** output)
{
    *output = xrtHttpBodyStreamWaitWritable(stream);
    return *output ? 0 : -1;
}

static inline bool xl6XhttpBodyStreamFail(xhttpbodystream* stream, xerror* cause)
{
    return xrtHttpBodyStreamFail(stream, cause);
}

static inline int xl6XhttpBodyStreamInfo(const xhttpbodystream* stream, xhttpbodystreaminfo* output)
{
    return xrtHttpBodyStreamInfo(stream, output) ? 1 : 0;
}

int xl6XhttpStreamWriteTake(xhttpbodystream*, xbuffer*);
int xl6XhttpStreamWriteParts(xhttpbodystream*, const xbytesview*, size_t);

typedef struct XL6XhttpBodyOutput XL6XhttpBodyOutput;
typedef bool (*XL6XhttpBodyFill)(XL6XhttpBodyOutput*, void*);

size_t xl6XhttpBodyOutputRemaining(XL6XhttpBodyOutput*);
bool xl6XhttpBodyOutputAppend(XL6XhttpBodyOutput*, xbytesview);
bool xl6XhttpBodyOutputText(XL6XhttpBodyOutput*, xstrview);
bool xl6XhttpBodyOutputByte(XL6XhttpBodyOutput*, uint8_t);
int xl6XhttpStreamBuild(xhttpbodystream*, size_t, XL6XhttpBodyFill, void*);

#endif
