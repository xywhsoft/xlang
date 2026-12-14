#ifndef XLANG_XREDIS_READER_H
#define XLANG_XREDIS_READER_H

#include "xlang_xredis_reply.h"

typedef int (*XL6RedisReadProc)(const xredisreadevent*, void*);
typedef struct XL6RedisReadOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6RedisReadOwner;

typedef struct XL6RedisReader {
    xredisreader* Native;
    XL6RedisReadProc Callback;
    void* User;
    XL6RedisReadOwner Owner;
    size_t Consumed;
    bool Active;
} XL6RedisReader;

extern const XL6_ForeignViewDescriptorV1 xl6RedisReaderPolicy;

int xl6RedisReaderCreate(const xredisreaderconfig* config, XL6RedisReadProc callback, void* user,
                         const XL6RedisReadOwner* owner, XL6RedisReader** result);
void xl6RedisReaderDestroy(XL6RedisReader* reader);
int xl6RedisReaderFeed(XL6RedisReader* reader, xbytesview input, size_t offset);

static inline int xl6RedisReaderConfigInit(xredisreaderconfig* config)
{
    return xredisReaderConfigInit(config);
}

static inline int xl6RedisReaderInfo(const XL6RedisReader* reader, xredisreaderinfo* info)
{
    return xredisReaderInfo(reader->Native, info);
}

static inline bool xl6RedisReaderReset(XL6RedisReader* reader)
{
    if (!xredisReaderReset(reader->Native)) return false;
    reader->Consumed = 0;
    return true;
}

static inline bool xl6RedisReaderFinish(XL6RedisReader* reader)
{
    return xredisReaderFinish(reader->Native);
}

static inline xbytesview xl6RedisEventData(const xredisreadevent* event)
{
    return event->Data;
}

#endif
