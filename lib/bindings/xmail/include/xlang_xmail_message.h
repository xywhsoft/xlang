#ifndef XLANG_XMAIL_MESSAGE_H
#define XLANG_XMAIL_MESSAGE_H

#include <string.h>
#include "xlang_xmail_fields.h"
#include <__xl_runtime/xl6_foreign_view.h>

extern const XL6_ForeignViewDescriptorV1 xl6MailWriteReportPolicy;
static inline void xl6MailWriteReportInit(XL6MailWriteReport* report) { *report = (XL6MailWriteReport){0}; }
static inline void xl6MailWriteReportDrop(XL6MailWriteReport* report) { (void)report; }

/* These records may escape the call. All byte offsets refer to the
 * original wire message, never to a decoded or unfolded copy. */
typedef struct XL6MailMessageInfo {
    size_t HeaderCount, HeaderBytes, BodyOffset, BodyBytes;
} XL6MailMessageInfo;

typedef struct XL6MailHeaderInfo {
    int Status;
    size_t NameOffset, NameBytes, ValueOffset, ValueBytes;
} XL6MailHeaderInfo;

typedef struct XL6MailMultipartInfo {
    size_t Parts, BodyBytes, PreambleBytes, EpilogueBytes;
} XL6MailMultipartInfo;

typedef struct XL6MailPartInfo {
    int Status;
    size_t SourceOffset, SourceBytes, HeaderBytes, BodyOffset, BodyBytes;
} XL6MailPartInfo;

static inline XL6MailPartInfo xl6MailDescribePart(xstrview source, const xmailmultipartview* part)
{
    return (XL6MailPartInfo){
        .Status = XMAIL_NEXT_ITEM,
        .SourceOffset = (size_t)(part->Source.Data - source.Data),
        .SourceBytes = part->Source.Size,
        .HeaderBytes = part->Headers.Size,
        .BodyOffset = (size_t)(part->Body.Data - source.Data),
        .BodyBytes = part->Body.Size
    };
}

/* Each part is a slice of the original message. Even after a match, validate
 * the rest of this level before publishing either offsets or a summary. */
static inline int xl6MailScanMultipart(const xmailmessageview* message, xbytesview boundary,
    size_t maxParts, XL6MailMultipartInfo* summary, size_t index, XL6MailPartInfo* selected)
{
    xmailmultipartcursor cursor;
    xmailmultipartview part;
    XL6MailPartInfo match = {.Status = XMAIL_NEXT_END};
    size_t bytesInParts = 0;
    if (!xrtMailMultipartCursorInit(&cursor, message->Body, xl6MailAsText(boundary), maxParts)) return 0;
    xmailnext status;
    while ((status = xrtMailMultipartNext(&cursor, &part)) == XMAIL_NEXT_ITEM) {
        /* The disjoint bodies together fit in message->Source.Size. */
        bytesInParts += part.Body.Size;
        if (selected && cursor.Parts - 1 == index) {
            match = xl6MailDescribePart(message->Source, &part);
        }
    }
    if (status != XMAIL_NEXT_END) return 0;
    if (summary) {
        *summary = (XL6MailMultipartInfo){cursor.Parts, bytesInParts, cursor.Preamble.Size, cursor.Epilogue.Size};
    }
    if (selected) *selected = match;
    return 1;
}

static inline int xl6MailMultipartInfo(const xmailmessageview* message, xbytesview boundary,
    size_t maxParts, XL6MailMultipartInfo* output)
{
    return xl6MailScanMultipart(message, boundary, maxParts, output, 0, NULL);
}

static inline int xl6MailPartInfo(const xmailmessageview* message, xbytesview boundary,
    size_t index, size_t maxParts, XL6MailPartInfo* output)
{
    return xl6MailScanMultipart(message, boundary, maxParts, NULL, index, output);
}

static inline int xl6MailMessagePartInfo(xbytesview source, xbytesview boundary, size_t index,
    size_t maxParts, size_t maxHeaderBytes, size_t maxHeaders, XL6MailPartInfo* output)
{
    xmailmessageview message;
    return xrtMailMessageParse(xl6MailAsText(source), maxHeaderBytes, maxHeaders, &message) &&
        xl6MailPartInfo(&message, boundary, index, maxParts, output);
}

/* Validate the entire MIME level before touching caller-owned storage. */
static inline int xl6MailPartBodyInto(const xmailmessageview* message, void* buffer, size_t capacity,
    xbytesview boundary, size_t index, size_t maxParts, XL6MailPartInfo* output)
{
    XL6MailPartInfo part;
    if (!xl6MailPartInfo(message, boundary, index, maxParts, &part)) return 0;
    if (part.BodyBytes > capacity || (part.BodyBytes && !buffer)) {
        xrtSetErrorInfo(XERR_RANGE, "xrt.mail", 0, "part body exceeds output buffer");
        return 0;
    }
    if (part.BodyBytes) memmove(buffer, message->Source.Data + part.BodyOffset, part.BodyBytes);
    *output = part;
    return 1;
}

static inline int xl6MailMessagePartBodyInto(void* buffer, size_t capacity, xbytesview source,
    xbytesview boundary, size_t index, size_t maxParts, size_t maxHeaderBytes, size_t maxHeaders,
    XL6MailPartInfo* output)
{
    xmailmessageview message;
    return xrtMailMessageParse(xl6MailAsText(source), maxHeaderBytes, maxHeaders, &message) &&
        xl6MailPartBodyInto(&message, buffer, capacity, boundary, index, maxParts, output);
}

static inline int xl6MailMessageMultipartInfo(xbytesview source, xbytesview boundary, size_t maxParts,
    size_t maxHeaderBytes, size_t maxHeaders, XL6MailMultipartInfo* output)
{
    xmailmessageview message;
    return xrtMailMessageParse(xl6MailAsText(source), maxHeaderBytes, maxHeaders, &message) &&
        xl6MailMultipartInfo(&message, boundary, maxParts, output);
}

static inline int xl6MailMessageInfo(xbytesview source, size_t maxHeaderBytes, size_t maxHeaders,
    XL6MailMessageInfo* output)
{
    xmailmessageview message;
    if (!xrtMailMessageParse(xl6MailAsText(source), maxHeaderBytes, maxHeaders, &message)) return 0;
    *output = (XL6MailMessageInfo){message.HeaderCount, message.Headers.Size,
        source.Size - message.Body.Size, message.Body.Size};
    return 1;
}

static inline int xl6MailHeaderInfo(const xmailmessageview* message, xstrview name, size_t occurrence,
    XL6MailHeaderInfo* output)
{
    xmailheaderview header;
    xmailnext status = xrtMailMessageHeader(message, name, occurrence, &header);
    if (status == XMAIL_NEXT_ERROR) return 0;
    *output = (XL6MailHeaderInfo){.Status = status};
    if (status == XMAIL_NEXT_ITEM) {
        /* The native cursor returns slices of Source even for an empty value. */
        output->NameOffset = (size_t)(header.Name.Data - message->Source.Data);
        output->NameBytes = header.Name.Size;
        output->ValueOffset = (size_t)(header.Value.Data - message->Source.Data);
        output->ValueBytes = header.Value.Size;
    }
    return 1;
}

static inline int xl6MailMessageHeaderInfo(xbytesview source, xstrview name, size_t occurrence,
    size_t maxHeaderBytes, size_t maxHeaders, XL6MailHeaderInfo* output)
{
    xmailmessageview message;
    return xrtMailMessageParse(xl6MailAsText(source), maxHeaderBytes, maxHeaders, &message) &&
        xl6MailHeaderInfo(&message, name, occurrence, output);
}

/* Copy only after validating the whole message, occurrence and destination.
 * A missing field and a present empty value both leave the buffer untouched. */
static inline int xl6MailHeaderValueInto(const xmailmessageview* message, void* buffer, size_t capacity,
    xstrview name, size_t occurrence, XL6MailHeaderInfo* output)
{
    XL6MailHeaderInfo field;
    if (!xl6MailHeaderInfo(message, name, occurrence, &field)) return 0;
    if (field.ValueBytes > capacity || (field.ValueBytes && !buffer)) {
        xrtSetErrorInfo(XERR_RANGE, "xrt.mail", 0, "header value exceeds output buffer");
        return 0;
    }
    if (field.ValueBytes) memcpy(buffer, message->Source.Data + field.ValueOffset, field.ValueBytes);
    *output = field;
    return 1;
}

static inline int xl6MailMessageHeaderValueInto(void* buffer, size_t capacity, xbytesview source,
    xstrview name, size_t occurrence, size_t maxHeaderBytes, size_t maxHeaders, XL6MailHeaderInfo* output)
{
    xmailmessageview message;
    return xrtMailMessageParse(xl6MailAsText(source), maxHeaderBytes, maxHeaders, &message) &&
        xl6MailHeaderValueInto(&message, buffer, capacity, name, occurrence, output);
}

extern const XL6_ForeignViewDescriptorV1 xl6MailMessagePolicy;
int xl6MailMessageParse(xvalue* source, size_t maxHeaderBytes, size_t maxHeaders, xmailmessageview** output);
void xl6MailMessageDrop(xmailmessageview* message);

static inline xbytesview xl6MailMessageSource(const xmailmessageview* message)
{
    return xl6MailAsBytes(message->Source);
}

static inline xbytesview xl6MailMessageHeaders(const xmailmessageview* message)
{
    return xl6MailAsBytes(message->Headers);
}

static inline xbytesview xl6MailMessageRawBody(const xmailmessageview* message)
{
    return xl6MailAsBytes(message->Body);
}

static inline int xl6MailMessageHeader(const xmailmessageview* message, xstrview name, size_t occurrence,
    int* status, xbytesview* field, xbytesview* value)
{
    xmailheaderview header = {0};
    *status = xrtMailMessageHeader(message, name, occurrence, &header);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    *field = xl6MailAsBytes(header.Name);
    *value = xl6MailAsBytes(header.Value);
    return 0;
}

static inline int xl6MailMessageTransfer(const xmailmessageview* message, uint32* output)
{
    xmailtransfer transfer;
    if (!xrtMailMessageTransfer(message, &transfer)) return false;
    *output = transfer;
    return true;
}

static inline int xl6MailMessageBody(const xmailmessageview* message, uint32 transfer, uint32 flags,
    unsigned char** output, size_t* length)
{
    *output = xrtMailMessageBody(message, (xmailtransfer)transfer, flags, length);
    return *output ? 0 : -1;
}

/* Cursor input is pinned. Only explicit field readers materialize byte strings. */

typedef struct XL6MailHeaderCursor {
    xmailheadercursor Cursor;
    xmailheaderview Current;
    xvalue* Input;
} XL6MailHeaderCursor;

extern const XL6_ForeignViewDescriptorV1 xl6MailHeaderPolicy;
void xl6MailHeaderDrop(XL6MailHeaderCursor* owner);
int xl6MailHeaderCursorInit(xvalue* source, XL6MailHeaderCursor** output);
int xl6MailHeaderFromMessage(const xmailmessageview* message, XL6MailHeaderCursor** output);

static inline int xl6MailHeaderNext(XL6MailHeaderCursor* owner, int* status)
{
    *status = xrtMailHeaderNext(&owner->Cursor, &owner->Current);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    if (*status == XMAIL_NEXT_END) owner->Current = (xmailheaderview){0};
    return 0;
}

/* RFC field names use ASCII case folding. Both views carry explicit lengths. */
static inline bool xl6MailNameIs(xstrview name, xstrview expected)
{
    if (!name.Size || name.Size != expected.Size) return false;
    for (size_t i = 0; i < name.Size; ++i) {
        unsigned char a = (unsigned char)name.Data[i];
        unsigned char b = (unsigned char)expected.Data[i];
        if (a == b) continue;
        if (a >= 'A' && a <= 'Z') a += 'a' - 'A';
        if (b >= 'A' && b <= 'Z') b += 'a' - 'A';
        if (a != b) return false;
    }
    return true;
}

static inline bool xl6MailHeaderNameIs(const XL6MailHeaderCursor* owner, xstrview expected)
{
    return xl6MailNameIs(owner->Current.Name, expected);
}

static inline xbytesview xl6MailHeaderName(const XL6MailHeaderCursor* owner)
{
    return xl6MailAsBytes(owner->Current.Name);
}

static inline xbytesview xl6MailHeaderValue(const XL6MailHeaderCursor* owner)
{
    return xl6MailAsBytes(owner->Current.Value);
}

static inline size_t xl6MailHeaderPosition(const XL6MailHeaderCursor* owner)
{
    return owner->Cursor.Position;
}

static inline bool xl6MailHeaderDone(const XL6MailHeaderCursor* owner)
{
    return owner->Cursor.Done;
}

typedef struct XL6MailAddressCursor {
    xmailaddresscursor Cursor;
    xmailaddressview Current;
    xvalue* Input;
} XL6MailAddressCursor;

extern const XL6_ForeignViewDescriptorV1 xl6MailAddressPolicy;
void xl6MailAddressDrop(XL6MailAddressCursor* owner);
int xl6MailAddressCursorInit(xvalue* source, uint32 flags, XL6MailAddressCursor** output);

static inline int xl6MailAddressNext(XL6MailAddressCursor* owner, int* status)
{
    *status = xrtMailAddressNext(&owner->Cursor, &owner->Current);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    if (*status == XMAIL_NEXT_END) owner->Current = (xmailaddressview){0};
    return 0;
}

static inline xbytesview xl6MailAddressSource(const XL6MailAddressCursor* owner)
{
    return xl6MailAsBytes(owner->Current.Source);
}

static inline xbytesview xl6MailAddressName(const XL6MailAddressCursor* owner)
{
    return xl6MailAsBytes(owner->Current.Name);
}

static inline xbytesview xl6MailAddressAddress(const XL6MailAddressCursor* owner)
{
    return xl6MailAsBytes(owner->Current.Address);
}

static inline xbytesview xl6MailAddressLocal(const XL6MailAddressCursor* owner)
{
    return xl6MailAsBytes(owner->Current.Local);
}

static inline xbytesview xl6MailAddressDomain(const XL6MailAddressCursor* owner)
{
    return xl6MailAsBytes(owner->Current.Domain);
}

static inline uint32 xl6MailAddressKind(const XL6MailAddressCursor* owner)
{
    return owner->Current.Kind;
}

static inline size_t xl6MailAddressPosition(const XL6MailAddressCursor* owner)
{
    return owner->Cursor.Position;
}

static inline bool xl6MailAddressDone(const XL6MailAddressCursor* owner)
{
    return owner->Cursor.Done;
}

static inline uint32 xl6MailAddressFlags(const XL6MailAddressCursor* owner)
{
    return owner->Cursor.Flags;
}

static inline bool xl6MailAddressInGroup(const XL6MailAddressCursor* owner)
{
    return owner->Cursor.InGroup;
}

extern const XL6_ForeignViewDescriptorV1 xl6MailParamInfoPolicy;
int xl6MailParamFind(xvalue* source, xstrview name, xmailparaminfo** output);
void xl6MailParamInfoDrop(xmailparaminfo* info);
xvalue* xl6MailParamData(const xmailparaminfo* info);

static inline xbytesview xl6MailParamCharset(const xmailparaminfo* info)
{
    return xl6MailAsBytes(info->Charset);
}

static inline xbytesview xl6MailParamLanguage(const xmailparaminfo* info)
{
    return xl6MailAsBytes(info->Language);
}

typedef struct XL6MailParamCursor {
    xmailparamcursor Cursor;
    xmailparamview Current;
    xvalue* Input;
} XL6MailParamCursor;

extern const XL6_ForeignViewDescriptorV1 xl6MailParamPolicy;
void xl6MailParamDrop(XL6MailParamCursor* owner);
int xl6MailParamCursorInit(xvalue* source, XL6MailParamCursor** output);

static inline int xl6MailParamNext(XL6MailParamCursor* owner, int* status)
{
    *status = xrtMailParamNext(&owner->Cursor, &owner->Current);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    if (*status == XMAIL_NEXT_END) owner->Current = (xmailparamview){0};
    return 0;
}

static inline xbytesview xl6MailParamSource(const XL6MailParamCursor* owner)
{
    return xl6MailAsBytes(owner->Current.Source);
}

static inline xbytesview xl6MailParamRawName(const XL6MailParamCursor* owner)
{
    return xl6MailAsBytes(owner->Current.RawName);
}

static inline bool xl6MailParamNameIs(const XL6MailParamCursor* owner, xstrview expected)
{
    return xl6MailNameIs(owner->Current.Name, expected);
}

static inline xbytesview xl6MailParamName(const XL6MailParamCursor* owner)
{
    return xl6MailAsBytes(owner->Current.Name);
}

static inline xbytesview xl6MailParamRawValue(const XL6MailParamCursor* owner)
{
    return xl6MailAsBytes(owner->Current.RawValue);
}

static inline xbytesview xl6MailParamValue(const XL6MailParamCursor* owner)
{
    return xl6MailAsBytes(owner->Current.Value);
}

static inline size_t xl6MailParamSection(const XL6MailParamCursor* owner)
{
    return owner->Current.Section;
}

static inline bool xl6MailParamExtended(const XL6MailParamCursor* owner)
{
    return owner->Current.Extended;
}

static inline bool xl6MailParamContinued(const XL6MailParamCursor* owner)
{
    return owner->Current.Continued;
}

static inline bool xl6MailParamQuoted(const XL6MailParamCursor* owner)
{
    return owner->Current.Quoted;
}

static inline size_t xl6MailParamPosition(const XL6MailParamCursor* owner)
{
    return owner->Cursor.Position;
}

static inline bool xl6MailParamDone(const XL6MailParamCursor* owner)
{
    return owner->Cursor.Done;
}

typedef struct XL6MailMultipartCursor {
    xmailmultipartcursor Cursor;
    xmailmultipartview Current;
    xvalue* Input;
    xvalue* Boundary;
} XL6MailMultipartCursor;

extern const XL6_ForeignViewDescriptorV1 xl6MailMultipartPolicy;
void xl6MailMultipartDrop(XL6MailMultipartCursor* owner);
int xl6MailMultipartCursorInit(xvalue* source, xvalue* boundary, size_t maxParts, XL6MailMultipartCursor** output);
int xl6MailMultipartFromMessage(const xmailmessageview* message, xvalue* boundary, size_t maxParts, XL6MailMultipartCursor** output);

static inline int xl6MailMultipartNext(XL6MailMultipartCursor* owner, int* status)
{
    *status = xrtMailMultipartNext(&owner->Cursor, &owner->Current);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    if (*status == XMAIL_NEXT_END) owner->Current = (xmailmultipartview){0};
    return 0;
}

/* Use the retained input, not the multipart body, so a cursor created from a
 * message reports offsets from the beginning of the complete message. */
static inline int xl6MailMultipartNextInfo(XL6MailMultipartCursor* owner, XL6MailPartInfo* output)
{
    xbytesview source;
    int status;
    *output = (XL6MailPartInfo){.Status = XMAIL_NEXT_END};
    if (!xrtValueGetBytes(owner->Input, &source)) return -1;
    if (xl6MailMultipartNext(owner, &status) != 0) return -1;
    if (status == XMAIL_NEXT_ITEM)
        *output = xl6MailDescribePart(xl6MailAsText(source), &owner->Current);
    return 0;
}

static inline xbytesview xl6MailMultipartSource(const XL6MailMultipartCursor* owner)
{
    return xl6MailAsBytes(owner->Current.Source);
}

static inline xbytesview xl6MailMultipartHeaders(const XL6MailMultipartCursor* owner)
{
    return xl6MailAsBytes(owner->Current.Headers);
}

static inline xbytesview xl6MailMultipartBody(const XL6MailMultipartCursor* owner)
{
    return xl6MailAsBytes(owner->Current.Body);
}

static inline xbytesview xl6MailMultipartPreamble(const XL6MailMultipartCursor* owner)
{
    return xl6MailAsBytes(owner->Cursor.Preamble);
}

static inline xbytesview xl6MailMultipartEpilogue(const XL6MailMultipartCursor* owner)
{
    return xl6MailAsBytes(owner->Cursor.Epilogue);
}

static inline size_t xl6MailMultipartPosition(const XL6MailMultipartCursor* owner)
{
    return owner->Cursor.Position;
}

static inline bool xl6MailMultipartDone(const XL6MailMultipartCursor* owner)
{
    return owner->Cursor.Done;
}

static inline size_t xl6MailMultipartParts(const XL6MailMultipartCursor* owner)
{
    return owner->Cursor.Parts;
}

static inline size_t xl6MailMultipartMaxParts(const XL6MailMultipartCursor* owner)
{
    return owner->Cursor.MaxParts;
}

static inline bool xl6MailMultipartClosed(const XL6MailMultipartCursor* owner)
{
    return owner->Cursor.Closed;
}

static inline int xl6MailMessageBodyWrite(const xmailmessageview* message, uint32 transfer, uint32 flags,
    void* output, size_t capacity, XL6MailWriteReport* report, size_t* length)
{
    *length = SIZE_MAX;
    int ok = xrtMailMessageBodyWrite(message, (xmailtransfer)transfer, flags, output, capacity, length);
    return xl6MailRecordWrite(report, ok, *length);
}

/* The section is borrowed from the cursor. Before next() and after END
 * there is no current parameter. Use the native invalid-input path. */
static inline int xl6MailParamDecodeWrite(const XL6MailParamCursor* owner,
    void* output, size_t capacity, XL6MailWriteReport* report, size_t* length, xbytesview* charset, xbytesview* language)
{
    xstrview cs = {0}, lang = {0};
    const xmailparamview* part = owner->Current.Source.Data ? &owner->Current : NULL;
    *length = SIZE_MAX;
    int ok = xrtMailParamDecodeWrite(part, output, capacity, length, &cs, &lang);
    if (!xl6MailRecordWrite(report, ok, *length)) return 0;
    *charset = xl6MailAsBytes(cs);
    *language = xl6MailAsBytes(lang);
    return 1;
}

/* END is a normal lookup miss. The upstream API only writes its output
 * size and metadata for an item, so initialize the empty return explicitly. */
static inline int xl6MailParamFindWrite(xbytesview parameters, xstrview name,
    void* output, size_t capacity, XL6MailWriteReport* report, int* status, size_t* length, xbytesview* charset,
    xbytesview* language, size_t* sections, bool* extended, bool* continued)
{
    xmailparaminfo info = {0};
    *length = SIZE_MAX;
    *status = xrtMailParamFindWrite(xl6MailAsText(parameters), name, output, capacity, length, &info);
    xl6MailRecordWrite(report, *status, *length);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    if (*status == XMAIL_NEXT_END) *length = 0;
    *charset = xl6MailAsBytes(info.Charset);
    *language = xl6MailAsBytes(info.Language);
    *sections = info.Sections;
    *extended = info.Extended;
    *continued = info.Continued;
    return 0;
}

#endif
