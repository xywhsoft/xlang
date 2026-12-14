#ifndef XL6_XMAIL_STREAM_REFERENCE_H
#define XL6_XMAIL_STREAM_REFERENCE_H

#include "reference.h"

static inline bool xmailBenchCountChunk(xbytesview chunk, void* context)
{
    *(size_t*)context += chunk.Size;
    return true;
}

static inline bool xmailBenchBuild(xbytesview data, int count)
{
    xmailbuilder builder;
    size_t total = 0;
    if (!xrtMailBuilderInit(&builder, xmailBenchCountChunk, &total) ||
        !xrtMailBuilderHeader(&builder, (xstrview){"X-Tag", 5}, (xstrview){"ok", 2}, 0) ||
        !xrtMailBuilderHeadersEnd(&builder)) return false;
    for (int i = 0; i < count; ++i) {
        if (!xrtMailBuilderBody(&builder, data.Data, data.Size)) return false;
    }
    return xrtMailBuilderFinish(&builder) && total == 13 + data.Size * (size_t)count;
}

static inline bool xmailBenchDotStream(xbytesview first, xbytesview second)
{
    xmaildotwriter writer;
    size_t total = 0;
    return xrtMailDotWriterInit(&writer) &&
           xrtMailDotWriterWrite(&writer, first, xmailBenchCountChunk, &total) &&
           xrtMailDotWriterWrite(&writer, second, xmailBenchCountChunk, &total) &&
           xrtMailDotWriterFinish(&writer, xmailBenchCountChunk, &total) && total == 17;
}

#endif
