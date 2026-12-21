#ifndef XLANG_XHTTP_BODY_H
#define XLANG_XHTTP_BODY_H

#include "xlang_xhttp.h"
#include <__xl_runtime/xl6_foreign_view.h>

typedef struct XL6XhttpBodyRead XL6XhttpBodyRead;
typedef struct XL6XhttpBodySourceOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6XhttpBodySourceOwner;
typedef void (*XL6XhttpBodySource)(XL6XhttpBodyRead*, void*);

uint64_t xl6XhttpBodyReadOffset(XL6XhttpBodyRead*);
size_t xl6XhttpBodyReadLimit(XL6XhttpBodyRead*);
bool xl6XhttpBodyReadEnd(XL6XhttpBodyRead*);
bool xl6XhttpBodyReadBytes(XL6XhttpBodyRead*, const xvalue*, size_t, size_t);
int xl6XhttpBodyGenerate(uint64_t, bool, XL6XhttpBodySource, void*, const XL6XhttpBodySourceOwner*, xhttpbody**);

typedef struct XL6XhttpBodyParts XL6XhttpBodyParts;

extern const XL6_ForeignViewDescriptorV1 xl6XhttpBodyPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpBodyReaderPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpBodyChunkPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpBodyReadyPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpBodyPartsPolicy;

/* Distinguish this owned xfuture view from other packages during ABI checks. */
#define xl6XhttpBodyReadyDrop xrtFutureDestroy

void xl6XhttpReleasePinnedBodyBytes(void*, cbytes, size_t);

static inline int xl6XhttpBodyEmpty(xhttpbody** output)
{
    *output = xrtHttpBodyEmpty();
    return *output ? 0 : -1;
}

static inline int xl6XhttpBodyCopy(xbytesview data, xhttpbody** output)
{
    *output = xrtHttpBodyCopy(data);
    return *output ? 0 : -1;
}

/* Consume the complete view during the call, including embedded NULs. */
static inline int xl6XhttpBodyFromText(xstrview text, xhttpbody** output)
{
    return xl6XhttpBodyCopy((xbytesview){(cbytes)text.Data, text.Size}, output);
}

static inline bool xl6XhttpBodyAppendText(xbuffer* builder, xstrview text)
{
    return xrtBufferAppend(builder, (xbytesview){(cbytes)text.Data, text.Size});
}

static inline bool xl6XhttpBodyPrependText(xbuffer* builder, xstrview text)
{
    return xrtBufferInsert(builder, 0, (xbytesview){(cbytes)text.Data, text.Size});
}

static inline int xl6XhttpBodyRetain(xhttpbody* body, xhttpbody** output)
{
    *output = xrtHttpBodyRef(body);
    return *output ? 0 : -1;
}

static inline int xl6XhttpBodyOpen(xhttpbody* body, xhttpbodyreader** output)
{
    *output = xrtHttpBodyOpen(body);
    return *output ? 0 : -1;
}

static inline int xl6XhttpBodyWait(xhttpbodyreader* reader, xfuture** output)
{
    *output = xrtHttpBodyReaderWait(reader);
    return *output ? 0 : -1;
}

static inline int xl6XhttpBodyRead(xhttpbodyreader* reader, void* buffer, size_t capacity, size_t* size)
{
    return xrtHttpBodyRead(reader, buffer, capacity, size);
}

static inline bool xl6XhttpBodyReaderHasCause(const xhttpbodyreader* reader)
{
    return xrtHttpBodyReaderError(reader) != NULL;
}

int xl6XhttpBodyBorrowBytes(const xvalue*, xhttpbody**);
xbytesview xl6XhttpBodyView(const xhttpbody*);
int xl6XhttpBodyNext(xhttpbodyreader*, size_t, xhttpbodychunk*);
bool xl6XhttpBodyReaderRaiseCause(const xhttpbodyreader*);
bool xl6XhttpBodyReadyRaiseCause(const xfuture*);
int xl6XhttpBodyChunkAllocate(xhttpbodychunk**);
void xl6XhttpBodyChunkDrop(xhttpbodychunk*);
xbytesview xl6XhttpBodyChunkCopy(const xhttpbodychunk*);
int xl6XhttpBodyPartsAllocate(XL6XhttpBodyParts**);
void xl6XhttpBodyPartsDrop(XL6XhttpBodyParts*);
bool xl6XhttpBodyPartsAppendBytes(XL6XhttpBodyParts*, const xvalue*);
bool xl6XhttpBodyPartsAppendBody(XL6XhttpBodyParts*, xhttpbody*);
int xl6XhttpBodyPartsBuild(const XL6XhttpBodyParts*, xhttpbody**);

extern const XL6_ForeignViewDescriptorV1 xl6XhttpBodyBuilderPolicy;
int xl6XhttpBodyBuilderCreate(xbuffer**);
int xl6XhttpBodyBuilderTake(xbuffer*, xhttpbody**);
int xl6XhttpRepeatBody(const xvalue*, uint64, xhttpbody**);

static inline size_t xl6XhttpBuilderSize(const xbuffer* input) { return input->Size; }

#endif
