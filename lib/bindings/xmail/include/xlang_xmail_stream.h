#ifndef XLANG_XMAIL_STREAM_H
#define XLANG_XMAIL_STREAM_H

#include "xlang_xmail.h"
#include <__xl_runtime/xl6_foreign_view.h>

typedef bool (*XL6MailWrite)(const xbytesview*, void*);

/* XRT passes its view by value. Borrow the address only during this callback. */
typedef struct XL6MailSink {
    XL6MailWrite Write;
    void* Context;
} XL6MailSink;

static inline bool xl6MailDeliverChunk(xbytesview data, void* context)
{
    const XL6MailSink* sink = context;
    return sink->Write(&data, sink->Context);
}

typedef struct XL6MailWriteOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6MailWriteOwner;

typedef struct XL6MailStreamCall { const void* Stream; } XL6MailStreamCall;

extern const XL6_ForeignViewDescriptorV1 xl6MailDotWriterPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6MailBuilderPolicy;

int xl6MailDotWriterInit(xmaildotwriter** output);
void xl6MailDropDotWriter(xmaildotwriter* writer);
bool xl6MailDotWriterWrite(xmaildotwriter* writer, xbytesview data, XL6MailWrite sink, void* context);
bool xl6MailDotWriterFinish(xmaildotwriter* writer, XL6MailWrite sink, void* context);

int xl6MailBuilderInit(XL6MailWrite sink, void* context, const XL6MailWriteOwner* owner, xmailbuilder** output);
void xl6MailDropBuilder(xmailbuilder* builder);

static inline xbytesview xl6MailChunkCopy(const xbytesview* chunk)
{
    return *chunk;
}

static inline xbytesview xl6MailBuilderTail(const xmailbuilder* builder)
{
    return (xbytesview){builder->Tail, builder->TailSize};
}

#endif
