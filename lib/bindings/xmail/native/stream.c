#include "xlang_xmail_stream.h"

/* The upstream writer stores only the CRLF state. Keep the synchronous
 * sink on the caller stack and expose each view just for its callback. */
typedef struct MailSink {
    XL6MailWrite Write;
    void* Context;
} MailSink;

typedef struct MailDotOwner {
    xmaildotwriter Native;
    bool Busy;
} MailDotOwner;

static bool deliverChunk(xbytesview data, void* context)
{
    const MailSink* sink = context;
    return sink->Write(&data, sink->Context);
}

int xl6MailDotWriterInit(xmaildotwriter** output)
{
    *output = NULL;
    MailDotOwner* owner = xrtMalloc(sizeof(*owner));
    if (!owner) return -1;
    if (!xrtMailDotWriterInit(&owner->Native)) {
        xrtFree(owner);
        return -1;
    }
    owner->Busy = false;
    *output = &owner->Native;
    return 0;
}

void xl6MailDropDotWriter(xmaildotwriter* writer)
{
    xrtFree((MailDotOwner*)writer);
}

static bool enterWriter(MailDotOwner* owner)
{
    /* A recursive call would overwrite the state that XRT commits on return. */
    if (owner->Busy) {
        xrtSetErrorInfo(XERR_STATE, "xrt.mail", XMAIL_ERROR_CALLBACK,
            "mail dot writer cannot be reentered from its output callback");
        return false;
    }
    owner->Busy = true;
    return true;
}

bool xl6MailDotWriterWrite(xmaildotwriter* writer, xbytesview data, XL6MailWrite sink, void* context)
{
    MailDotOwner* owner = (MailDotOwner*)writer;
    if (!enterWriter(owner)) return false;
    MailSink target = {sink, context};
    bool ok = xrtMailDotWriterWrite(writer, data, deliverChunk, &target);
    owner->Busy = false;
    return ok;
}

bool xl6MailDotWriterFinish(xmaildotwriter* writer, XL6MailWrite sink, void* context)
{
    MailDotOwner* owner = (MailDotOwner*)writer;
    if (!enterWriter(owner)) return false;
    MailSink target = {sink, context};
    bool ok = xrtMailDotWriterFinish(writer, deliverChunk, &target);
    owner->Busy = false;
    return ok;
}

/* Builder methods receive the exact xmailbuilder pointer. XRT retains the
 * callback address and context across calls, so the owner keeps one reference. */
typedef struct MailBuilderOwner {
    xmailbuilder Native;
    MailSink Sink;
    XL6MailWriteOwner Owner;
} MailBuilderOwner;

static bool writeBuilderChunk(xbytesview data, void* context)
{
    const MailBuilderOwner* builder = context;
    const XL6MailWriteOwner* owner = &builder->Owner;
    if (!owner->Hold(owner->reference.Data)) return false;
    bool accepted = builder->Sink.Write(&data, builder->Sink.Context);
    xerror* primary = xrtTakeError();
    bool dropped = owner->Drop(owner->reference.Data);
    if (primary) xrtSetErrorTake(primary);
    return accepted && dropped;
}

int xl6MailBuilderInit(XL6MailWrite sink, void* context, const XL6MailWriteOwner* owner, xmailbuilder** output)
{
    *output = NULL;
    if (!sink || !owner || !owner->Hold || !owner->Drop) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    MailBuilderOwner* builder = xrtMalloc(sizeof(*builder));
    if (!builder) return -1;
    if (!xrtMailBuilderInit(&builder->Native, writeBuilderChunk, builder) ||
        !owner->Hold(owner->reference.Data)) {
        xrtFree(builder);
        return -1;
    }
    builder->Sink = (MailSink){sink, context};
    builder->Owner = *owner;
    *output = &builder->Native;
    return 0;
}

void xl6MailDropBuilder(xmailbuilder* builder)
{
    MailBuilderOwner* owner = (MailBuilderOwner*)builder;
    if (!owner) return;
    xerror* primary = xrtTakeError();
    (void)owner->Owner.Drop(owner->Owner.reference.Data);
    xrtFree(owner);
    if (primary) xrtSetErrorTake(primary);
}

static bool traceBuilder(const void* raw, XL6_ModuleOwnershipVisit visit, void* user)
{
    const MailBuilderOwner* builder = raw;
    return visit(builder->Owner.reference, user);
}

static bool destroyBuilder(void* raw)
{
    xl6MailDropBuilder(raw);
    return true;
}

static bool destroyDotWriter(void* raw)
{
    xl6MailDropDotWriter(raw);
    return true;
}

static bool beginStreamCall(void* raw, void* storage)
{
    ((XL6MailStreamCall*)storage)->Stream = raw;
    return true;
}

static bool endStreamCall(void* storage)
{
    ((XL6MailStreamCall*)storage)->Stream = NULL;
    return true;
}

/* A callback can close the stream. Keep its storage and callback alive
 * until the outermost native call has left the upstream implementation. */
const XL6_ForeignViewDescriptorV1 xl6MailBuilderPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmail.builder",
    .watchAlignment = 1,
    .callBytes = sizeof(XL6MailStreamCall),
    .callAlignment = _Alignof(XL6MailStreamCall),
    .CallBegin = beginStreamCall,
    .CallEnd = endStreamCall,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY,
    .Destroy = destroyBuilder,
    .TraceRaw = traceBuilder
};

const XL6_ForeignViewDescriptorV1 xl6MailDotWriterPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmail.dot-writer",
    .watchAlignment = 1,
    .callBytes = sizeof(XL6MailStreamCall),
    .callAlignment = _Alignof(XL6MailStreamCall),
    .CallBegin = beginStreamCall,
    .CallEnd = endStreamCall,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY,
    .Destroy = destroyDotWriter
};
