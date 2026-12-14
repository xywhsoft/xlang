#ifndef XL6_XMAIL_PARAM_REFERENCE_H
#define XL6_XMAIL_PARAM_REFERENCE_H

#include "reference.h"

static inline bool xmailBenchMissingParam(xbytesview source)
{
    xmailparaminfo info;
    size_t size;
    str value = xrtMailParamFind((xstrview){(const char*)source.Data, source.Size},
                               (xstrview){"missing", 7}, &size, &info);
    if (value) {
        xrtFree(value);
        return false;
    }
    return !xrtGetError();
}

static inline bool xmailBenchReadParam(xbytesview source)
{
    xmailparaminfo info;
    size_t size;
    str value = xrtMailParamFind((xstrview){(const char*)source.Data, source.Size},
                               (xstrview){"filename", 8}, &size, &info);
    if (!value) return false;
    bool ok = info.Sections == 2 && size == 10;
    xrtFree(value);
    return ok;
}

static inline bool xmailBenchSaveParam(xbytesview source)
{
    xmailparaminfo info;
    size_t size;
    bytes data = (bytes)xrtMailParamFind((xstrview){(const char*)source.Data, source.Size},
                                         (xstrview){"filename", 8}, &size, &info);
    if (!data) return false;
    xvalue* value = xrtValueBytesTake(&data, size);
    if (!value) {
        xrtFree(data);
        return false;
    }
    xvalue* charset = xrtValueBytes((xbytesview){(cbytes)info.Charset.Data, info.Charset.Size});
    xvalue* language = charset ? xrtValueBytes((xbytesview){(cbytes)info.Language.Data, info.Language.Size}) : NULL;
    xbytesview v, c, l;
    bool ok = language && xrtValueGetBytes(value, &v) && xrtValueGetBytes(charset, &c) &&
              xrtValueGetBytes(language, &l) && v.Size == 10 && c.Size == 5 && l.Size == 2;
    if (language) xrtValueRelease(language);
    if (charset) xrtValueRelease(charset);
    xrtValueRelease(value);
    return ok;
}

#endif
