#ifndef XLANG_XHTTP_SSE_H
#define XLANG_XHTTP_SSE_H

#include "xlang_xhttp_headers.h"

typedef struct XL6XhttpSseRead {
    xhttpsseparsestatus Status;
    size_t Consumed;
    xhttpsseitemkind Kind;
    xhttpsseerrorinfo Error;
} XL6XhttpSseRead;

typedef struct XL6XhttpSseParser XL6XhttpSseParser;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpSseParserPolicy;
int xl6XhttpSseParserOpen(const xhttpsseparserconfig* config, XL6XhttpSseParser** result);
void xl6XhttpSseParserDrop(XL6XhttpSseParser* parser);
void xl6XhttpSseParserRead(XL6XhttpSseParser* parser, xbytesview input, bool end, XL6XhttpSseRead* result);
void xl6XhttpSseParserLastRead(const XL6XhttpSseParser* parser, XL6XhttpSseRead* result);
bool xl6XhttpSseParserRaiseCause(const XL6XhttpSseParser* parser);
void xl6XhttpSseParserItem(const XL6XhttpSseParser* parser, xbytesview* type, xbytesview* data,
    xbytesview* id, xbytesview* comment, uint64* retry);
void xl6XhttpSseParserReset(XL6XhttpSseParser* parser);
void xl6XhttpSseParserReconnect(XL6XhttpSseParser* parser);
bool xl6XhttpSseParserTrim(XL6XhttpSseParser* parser);
xbytesview xl6XhttpSseParserLastEventId(const XL6XhttpSseParser* parser);
uint64 xl6XhttpSseParserRetry(const XL6XhttpSseParser* parser);

static inline xbytesview xl6XhttpSseBytes(xstrview view)
{
    return (xbytesview){(const uint8*)view.Data, view.Size};
}

static inline int xl6XhttpSseEventSize(const xhttpsseevent* event, size_t* count)
{
    return xrtHttpSseEventSize(event, count);
}

static inline int xl6XhttpSseEventWrite(const xhttpsseevent* event, void* output, size_t capacity, size_t* count)
{
    *count = 0;
    if (xrtHttpSseEventWrite(event, output, capacity, count)) return 1;
    if (output && *count > capacity && xrtErrorKind(xrtGetError()) == XERR_RANGE) xrtClearError();
    return 0;
}

static inline int xl6XhttpSseEventBuild(const xhttpsseevent* event, char** data, size_t* count)
{
    *data = xrtHttpSseEventBuild(event, count);
    return *data ? 0 : -1;
}

static inline int xl6XhttpSseCommentSize(xbytesview comment, size_t* count)
{
    return xrtHttpSseCommentSize(xl6XhttpBytesAsTextView(comment), count);
}

static inline int xl6XhttpSseCommentWrite(xbytesview comment, void* output, size_t capacity, size_t* count)
{
    *count = 0;
    if (xrtHttpSseCommentWrite(xl6XhttpBytesAsTextView(comment), output, capacity, count)) return 1;
    if (output && *count > capacity && xrtErrorKind(xrtGetError()) == XERR_RANGE) xrtClearError();
    return 0;
}

static inline int xl6XhttpSseCommentBuild(xbytesview comment, char** data, size_t* count)
{
    *data = xrtHttpSseCommentBuild(xl6XhttpBytesAsTextView(comment), count);
    return *data ? 0 : -1;
}

static inline bool xl6XhttpSseLastEventIdValid(xbytesview id)
{
    return xrtHttpSseLastEventIdValid(xl6XhttpBytesAsTextView(id));
}

static inline bool xl6XhttpSseContentTypeValid(xbytesview contentType)
{
    return xrtHttpSseContentTypeValid(xl6XhttpBytesAsTextView(contentType));
}

static inline bool xl6XhttpSseRequestHeaders(xhttpheaders* headers, xbytesview id)
{
    return xrtHttpSseRequestHeaders(headers, xl6XhttpBytesAsTextView(id));
}

bool xl6XhttpSseParserReconfigure(XL6XhttpSseParser* parser, const xhttpsseparserconfig* config);

#endif
