#ifndef XLANG_XMAIL_FIELDS_H
#define XLANG_XMAIL_FIELDS_H

#include "xlang_xmail.h"

/* @c_status uses a C int result. Preserve XRT's bool ABI at its call site. */
static inline int xl6MailAddressParts(xstrview address, uint32 flags, xstrview* local, xstrview* domain)
{
    return xrtMailAddressValid(address, flags, local, domain);
}

static inline int xl6MailDateParse(xstrview text, uint32 flags, int64* time, int* offset)
{
    return xrtMailDateParse(text, flags, time, offset);
}

/* XRT also uses xstrview for byte-oriented SMTP and message buffers. */
static inline xstrview xl6MailAsText(xbytesview view)
{
    return (xstrview){(const char*)view.Data, view.Size};
}

static inline xbytesview xl6MailAsBytes(xstrview view)
{
    return (xbytesview){(const unsigned char*)view.Data, view.Size};
}

static inline int xl6MailWordEncode(xstrview text, uint32 encoding, char** output, size_t* length)
{
    *output = xrtMailWordEncode(text, (xmailwordencoding)encoding, length);
    return *output ? 0 : -1;
}

static inline int xl6MailWordDecode(xstrview text, uint32 flags, char** output, size_t* length)
{
    *output = xrtMailWordDecode(text, flags, length);
    return *output ? 0 : -1;
}

static inline int xl6MailAddress(xstrview name, xstrview address, uint32 encoding, uint32 flags,
    char** output, size_t* length)
{
    *output = xrtMailAddress(name, address, (xmailwordencoding)encoding, flags, length);
    return *output ? 0 : -1;
}

static inline int xl6MailAddressList(const xmailaddress* list, size_t count, uint32 encoding, uint32 flags,
    char** output, size_t* length)
{
    *output = xrtMailAddressList(list, count, (xmailwordencoding)encoding, flags, length);
    return *output ? 0 : -1;
}

static inline int xl6MailDate(int64 time, int offset, char** output, size_t* length)
{
    *output = xrtMailDate(time, offset, length);
    return *output ? 0 : -1;
}

static inline int xl6MailMessageId(xstrview right, char** output, size_t* length)
{
    *output = xrtMailMessageId(right, length);
    return *output ? 0 : -1;
}

static inline int xl6MailBoundary(char** output, size_t* length)
{
    *output = xrtMailBoundary(length);
    return *output ? 0 : -1;
}

static inline int xl6MailParam(xstrview name, xstrview value, uint32 encoding, char** output, size_t* length)
{
    *output = xrtMailParam(name, value, (xmailparamencoding)encoding, length);
    return *output ? 0 : -1;
}

static inline int xl6MailDot(xbytesview data, bool terminate, unsigned char** output, size_t* length)
{
    *output = xrtMailDot(xl6MailAsText(data), terminate, length);
    return *output ? 0 : -1;
}

static inline int xl6MailDotDecode(xbytesview data, bool requireTerminator, unsigned char** output, size_t* length)
{
    *output = xrtMailDotDecode(xl6MailAsText(data), requireTerminator, length);
    return *output ? 0 : -1;
}

/* Publish borrowed slices only for an item. A normal end has no slices. */
static inline int xl6MailWordParse(xstrview text, int* status, xstrview* source, xstrview* charset,
    xstrview* language, xstrview* encoded, uint32* encoding)
{
    xmailwordview word = {0};
    *status = xrtMailWordParse(text, &word);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    *source = word.Source;
    *charset = word.Charset;
    *language = word.Language;
    *encoded = word.Encoded;
    *encoding = word.Encoding;
    return 0;
}

static inline int xl6MailMessageIdParse(xstrview text, uint32 flags, xstrview* source,
    xstrview* left, xstrview* right)
{
    xmailmessageidview id;
    if (!xrtMailMessageIdParse(text, flags, &id)) return false;
    *source = id.Source;
    *left = id.Left;
    *right = id.Right;
    return true;
}

static inline int xl6MailMediaTypeParse(xstrview text, xstrview* source, xstrview* type,
    xstrview* subtype, xstrview* parameters)
{
    xmailmediatypeview media;
    if (!xrtMailMediaTypeParse(text, &media)) return false;
    *source = media.Source;
    *type = media.Type;
    *subtype = media.Subtype;
    *parameters = media.Parameters;
    return true;
}

static inline int xl6MailDispositionParse(xstrview text, xstrview* source, xstrview* type, xstrview* parameters)
{
    xmaildispositionview disposition;
    if (!xrtMailDispositionParse(text, &disposition)) return false;
    *source = disposition.Source;
    *type = disposition.Type;
    *parameters = disposition.Parameters;
    return true;
}

static inline int xl6MailLineRead(xbytesview data, size_t maxLine, int* status, xbytesview* line, size_t* consumed)
{
    xstrview view = {0};
    *consumed = 0;
    *status = xrtMailLineRead(xl6MailAsText(data), maxLine, &view, consumed);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    *line = xl6MailAsBytes(view);
    return 0;
}

static inline int xl6MailDotLine(xbytesview line, int* status, xbytesview* data)
{
    xstrview view = {0};
    *status = xrtMailDotLine(xl6MailAsText(line), &view);
    if (*status == XMAIL_NEXT_ERROR) return -1;
    *data = xl6MailAsBytes(view);
    return 0;
}

#endif
