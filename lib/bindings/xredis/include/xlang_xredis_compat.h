#ifndef XLANG_XREDIS_COMPAT_H
#define XLANG_XREDIS_COMPAT_H

#include "xlang_xredis.h"

bool xl6RedisNativeArgs(xvalue* args);
xvalue* xl6RedisNewArgs(void);
bool xl6RedisAppendArg(xvalue* args, xvalue* item);
xvalue* xl6RedisEncode(xvalue* args);
void* xl6RedisEncodeBytes(xvalue* args);

xvalue* xl6RedisDecode(xstrview input);
xvalue* xl6RedisDecodeBytes(xbytesview input);
xvalue* xl6RedisDecodeBuffer(void* data, size_t size);
bool xl6RedisComplete(xstrview input);
bool xl6RedisCompleteBytes(xbytesview input);
bool xl6RedisCompleteBuffer(void* data, size_t size);

/* The command owns the incremental reader until the stream is in sync again. */
void* xl6RedisNewFrame(void);
bool xl6RedisFeedFrame(void* handle, void* data, size_t size);
xvalue* xl6RedisTakeFrame(void* handle);
void xl6RedisFreeFrame(void* handle);

#endif
