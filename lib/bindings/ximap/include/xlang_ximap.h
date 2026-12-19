#ifndef XLANG_XIMAP_H
#define XLANG_XIMAP_H

#include "xlang_xmail.h"

#define XIMAP_MODULE_IMAP_BODY
#include "../vendor/ximap.h"

/* Offsets count bytes in this call's input. No borrowed pointer escapes. */
typedef struct XL6ImapRange {
    size_t Offset;
    size_t Size;
    bool Present;
} XL6ImapRange;

typedef struct XL6ImapResponse {
    XL6ImapRange Source;
    XL6ImapRange Tag;
    XL6ImapRange Text;
    int Kind;
    int Status;
} XL6ImapResponse;

typedef struct XL6ImapLiteral {
    XL6ImapRange Source;
    size_t Size;
    bool NonSynchronizing;
    bool Binary;
} XL6ImapLiteral;

typedef struct XL6ImapCode {
    XL6ImapRange Source;
    XL6ImapRange Name;
    XL6ImapRange Arguments;
    XL6ImapRange Text;
} XL6ImapCode;

typedef struct XL6ImapNumber {
    XL6ImapRange Source;
    XL6ImapRange Name;
    XL6ImapRange Text;
    uint64 Number;
} XL6ImapNumber;

typedef struct XL6ImapCursor {
    size_t Position;
    bool Done;
} XL6ImapCursor;

static inline XL6ImapRange xl6ImapRange(const char* data, xstrview part)
{
    if (!part.Data) return (XL6ImapRange){0};
    return (XL6ImapRange){(size_t)(part.Data - data), part.Size, true};
}

static inline bool xl6ImapAtomValid(const char* data, size_t size)
{
    return xrtImapAtomValid((xstrview){data, size});
}

static inline bool xl6ImapSequenceSetValid(const char* data, size_t size)
{
    return xrtImapSequenceSetValid((xstrview){data, size});
}

static inline uint64 xl6ImapCapability(const char* data, size_t size)
{
    return xrtImapCapability((xstrview){data, size});
}

static inline int xl6ImapResponseParse(const char* data, size_t size, XL6ImapResponse* out)
{
    ximapresponseview v;
    if (!xrtImapResponseParse((xstrview){data, size}, &v)) return 0;
    *out = (XL6ImapResponse){xl6ImapRange(data, v.Source), xl6ImapRange(data, v.Tag),
        xl6ImapRange(data, v.Text), v.Kind, v.Status};
    return 1;
}

static inline int xl6ImapLiteralParse(const char* data, size_t size, int* status, XL6ImapLiteral* out)
{
    ximapliteralview v;
    *status = xrtImapLiteralParse((xstrview){data, size}, &v);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    if (*status == XMAIL_NEXT_END) {
        *out = (XL6ImapLiteral){0};
        return 0;
    }
    *out = (XL6ImapLiteral){xl6ImapRange(data, v.Source), v.Size,
        v.NonSynchronizing, v.Binary};
    return 0;
}

static inline int xl6ImapCodeParse(const char* data, size_t size, int* status, XL6ImapCode* out)
{
    ximapcodeview v;
    *status = xrtImapCodeParse((xstrview){data, size}, &v);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    if (*status == XMAIL_NEXT_END) {
        *out = (XL6ImapCode){0};
        return 0;
    }
    *out = (XL6ImapCode){xl6ImapRange(data, v.Source), xl6ImapRange(data, v.Name),
        xl6ImapRange(data, v.Arguments), xl6ImapRange(data, v.Text)};
    return 0;
}

static inline int xl6ImapNumberParse(const char* data, size_t size, int* status, XL6ImapNumber* out)
{
    ximapnumberview v;
    *status = xrtImapNumberParse((xstrview){data, size}, &v);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    if (*status == XMAIL_NEXT_END) {
        *out = (XL6ImapNumber){0};
        return 0;
    }
    *out = (XL6ImapNumber){xl6ImapRange(data, v.Source), xl6ImapRange(data, v.Name),
        xl6ImapRange(data, v.Text), v.Number};
    return 0;
}

static inline int xl6ImapAtomCursorInit(const char* data, size_t size, XL6ImapCursor* out)
{
    ximapatomcursor v;
    if (!xrtImapAtomCursorInit(&v, (xstrview){data, size})) return 0;
    *out = (XL6ImapCursor){v.Position, v.Done};
    return 1;
}

/* Reborrow the original text. XRT checks Position against its current length. */
static inline int xl6ImapAtomNext(const XL6ImapCursor* cursor, const char* data, size_t size,
                                  int* status, XL6ImapCursor* next, XL6ImapRange* out)
{
    ximapatomcursor v = {{data, size}, cursor->Position, cursor->Done};
    xstrview atom;
    *status = xrtImapAtomNext(&v, &atom);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    *next = (XL6ImapCursor){v.Position, v.Done};
    *out = *status == XMAIL_NEXT_ITEM ? xl6ImapRange(data, atom) : (XL6ImapRange){0};
    return 0;
}

static inline int xl6ImapQuote(const char* data, size_t size, char** output, size_t* length)
{
    *output = xrtImapQuote((xstrview){data, size}, length);
    return *output ? 0 : -1;
}

static inline int xl6ImapCommand(xstrview tag, xstrview verb, const char* arguments, size_t size,
                                 size_t maxLine, char** output, size_t* length)
{
    *output = xrtImapCommand(tag, verb, (xstrview){arguments, size}, maxLine, length);
    return *output ? 0 : -1;
}

typedef struct XL6ImapDataView {
    XL6ImapRange Source;
    XL6ImapRange Value;
    int Kind;
    uint64 Number;
    size_t LiteralSize;
    bool LiteralNonSynchronizing;
    bool LiteralBinary;
} XL6ImapDataView;

typedef struct XL6ImapDataCursor {
    XL6ImapRange Text;
    size_t Position;
    bool Done;
} XL6ImapDataCursor;

typedef struct XL6ImapListView {
    XL6ImapRange Source;
    XL6ImapRange Attributes;
    XL6ImapRange Extensions;
    XL6ImapDataView Delimiter;
    XL6ImapDataView Mailbox;
} XL6ImapListView;

typedef struct XL6ImapFlagCursor {
    XL6ImapDataCursor Data;
} XL6ImapFlagCursor;

typedef struct XL6ImapMailboxStatusView {
    XL6ImapRange Source;
    XL6ImapDataView Mailbox;
    XL6ImapRange Items;
} XL6ImapMailboxStatusView;

typedef struct XL6ImapStatusCursor {
    XL6ImapDataCursor Data;
} XL6ImapStatusCursor;

typedef struct XL6ImapStatusItem {
    XL6ImapRange Name;
    XL6ImapDataView Value;
} XL6ImapStatusItem;

typedef struct XL6ImapSearchCursor {
    XL6ImapDataCursor Data;
} XL6ImapSearchCursor;

typedef struct XL6ImapSearchItem {
    uint64 Number;
    int Kind;
} XL6ImapSearchItem;

typedef struct XL6ImapESearchView {
    XL6ImapRange Source;
    XL6ImapRange Correlator;
    XL6ImapRange Items;
    bool Uid;
} XL6ImapESearchView;

typedef struct XL6ImapESearchCursor {
    XL6ImapDataCursor Data;
} XL6ImapESearchCursor;

typedef struct XL6ImapESearchItem {
    XL6ImapRange Name;
    XL6ImapDataView Value;
} XL6ImapESearchItem;

typedef struct XL6ImapFetchView {
    XL6ImapRange Source;
    XL6ImapRange Items;
    uint64 Sequence;
} XL6ImapFetchView;

typedef struct XL6ImapFetchCursor {
    XL6ImapRange Text;
    size_t Position;
    bool NeedMore;
    bool Done;
} XL6ImapFetchCursor;

typedef struct XL6ImapFetchItem {
    XL6ImapRange Attribute;
    XL6ImapDataView Value;
} XL6ImapFetchItem;

typedef struct XL6ImapBodyView {
    XL6ImapRange Source;
    XL6ImapRange Children;
    XL6ImapRange Extensions;
    XL6ImapDataView Type;
    XL6ImapDataView Subtype;
    XL6ImapDataView Parameters;
    XL6ImapDataView Id;
    XL6ImapDataView Description;
    XL6ImapDataView Encoding;
    XL6ImapDataView Envelope;
    XL6ImapDataView Body;
    XL6ImapDataView Md5;
    XL6ImapDataView Disposition;
    XL6ImapDataView Language;
    XL6ImapDataView Location;
    uint64 Octets;
    uint64 Lines;
    size_t ChildCount;
    int Kind;
} XL6ImapBodyView;

typedef struct XL6ImapBodyCursor {
    XL6ImapDataCursor Data;
    size_t Remaining;
} XL6ImapBodyCursor;

typedef struct XL6ImapBodyParamCursor {
    XL6ImapDataCursor Data;
} XL6ImapBodyParamCursor;

typedef struct XL6ImapBodyParam {
    XL6ImapDataView Name;
    XL6ImapDataView Value;
} XL6ImapBodyParam;

/* Offsets refer to the full input, including for items inside a subrange.
 * Position remains relative to the native cursor's Text. */
static inline bool xl6ImapBorrow(xstrview* out, XL6ImapRange part, const char* data, size_t size)
{
    if (!part.Present) {
        *out = (xstrview){NULL, 0};
        return !part.Offset && !part.Size;
    }
    if (!data || part.Offset > size || part.Size > size - part.Offset) return false;
    *out = (xstrview){data + part.Offset, part.Size};
    return true;
}

static inline bool xl6ImapBorrowCursor(ximapdatacursor* out, const XL6ImapDataCursor* state,
                                        const char* data, size_t size)
{
    out->Position = state->Position;
    out->Done = state->Done;
    return xl6ImapBorrow(&out->Text, state->Text, data, size);
}

static inline XL6ImapDataCursor xl6ImapCursorValue(const char* data, const ximapdatacursor* v)
{
    return (XL6ImapDataCursor){xl6ImapRange(data, v->Text), v->Position, v->Done};
}

static inline XL6ImapDataView xl6ImapDataValue(const char* data, const ximapdataview* v)
{
    return (XL6ImapDataView){xl6ImapRange(data, v->Source), xl6ImapRange(data, v->Value),
        v->Kind, v->Number, v->LiteralSize, v->LiteralNonSynchronizing, v->LiteralBinary};
}

static inline void xl6ImapBodyValue(const char* data, const ximapbodyview* v, XL6ImapBodyView* out)
{
    out->Source = xl6ImapRange(data, v->Source);
    out->Children = xl6ImapRange(data, v->Children);
    out->Extensions = xl6ImapRange(data, v->Extensions);
    out->Type = xl6ImapDataValue(data, &v->Type);
    out->Subtype = xl6ImapDataValue(data, &v->Subtype);
    out->Parameters = xl6ImapDataValue(data, &v->Parameters);
    out->Id = xl6ImapDataValue(data, &v->Id);
    out->Description = xl6ImapDataValue(data, &v->Description);
    out->Encoding = xl6ImapDataValue(data, &v->Encoding);
    out->Envelope = xl6ImapDataValue(data, &v->Envelope);
    out->Body = xl6ImapDataValue(data, &v->Body);
    out->Md5 = xl6ImapDataValue(data, &v->Md5);
    out->Disposition = xl6ImapDataValue(data, &v->Disposition);
    out->Language = xl6ImapDataValue(data, &v->Language);
    out->Location = xl6ImapDataValue(data, &v->Location);
    out->Octets = v->Octets;
    out->Lines = v->Lines;
    out->ChildCount = v->ChildCount;
    out->Kind = v->Kind;
}

static inline int xl6ImapDataCursorInit(const char* data, size_t size, XL6ImapDataCursor* out)
{
    ximapdatacursor v;
    if (!xrtImapDataCursorInit(&v, (xstrview){data, size})) return 0;
    *out = xl6ImapCursorValue(data, &v);
    return 1;
}

static inline int xl6ImapDataNext(const XL6ImapDataCursor* state, const char* data, size_t size,
    int* status, XL6ImapDataCursor* after, XL6ImapDataView* out)
{
    ximapdatacursor cursor;
    ximapdataview item;
    bool valid = xl6ImapBorrowCursor(&cursor, state, data, size);
    *status = xrtImapDataNext(valid ? &cursor : NULL, &item);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    *after = xl6ImapCursorValue(data, &cursor);
    *out = *status == XMAIL_NEXT_END ? (XL6ImapDataView){0}
        : xl6ImapDataValue(data, &item);
    return 0;
}

static inline int xl6ImapListParse(const char* data, size_t size, XL6ImapListView* out)
{
    ximaplistview v;
    if (!xrtImapListParse((xstrview){data, size}, &v)) return 0;
    *out = (XL6ImapListView){xl6ImapRange(data, v.Source), xl6ImapRange(data, v.Attributes),
        xl6ImapRange(data, v.Extensions), xl6ImapDataValue(data, &v.Delimiter),
        xl6ImapDataValue(data, &v.Mailbox)};
    return 1;
}

static inline int xl6ImapFlagCursorInit(const char* data, size_t size, XL6ImapFlagCursor* out)
{
    ximapflagcursor v;
    if (!xrtImapFlagCursorInit(&v, (xstrview){data, size})) return 0;
    *out = (XL6ImapFlagCursor){xl6ImapCursorValue(data, &v.Data)};
    return 1;
}

static inline int xl6ImapFlagNext(const XL6ImapFlagCursor* state, const char* data, size_t size,
    int* status, XL6ImapFlagCursor* after, XL6ImapRange* out)
{
    ximapflagcursor cursor;
    xstrview item;
    bool valid = xl6ImapBorrowCursor(&cursor.Data, &state->Data, data, size);
    *status = xrtImapFlagNext(valid ? &cursor : NULL, &item);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    *after = (XL6ImapFlagCursor){xl6ImapCursorValue(data, &cursor.Data)};
    *out = *status == XMAIL_NEXT_END ? (XL6ImapRange){0}
        : xl6ImapRange(data, item);
    return 0;
}

static inline int xl6ImapStatusParse(const char* data, size_t size, XL6ImapMailboxStatusView* out)
{
    ximapmailboxstatusview v;
    if (!xrtImapStatusParse((xstrview){data, size}, &v)) return 0;
    *out = (XL6ImapMailboxStatusView){xl6ImapRange(data, v.Source), xl6ImapDataValue(data, &v.Mailbox),
        xl6ImapRange(data, v.Items)};
    return 1;
}

static inline int xl6ImapStatusCursorInit(const XL6ImapMailboxStatusView* state, const char* data, size_t size,
    XL6ImapStatusCursor* out)
{
    ximapstatuscursor v;
    ximapmailboxstatusview input = {0};
    bool valid = xl6ImapBorrow(&input.Items, state->Items, data, size);
    if (!xrtImapStatusCursorInit(&v, valid ? &input : NULL)) return 0;
    *out = (XL6ImapStatusCursor){xl6ImapCursorValue(data, &v.Data)};
    return 1;
}

static inline int xl6ImapStatusNext(const XL6ImapStatusCursor* state, const char* data, size_t size,
    int* status, XL6ImapStatusCursor* after, XL6ImapStatusItem* out)
{
    ximapstatuscursor cursor;
    ximapstatusitem item;
    bool valid = xl6ImapBorrowCursor(&cursor.Data, &state->Data, data, size);
    *status = xrtImapStatusNext(valid ? &cursor : NULL, &item);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    *after = (XL6ImapStatusCursor){xl6ImapCursorValue(data, &cursor.Data)};
    *out = *status == XMAIL_NEXT_END ? (XL6ImapStatusItem){0}
        : (XL6ImapStatusItem){xl6ImapRange(data, item.Name), xl6ImapDataValue(data, &item.Value)};
    return 0;
}

static inline int xl6ImapSearchCursorInit(const char* data, size_t size, XL6ImapSearchCursor* out)
{
    ximapsearchcursor v;
    if (!xrtImapSearchCursorInit(&v, (xstrview){data, size})) return 0;
    *out = (XL6ImapSearchCursor){xl6ImapCursorValue(data, &v.Data)};
    return 1;
}

static inline int xl6ImapSearchNext(const XL6ImapSearchCursor* state, const char* data, size_t size,
    int* status, XL6ImapSearchCursor* after, XL6ImapSearchItem* out)
{
    ximapsearchcursor cursor;
    ximapsearchitem item;
    bool valid = xl6ImapBorrowCursor(&cursor.Data, &state->Data, data, size);
    *status = xrtImapSearchNext(valid ? &cursor : NULL, &item);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    *after = (XL6ImapSearchCursor){xl6ImapCursorValue(data, &cursor.Data)};
    *out = *status == XMAIL_NEXT_END ? (XL6ImapSearchItem){0}
        : (XL6ImapSearchItem){item.Number, item.Kind};
    return 0;
}

static inline int xl6ImapESearchParse(const char* data, size_t size, XL6ImapESearchView* out)
{
    ximapesearchview v;
    if (!xrtImapESearchParse((xstrview){data, size}, &v)) return 0;
    *out = (XL6ImapESearchView){xl6ImapRange(data, v.Source), xl6ImapRange(data, v.Correlator),
        xl6ImapRange(data, v.Items), v.Uid};
    return 1;
}

static inline int xl6ImapESearchCursorInit(const XL6ImapESearchView* state, const char* data, size_t size,
    XL6ImapESearchCursor* out)
{
    ximapesearchcursor v;
    ximapesearchview input = {0};
    bool valid = xl6ImapBorrow(&input.Items, state->Items, data, size);
    if (!xrtImapESearchCursorInit(&v, valid ? &input : NULL)) return 0;
    *out = (XL6ImapESearchCursor){xl6ImapCursorValue(data, &v.Data)};
    return 1;
}

static inline int xl6ImapESearchNext(const XL6ImapESearchCursor* state, const char* data, size_t size,
    int* status, XL6ImapESearchCursor* after, XL6ImapESearchItem* out)
{
    ximapesearchcursor cursor;
    ximapesearchitem item;
    bool valid = xl6ImapBorrowCursor(&cursor.Data, &state->Data, data, size);
    *status = xrtImapESearchNext(valid ? &cursor : NULL, &item);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    *after = (XL6ImapESearchCursor){xl6ImapCursorValue(data, &cursor.Data)};
    *out = *status == XMAIL_NEXT_END ? (XL6ImapESearchItem){0}
        : (XL6ImapESearchItem){xl6ImapRange(data, item.Name), xl6ImapDataValue(data, &item.Value)};
    return 0;
}

static inline int xl6ImapFetchParse(const char* data, size_t size, XL6ImapFetchView* out)
{
    ximapfetchview v;
    if (!xrtImapFetchParse((xstrview){data, size}, &v)) return 0;
    *out = (XL6ImapFetchView){xl6ImapRange(data, v.Source), xl6ImapRange(data, v.Items), v.Sequence};
    return 1;
}

static inline int xl6ImapFetchCursorInit(const XL6ImapFetchView* state, const char* data, size_t size,
    XL6ImapFetchCursor* out)
{
    ximapfetchcursor v;
    ximapfetchview input = {0};
    bool valid = xl6ImapBorrow(&input.Items, state->Items, data, size);
    if (!xrtImapFetchCursorInit(&v, valid ? &input : NULL)) return 0;
    *out = (XL6ImapFetchCursor){xl6ImapRange(data, v.Text), v.Position, v.NeedMore, v.Done};
    return 1;
}

static inline int xl6ImapFetchCursorContinue(const XL6ImapFetchCursor* state, const char* data, size_t size,
    XL6ImapFetchCursor* out)
{
    ximapfetchcursor v;
    v.Position = state->Position;
    v.Done = state->Done;
    v.NeedMore = state->NeedMore;
    v.Text = (xstrview){0}; /* Continue replaces the previous fragment. */
    if (!xrtImapFetchCursorContinue(&v, (xstrview){data, size})) return 0;
    *out = (XL6ImapFetchCursor){xl6ImapRange(data, v.Text), v.Position, v.NeedMore, v.Done};
    return 1;
}

static inline int xl6ImapFetchNext(const XL6ImapFetchCursor* state, const char* data, size_t size,
    int* status, XL6ImapFetchCursor* after, XL6ImapFetchItem* out)
{
    ximapfetchcursor cursor;
    ximapfetchitem item;
    cursor.Position = state->Position;
    cursor.Done = state->Done;
    cursor.NeedMore = state->NeedMore;
    bool valid = xl6ImapBorrow(&cursor.Text, state->Text, data, size);
    *status = xrtImapFetchNext(valid ? &cursor : NULL, &item);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    *after = (XL6ImapFetchCursor){xl6ImapRange(data, cursor.Text), cursor.Position,
        cursor.NeedMore, cursor.Done};
    *out = *status == XMAIL_NEXT_END ? (XL6ImapFetchItem){0}
        : (XL6ImapFetchItem){xl6ImapRange(data, item.Attribute), xl6ImapDataValue(data, &item.Value)};
    return 0;
}

static inline int xl6ImapBodyParse(const char* data, size_t size, XL6ImapBodyView* out)
{
    ximapbodyview v;
    if (!xrtImapBodyParse((xstrview){data, size}, &v)) return 0;
    xl6ImapBodyValue(data, &v, out);
    return 1;
}

static inline int xl6ImapBodyChildCursorInit(const XL6ImapBodyView* state, const char* data, size_t size,
    XL6ImapBodyCursor* out)
{
    ximapbodycursor v;
    ximapbodyview input = {0};
    input.Kind = (ximapbodykind)state->Kind;
    input.ChildCount = state->ChildCount;
    bool valid = xl6ImapBorrow(&input.Children, state->Children, data, size);
    if (!xrtImapBodyChildCursorInit(&v, valid ? &input : NULL)) return 0;
    *out = (XL6ImapBodyCursor){xl6ImapCursorValue(data, &v.Data), v.Remaining};
    return 1;
}

static inline int xl6ImapBodyChildNext(const XL6ImapBodyCursor* state, const char* data, size_t size,
    int* status, XL6ImapBodyCursor* after, XL6ImapBodyView* out)
{
    ximapbodycursor cursor;
    ximapbodyview item;
    cursor.Remaining = state->Remaining;
    bool valid = xl6ImapBorrowCursor(&cursor.Data, &state->Data, data, size);
    *status = xrtImapBodyChildNext(valid ? &cursor : NULL, &item);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    *after = (XL6ImapBodyCursor){xl6ImapCursorValue(data, &cursor.Data), cursor.Remaining};
    if (*status == XMAIL_NEXT_END) *out = (XL6ImapBodyView){0};
    else xl6ImapBodyValue(data, &item, out);
    return 0;
}

static inline int xl6ImapBodyParamCursorInit(const XL6ImapDataView* state, const char* data, size_t size,
    XL6ImapBodyParamCursor* out)
{
    ximapbodyparamcursor v;
    ximapdataview input = {0};
    input.Kind = (ximapdatakind)state->Kind;
    bool valid = xl6ImapBorrow(&input.Value, state->Value, data, size);
    if (!xrtImapBodyParamCursorInit(&v, valid ? &input : NULL)) return 0;
    *out = (XL6ImapBodyParamCursor){xl6ImapCursorValue(data, &v.Data)};
    return 1;
}

static inline int xl6ImapBodyParamNext(const XL6ImapBodyParamCursor* state, const char* data, size_t size,
    int* status, XL6ImapBodyParamCursor* after, XL6ImapBodyParam* out)
{
    ximapbodyparamcursor cursor;
    ximapbodyparam item;
    bool valid = xl6ImapBorrowCursor(&cursor.Data, &state->Data, data, size);
    *status = xrtImapBodyParamNext(valid ? &cursor : NULL, &item);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    *after = (XL6ImapBodyParamCursor){xl6ImapCursorValue(data, &cursor.Data)};
    *out = *status == XMAIL_NEXT_END ? (XL6ImapBodyParam){0}
        : (XL6ImapBodyParam){xl6ImapDataValue(data, &item.Name), xl6ImapDataValue(data, &item.Value)};
    return 0;
}

static inline int xl6ImapCommandWrite(xstrview tag, xstrview verb, const char* arguments, size_t size,
    size_t maxLine, void* output, size_t capacity, XL6MailWriteReport* report, size_t* length)
{
    *length = SIZE_MAX;
    int ok = xrtImapCommandWrite(tag, verb, (xstrview){arguments, size}, maxLine, output, capacity, length);
    return xl6MailRecordWrite(report, ok, *length);
}

static inline int xl6ImapQuoteWrite(const char* data, size_t size, void* output, size_t capacity, XL6MailWriteReport* report, size_t* length)
{
    *length = SIZE_MAX;
    int ok = xrtImapQuoteWrite((xstrview){data, size}, output, capacity, length);
    return xl6MailRecordWrite(report, ok, *length);
}

/* A DataView carries offsets only. Revalidate both slices against the
 * supplied input before letting the native decoder inspect their bytes. */
static inline int xl6ImapStringWrite(const XL6ImapDataView* value, const char* data, size_t size,
    void* output, size_t capacity, XL6MailWriteReport* report, size_t* length)
{
    ximapdataview item = {0};
    bool valid = xl6ImapBorrow(&item.Source, value->Source, data, size)
        && xl6ImapBorrow(&item.Value, value->Value, data, size);
    item.Kind = value->Kind;
    item.Number = value->Number;
    item.LiteralSize = value->LiteralSize;
    item.LiteralNonSynchronizing = value->LiteralNonSynchronizing;
    item.LiteralBinary = value->LiteralBinary;
    *length = SIZE_MAX;
    int ok = xrtImapStringWrite(valid ? &item : NULL, output, capacity, length);
    return xl6MailRecordWrite(report, ok, *length);
}

#endif
