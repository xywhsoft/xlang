#ifndef XLANG_XSMTP_H
#define XLANG_XSMTP_H

#include "xlang_xmail.h"

#define XSMTP_MODULE_SMTP
#include "../vendor/xsmtp.h"

typedef struct XL6SmtpRange {
    size_t Offset, Size;
} XL6SmtpRange;

typedef struct XL6SmtpLine {
    XL6SmtpRange Source, Text;
    int Code;
    bool Continued;
} XL6SmtpLine;

typedef struct XL6SmtpCapability {
    XL6SmtpRange Source, Name, Parameters;
} XL6SmtpCapability;

static inline bool xl6SmtpPathValid(const char* data, size_t size, bool allowEmpty)
{
    return xrtSmtpPathValid((xstrview){data, size}, allowEmpty);
}

static inline XL6SmtpLine xl6SmtpLineValue(xsmtpreplyline line)
{
    return (XL6SmtpLine){{0, line.Source.Size}, {(size_t)(line.Text.Data - line.Source.Data), line.Text.Size},
                         line.Code, line.Continued};
}

static inline int xl6SmtpReplyLineParse(const char* data, size_t size, XL6SmtpLine* out)
{
    xsmtpreplyline line;
    if (!xrtSmtpReplyLineParse((xstrview){data, size}, &line)) return 0;
    *out = xl6SmtpLineValue(line);
    return 1;
}

static inline int xl6SmtpReplyParserInit(xsmtpreplyparser* out, size_t maxLines)
{
    return xrtSmtpReplyParserInit(out, maxLines);
}

/* The input is a value. Commit the next parser and line together. */
static inline int xl6SmtpReplyRead(const xsmtpreplyparser* input, const char* data, size_t size,
                                   xsmtpreplyparser* next, XL6SmtpLine* out)
{
    xsmtpreplyparser state = *input;
    xsmtpreplyline line;
    if (!xrtSmtpReplyRead(&state, (xstrview){data, size}, &line)) return 0;
    *next = state;
    *out = xl6SmtpLineValue(line);
    return 1;
}

static inline int xl6SmtpCapabilityParse(const char* data, size_t size, XL6SmtpCapability* out)
{
    xsmtpcapabilityview v;
    if (!xrtSmtpCapabilityParse((xstrview){data, size}, &v)) return 0;
    *out = (XL6SmtpCapability){{0, v.Source.Size}, {0, v.Name.Size},
        {(size_t)(v.Parameters.Data - data), v.Parameters.Size}};
    return 1;
}

/* Validate every range before doing pointer arithmetic on the new borrow. */
static inline bool xl6SmtpSpan(xstrview* out, const char* data, size_t size, XL6SmtpRange part)
{
    if (part.Offset > size || part.Size > size - part.Offset) return false;
    *out = (xstrview){data ? data + part.Offset : NULL, part.Size};
    return true;
}

static inline int xl6SmtpCapabilityAdd(const XL6SmtpCapability* value, const char* data, size_t size,
                                       uint64 capabilities, uint64 limit, uint64* after, uint64* sizeLimit)
{
    xsmtpcapabilityview v;
    bool valid = xl6SmtpSpan(&v.Source, data, size, value->Source) &&
                 xl6SmtpSpan(&v.Name, data, size, value->Name) &&
                 xl6SmtpSpan(&v.Parameters, data, size, value->Parameters);
    if (!xrtSmtpCapabilityAdd(valid ? &v : NULL, &capabilities, &limit)) return 0;
    *after = capabilities;
    *sizeLimit = limit;
    return 1;
}

static inline int xl6SmtpCommand(xstrview verb, const char* arguments, size_t size,
                                 char** output, size_t* length)
{
    *output = xrtSmtpCommand(verb, (xstrview){arguments, size}, length);
    return *output ? 0 : -1;
}

static inline int xl6SmtpCommandWrite(xstrview verb, const char* arguments, size_t size,
    void* output, size_t capacity, XL6MailWriteReport* report, size_t* length)
{
    *length = SIZE_MAX;
    int ok = xrtSmtpCommandWrite(verb, (xstrview){arguments, size}, output, capacity, length);
    return xl6MailRecordWrite(report, ok, *length);
}

#endif
