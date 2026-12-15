#ifndef XLANG_XIMAP_H
#define XLANG_XIMAP_H

#include "xlang_xmail.h"

#define XIMAP_MODULE_IMAP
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

#endif
