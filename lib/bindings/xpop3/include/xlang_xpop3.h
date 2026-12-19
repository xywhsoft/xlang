#ifndef XLANG_XPOP3_H
#define XLANG_XPOP3_H

#include "xlang_xmail.h"

#define XPOP3_MODULE_POP3
#include "../vendor/xpop3.h"

/* The ranges refer to the caller's input, never a retained C pointer. */
typedef struct XL6Pop3Range {
    size_t Offset, Size;
} XL6Pop3Range;

typedef struct XL6Pop3Reply {
    XL6Pop3Range Source, Text;
    bool Ok;
} XL6Pop3Reply;

typedef struct XL6Pop3Uidl {
    uint64 Message;
    XL6Pop3Range Id;
} XL6Pop3Uidl;

typedef struct XL6Pop3Capability {
    XL6Pop3Range Source, Name, Parameters;
} XL6Pop3Capability;

static inline int xl6Pop3ReplyParse(const char* data, size_t size, XL6Pop3Reply* out)
{
    xpop3replyview v;
    if (!xrtPop3ReplyParse((xstrview){data, size}, &v)) return 0;
    *out = (XL6Pop3Reply){{0, v.Source.Size}, {(size_t)(v.Text.Data - data), v.Text.Size}, v.Ok};
    return 1;
}

static inline int xl6Pop3StatParse(const char* data, size_t size, xpop3stat* out)
{
    return xrtPop3StatParse((xstrview){data, size}, out);
}

static inline int xl6Pop3ListParse(const char* data, size_t size, xpop3listview* out)
{
    return xrtPop3ListParse((xstrview){data, size}, out);
}

static inline int xl6Pop3UidlParse(const char* data, size_t size, XL6Pop3Uidl* out)
{
    xpop3uidlview v;
    if (!xrtPop3UidlParse((xstrview){data, size}, &v)) return 0;
    *out = (XL6Pop3Uidl){v.Message, {(size_t)(v.Id.Data - data), v.Id.Size}};
    return 1;
}

static inline int xl6Pop3CapabilityParse(const char* data, size_t size, XL6Pop3Capability* out)
{
    xpop3capabilityview v;
    if (!xrtPop3CapabilityParse((xstrview){data, size}, &v)) return 0;
    *out = (XL6Pop3Capability){{0, v.Source.Size}, {0, v.Name.Size},
        {(size_t)(v.Parameters.Data - data), v.Parameters.Size}};
    return 1;
}

static inline int xl6Pop3Command(xstrview verb, const char* arguments, size_t size,
                                 char** output, size_t* length)
{
    *output = xrtPop3Command(verb, (xstrview){arguments, size}, length);
    return *output ? 0 : -1;
}

static inline int xl6Pop3CommandWrite(xstrview verb, const char* arguments, size_t size,
    void* output, size_t capacity, XL6MailWriteReport* report, size_t* length)
{
    *length = SIZE_MAX;
    int ok = xrtPop3CommandWrite(verb, (xstrview){arguments, size}, output, capacity, length);
    return xl6MailRecordWrite(report, ok, *length);
}

#endif
