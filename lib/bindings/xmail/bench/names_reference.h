#ifndef XL6_XMAIL_NAMES_REFERENCE_H
#define XL6_XMAIL_NAMES_REFERENCE_H

#include "xlang_xmail_message.h"

static inline unsigned char xmailBenchFold(unsigned char c)
{
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

static inline bool xmailBenchField(xstrview name, xstrview expected)
{
    if (!name.Size || name.Size != expected.Size) return false;
    for (size_t i = 0; i < name.Size; ++i)
        if (xmailBenchFold(name.Data[i]) != xmailBenchFold(expected.Data[i])) return false;
    return true;
}

static inline bool xmailBenchNames(const XL6MailHeaderCursor* headers, const XL6MailParamCursor* params,
                                    xstrview field, xstrview key, int64 count)
{
    for (int64 i = 0; i < count; ++i)
        if (!xmailBenchField(headers->Current.Name, field) || !xmailBenchField(params->Current.Name, key))
            return false;
    return true;
}

#endif
