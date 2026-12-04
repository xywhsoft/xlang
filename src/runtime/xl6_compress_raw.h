#ifndef XL6_COMPRESS_RAW_H
#define XL6_COMPRESS_RAW_H
#include "xl6_buffer_view.h"
#include "xl6_text_raw.h"

static inline bool xl6CompressBufferInput(void* raw,int64_t size,xbytesview* input)
{
    xbuffer* buffer=xl6BufferChecked(raw);if (!buffer) return false;
    *input=(xbytesview){buffer->Data,buffer->Size};return xl6BufferSelect(input,size);
}

static inline bool xl6CompressLimit(int64_t limit,uint64* result)
{
    if (limit < -1) {xrtSetErrorKind(XERR_RANGE);return false;}
    *result=limit==-1?UINT64_MAX:(uint64)limit;return true;
}
static inline bool xl6DeflateConfig(xdeflateconfig* config,int64_t format,int64_t level,
    int64_t strategy,int64_t limit,int64_t window)
{
    if (format<0 || format>2 || level<0 || level>10 || strategy<0 || strategy>4 || window<8 || window>15) {
        xrtSetErrorKind(XERR_RANGE);return false;
    }
    xrtDeflateConfigInit(config);config->Format=(xdeflateformat)format;
    config->Level=(int32)level;config->Strategy=(xdeflatestrategy)strategy;config->WindowBits=(uint8)window;
    return xl6CompressLimit(limit,&config->OutputLimit) && xrtDeflateConfigValid(config);
}
static inline bool xl6InflateConfig(xinflateconfig* config,int64_t format,int64_t limit,int64_t header,int64_t window)
{
    if (format<0 || format>3 || header<0 || (uint64_t)header>UINT32_MAX || window<8 || window>15) {
        xrtSetErrorKind(XERR_RANGE);return false;
    }
    xrtInflateConfigInit(config);
    config->Format=format==2?XINFLATE_GZIP:format==3?XINFLATE_DEFLATE:(xinflateformat)format;
    config->WindowBits=(uint8)window;config->GzipHeaderLimit=(uint32)header;
    return xl6CompressLimit(limit,&config->OutputLimit) && xrtInflateConfigValid(config);
}
/* The whole-buffer XRT entry points return an xrtFree-compatible allocation.
 * Native C callers can box it, while private XLIR consumers move it as a span. */
static inline bytes xl6DeflateRaw(xbytesview input, int64_t format, int64_t level,
    int64_t strategy, int64_t limit, int64_t window, size_t* length)
{
    xdeflateconfig config;
    if (!xl6DeflateConfig(&config, format, level, strategy, limit, window)) return NULL;
    return xrtDeflateAll(input, &config, length);
}

static inline bytes xl6DeflateTextRaw(xstrview input, int64_t size, int64_t format, int64_t level,
    int64_t strategy, int64_t limit, int64_t window, size_t* length)
{
    if (!xl6TextSelectRaw(&input, size)) return NULL;
    return xl6DeflateRaw((xbytesview){(const uint8*)input.Data, input.Size}, format, level, strategy, limit, window, length);
}

static inline bytes xl6DeflateBytesRaw(xbytesview input, int64_t size, int64_t format, int64_t level,
    int64_t strategy, int64_t limit, int64_t window, size_t* length)
{
    if (!xl6BufferSelect(&input, size)) return NULL;
    return xl6DeflateRaw(input, format, level, strategy, limit, window, length);
}

static inline bytes xl6DeflateBufferRaw(void* buffer, int64_t size, int64_t format, int64_t level,
    int64_t strategy, int64_t limit, int64_t window, size_t* length)
{
    xbytesview input;
    if (!xl6CompressBufferInput(buffer, size, &input)) return NULL;
    return xl6DeflateRaw(input, format, level, strategy, limit, window, length);
}

static inline bytes xl6InflateRaw(xbytesview input, int64_t format, int64_t limit,
    int64_t header, int64_t window, size_t* length)
{
    xinflateconfig config;
    if (!xl6InflateConfig(&config, format, limit, header, window)) return NULL;
    return xrtInflateAll(input, &config, length);
}

static inline bytes xl6InflateBytesRaw(xbytesview input, int64_t size, int64_t format, int64_t limit,
    int64_t header, int64_t window, size_t* length)
{
    if (!xl6BufferSelect(&input, size)) return NULL;
    return xl6InflateRaw(input, format, limit, header, window, length);
}

static inline bytes xl6InflateBufferRaw(void* buffer, int64_t size, int64_t format, int64_t limit,
    int64_t header, int64_t window, size_t* length)
{
    xbytesview input;
    if (!xl6CompressBufferInput(buffer, size, &input)) return NULL;
    return xl6InflateRaw(input, format, limit, header, window, length);
}
#endif
