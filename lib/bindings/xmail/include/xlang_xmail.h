#ifndef XLANG_XMAIL_H
#define XLANG_XMAIL_H

#include <xrt.h>
#define XMAIL_MODULE_MAIL_COMPOSE
#define XMAIL_MODULE_MAIL_TREE
#define XMAIL_MODULE_MAIL_WIRE
#include "../vendor/xmail.h"

/* XRT returns an allocation plus a length. Present the two outputs to the
 * compiler's xrt ownership contract without a second scan or payload copy. */
static inline int xl6MailCrlf(xstrview text, char** output, size_t* length)
{
    *output = xrtMailCrlf(text, length);
    return *output ? 0 : -1;
}

static inline int xl6MailCharsetToUtf8(xstrview charset, xbytesview source, char** output, size_t* length)
{
    *output = xrtMailCharsetToUtf8(charset, source, length);
    return *output ? 0 : -1;
}

static inline int xl6MailBase64(const void* data, size_t size, size_t lineSize, char** output, size_t* length)
{
    *output = xrtMailBase64(data, size, lineSize, length);
    return *output ? 0 : -1;
}

static inline int xl6MailBase64Decode(xstrview text, unsigned char** output, size_t* length)
{
    *output = xrtMailBase64Decode(text, length);
    return *output ? 0 : -1;
}

static inline int xl6MailQp(const void* data, size_t size, size_t lineSize, uint32 flags, char** output, size_t* length)
{
    *output = xrtMailQp(data, size, lineSize, flags, length);
    return *output ? 0 : -1;
}

static inline int xl6MailQpDecode(xstrview text, uint32 flags, unsigned char** output, size_t* length)
{
    *output = xrtMailQpDecode(text, flags, length);
    return *output ? 0 : -1;
}

static inline int xl6MailHeaderUnfold(xstrview value, char** output, size_t* length)
{
    *output = xrtMailHeaderUnfold(value, length);
    return *output ? 0 : -1;
}

static inline int xl6MailHeader(xstrview name, xstrview value, size_t lineSize, char** output, size_t* length)
{
    *output = xrtMailHeader(name, value, lineSize, length);
    return *output ? 0 : -1;
}

static inline int xl6MailCrlfWrite(xstrview text, void* output, size_t capacity, size_t* length)
{
    return xrtMailCrlfWrite(text, output, capacity, length);
}

static inline int xl6MailCharsetToUtf8Write(xstrview charset, xbytesview source, void* output, size_t capacity, size_t* length)
{
    return xrtMailCharsetToUtf8Write(charset, source, output, capacity, length);
}

static inline int xl6MailBase64Write(const void* data, size_t size, size_t lineSize, void* output, size_t capacity, size_t* length)
{
    return xrtMailBase64Write(data, size, lineSize, output, capacity, length);
}

static inline int xl6MailBase64DecodeWrite(xstrview text, void* output, size_t capacity, size_t* length)
{
    return xrtMailBase64DecodeWrite(text, output, capacity, length);
}

static inline int xl6MailQpWrite(const void* data, size_t size, size_t lineSize, uint32 flags,
    void* output, size_t capacity, size_t* length)
{
    return xrtMailQpWrite(data, size, lineSize, flags, output, capacity, length);
}

static inline int xl6MailQpDecodeWrite(xstrview text, uint32 flags, void* output, size_t capacity, size_t* length)
{
    return xrtMailQpDecodeWrite(text, flags, output, capacity, length);
}

static inline int xl6MailHeaderUnfoldWrite(xstrview value, void* output, size_t capacity, size_t* length)
{
    return xrtMailHeaderUnfoldWrite(value, output, capacity, length);
}

static inline int xl6MailHeaderWrite(xstrview name, xstrview value, size_t lineSize, void* output, size_t capacity, size_t* length)
{
    return xrtMailHeaderWrite(name, value, lineSize, output, capacity, length);
}

#endif
