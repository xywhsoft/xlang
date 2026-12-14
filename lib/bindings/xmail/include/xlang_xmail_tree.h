#ifndef XLANG_XMAIL_TREE_H
#define XLANG_XMAIL_TREE_H

#include "xlang_xmail_fields.h"
#include <__xl_runtime/xl6_foreign_view.h>

typedef struct XL6MailTreeCall { const xmailtree* Tree; } XL6MailTreeCall;
typedef struct XL6MailPartWatch { const xmailpart* Part; } XL6MailPartWatch;

extern const XL6_ForeignViewDescriptorV1 xl6MailTreePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6MailPartPolicy;
int xl6MailTreeParse(xbytesview source, const xmailtreelimits* limits, xmailtree** output);
void xl6MailTreeFree(xmailtree* tree);

static inline xbytesview xl6MailTreeSource(const xmailtree* tree)
{
    return xl6MailAsBytes(tree->Source);
}

static inline const xmailpart* xl6MailTreeRoot(const xmailtree* tree)
{
    return tree->Root;
}

static inline const xmailpart* xl6MailPartChild(const xmailpart* part, size_t index)
{
    if (index >= part->ChildCount) {
        xrtSetErrorKind(XERR_RANGE);
        return NULL;
    }
    return &part->Children[index];
}

static inline size_t xl6MailPartHeaderCount(const xmailpart* part)
{
    return part->Message.HeaderCount;
}

static inline xbytesview xl6MailPartSource(const xmailpart* part)
{
    return xl6MailAsBytes(part->Message.Source);
}

static inline xbytesview xl6MailPartHeaders(const xmailpart* part)
{
    return xl6MailAsBytes(part->Message.Headers);
}

static inline xbytesview xl6MailPartRawBody(const xmailpart* part)
{
    return xl6MailAsBytes(part->Message.Body);
}

static inline xbytesview xl6MailPartContentType(const xmailpart* part)
{
    return xl6MailAsBytes(part->ContentType.Source);
}

static inline xbytesview xl6MailPartMediaType(const xmailpart* part)
{
    return xl6MailAsBytes(part->ContentType.Type);
}

static inline xbytesview xl6MailPartMediaSubtype(const xmailpart* part)
{
    return xl6MailAsBytes(part->ContentType.Subtype);
}

static inline xbytesview xl6MailPartMediaParameters(const xmailpart* part)
{
    return xl6MailAsBytes(part->ContentType.Parameters);
}

static inline xbytesview xl6MailPartDisposition(const xmailpart* part)
{
    return xl6MailAsBytes(part->Disposition.Source);
}

static inline xbytesview xl6MailPartDispositionType(const xmailpart* part)
{
    return xl6MailAsBytes(part->Disposition.Type);
}

static inline xbytesview xl6MailPartDispositionParameters(const xmailpart* part)
{
    return xl6MailAsBytes(part->Disposition.Parameters);
}

static inline xbytesview xl6MailPartFileName(const xmailpart* part)
{
    return xl6MailAsBytes(part->FileName);
}

static inline xbytesview xl6MailPartContentId(const xmailpart* part)
{
    return xl6MailAsBytes(part->ContentId);
}

static inline xbytesview xl6MailPartPreamble(const xmailpart* part)
{
    return xl6MailAsBytes(part->Preamble);
}

static inline xbytesview xl6MailPartEpilogue(const xmailpart* part)
{
    return xl6MailAsBytes(part->Epilogue);
}

static inline xbytesview xl6MailPartData(const xmailpart* part)
{
    return part->Data;
}

#endif
