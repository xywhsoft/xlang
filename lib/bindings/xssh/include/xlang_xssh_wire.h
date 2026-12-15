#ifndef XLANG_XSSH_WIRE_H
#define XLANG_XSSH_WIRE_H

#include "xlang_xssh.h"

/* Express an upstream borrow as a range in the original input, never as a
 * pointer into storage that may move once the language call returns. */
typedef struct XL6SshRange {
    size_t Offset, Size;
} XL6SshRange;

static inline void xl6SshReaderInit(const void* data, size_t length, bool* ok, size_t* position)
{
    xsshreader r = {0};
    *ok = xrtSshReaderInit(&r, (xbytesview){data, length});
    *position = r.Position;
}

static inline void xl6SshWriterInit(void* data, size_t capacity, bool* ok, size_t* size)
{
    xsshwriter w = {0};
    *ok = xrtSshWriterInit(&w, data, capacity);
    *size = w.Size;
}

static inline size_t xl6SshReaderRemaining(const void* data, size_t length, size_t position)
{
    const xsshreader r = {{data, length}, position};
    return xrtSshReaderRemaining(&r);
}

static inline size_t xl6SshWriterRemaining(void* data, size_t capacity, size_t size)
{
    const xsshwriter w = {data, capacity, size};
    return xrtSshWriterRemaining(&w);
}

static inline int xl6SshWriterReserve(void* data, size_t capacity, size_t count, size_t size)
{
    const xsshwriter w = {data, capacity, size};
    return xrtSshWriterReserve(&w, count);
}

static inline int xl6SshWriterReserveInputs(void* data, size_t capacity, size_t count,
                                            const xbytesview* inputs, size_t inputCount, size_t size)
{
    const xsshwriter w = {data, capacity, size};
    return xrtSshWriterReserveInputs(&w, count, inputs, inputCount);
}

static inline int xl6SshNameListFirstMatch(xstrview preferred, xstrview available, XL6SshRange* result)
{
    xstrview match;
    int code = xrtSshNameListFirstMatch(preferred, available, &match);
    *result = code == XSSH_OK ? (XL6SshRange){(size_t)(match.Data - preferred.Data), match.Size}
                             : (XL6SshRange){0};
    return code;
}

static inline int xl6SshBannerRead(const void* data, size_t length, XL6SshRange* result, size_t* consumed)
{
    xstrview banner;
    xstrview input = {data, length};
    *consumed = 0;
    int code = xrtSshBannerRead(input, &banner, consumed);
    *result = code == XSSH_OK ? (XL6SshRange){(size_t)(banner.Data - input.Data), banner.Size}
                             : (XL6SshRange){0};
    return code;
}

static inline int xl6SshReadByte(const void* data, size_t length, size_t position,
                                  uint8* value, size_t* next)
{
    xsshreader r = {{data, length}, position};
    *value = 0;
    int code = xrtSshReadByte(&r, value);
    *next = r.Position;
    return code;
}

static inline int xl6SshReadBool(const void* data, size_t length, size_t position,
                                  bool* value, size_t* next)
{
    xsshreader r = {{data, length}, position};
    *value = 0;
    int code = xrtSshReadBool(&r, value);
    *next = r.Position;
    return code;
}

static inline int xl6SshReadU32(const void* data, size_t length, size_t position,
                                  uint32* value, size_t* next)
{
    xsshreader r = {{data, length}, position};
    *value = 0;
    int code = xrtSshReadU32(&r, value);
    *next = r.Position;
    return code;
}

static inline int xl6SshReadU64(const void* data, size_t length, size_t position,
                                  uint64* value, size_t* next)
{
    xsshreader r = {{data, length}, position};
    *value = 0;
    int code = xrtSshReadU64(&r, value);
    *next = r.Position;
    return code;
}

static inline int xl6SshReadString(const void* data, size_t length, size_t position,
                                  XL6SshRange* value, size_t* next)
{
    xsshreader r = {{data, length}, position};
    xbytesview view;
    int code = xrtSshReadString(&r, &view);
    *next = r.Position;
    *value = code == XSSH_OK ? (XL6SshRange){r.Position - view.Size, view.Size}
                             : (XL6SshRange){0};
    return code;
}

static inline int xl6SshReadBytes(const void* data, size_t length, size_t count, size_t position,
                                  XL6SshRange* value, size_t* next)
{
    xsshreader r = {{data, length}, position};
    xbytesview view;
    int code = xrtSshReadBytes(&r, count, &view);
    *next = r.Position;
    *value = code == XSSH_OK ? (XL6SshRange){r.Position - view.Size, view.Size}
                             : (XL6SshRange){0};
    return code;
}

static inline int xl6SshReadMpint(const void* data, size_t length, size_t position,
                                  XL6SshRange* value, size_t* next)
{
    xsshreader r = {{data, length}, position};
    xbytesview view;
    int code = xrtSshReadMpint(&r, &view);
    *next = r.Position;
    *value = code == XSSH_OK ? (XL6SshRange){r.Position - view.Size, view.Size}
                             : (XL6SshRange){0};
    return code;
}

static inline int xl6SshReadSignedMpint(const void* data, size_t length, size_t position,
                                  XL6SshRange* value, bool* negative, size_t* next)
{
    xsshreader r = {{data, length}, position};
    xbytesview view;
    *negative = false;
    int code = xrtSshReadSignedMpint(&r, &view, negative);
    *next = r.Position;
    *value = code == XSSH_OK ? (XL6SshRange){r.Position - view.Size, view.Size}
                             : (XL6SshRange){0};
    return code;
}

static inline int xl6SshWriteByte(void* data, size_t capacity, uint8 value,
                                   size_t size, size_t* next)
{
    xsshwriter w = {data, capacity, size};
    int code = xrtSshWriteByte(&w, value);
    *next = w.Size;
    return code;
}

static inline int xl6SshWriteBool(void* data, size_t capacity, bool value,
                                   size_t size, size_t* next)
{
    xsshwriter w = {data, capacity, size};
    int code = xrtSshWriteBool(&w, value);
    *next = w.Size;
    return code;
}

static inline int xl6SshWriteU32(void* data, size_t capacity, uint32 value,
                                   size_t size, size_t* next)
{
    xsshwriter w = {data, capacity, size};
    int code = xrtSshWriteU32(&w, value);
    *next = w.Size;
    return code;
}

static inline int xl6SshWriteU64(void* data, size_t capacity, uint64 value,
                                   size_t size, size_t* next)
{
    xsshwriter w = {data, capacity, size};
    int code = xrtSshWriteU64(&w, value);
    *next = w.Size;
    return code;
}

static inline int xl6SshWriteString(void* data, size_t capacity, xbytesview value,
                                   size_t size, size_t* next)
{
    xsshwriter w = {data, capacity, size};
    int code = xrtSshWriteString(&w, value);
    *next = w.Size;
    return code;
}

static inline int xl6SshWriteBytes(void* data, size_t capacity, xbytesview value,
                                   size_t size, size_t* next)
{
    xsshwriter w = {data, capacity, size};
    int code = xrtSshWriteBytes(&w, value);
    *next = w.Size;
    return code;
}

static inline int xl6SshWriteMpint(void* data, size_t capacity, xbytesview value,
                                   size_t size, size_t* next)
{
    xsshwriter w = {data, capacity, size};
    int code = xrtSshWriteMpint(&w, value);
    *next = w.Size;
    return code;
}

static inline int xl6SshWriteSignedMpint(void* data, size_t capacity, xbytesview value,
                                   bool negative, size_t size, size_t* next)
{
    xsshwriter w = {data, capacity, size};
    int code = xrtSshWriteSignedMpint(&w, value, negative);
    *next = w.Size;
    return code;
}

static inline int xl6SshWriteNameList(void* data, size_t capacity, xstrview value,
                                   size_t size, size_t* next)
{
    xsshwriter w = {data, capacity, size};
    int code = xrtSshWriteNameList(&w, value);
    *next = w.Size;
    return code;
}

static inline int xl6SshBannerWrite(void* data, size_t capacity, xstrview value,
                                   size_t size, size_t* next)
{
    xsshwriter w = {data, capacity, size};
    int code = xrtSshBannerWrite(&w, value);
    *next = w.Size;
    return code;
}

#endif
