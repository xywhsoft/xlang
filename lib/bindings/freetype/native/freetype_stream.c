#include "../include/freetype_validation_abi.h"
#include "../include/freetype_native_abi.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

typedef struct {
    struct FT_MemoryRec_ memory;
    FT_StreamRec input, output;
    FT_Byte storage[];
} CompressedStream;

static void *allocate(FT_Memory memory, long size)
{
    (void)memory;
    return size > 0 ? malloc((size_t)size) : NULL;
}

static void *resize(FT_Memory memory, long before, long size, void *block)
{
    (void)memory;
    (void)before;
    return size > 0 ? realloc(block, (size_t)size) : NULL;
}

static void deallocate(FT_Memory memory, void *block)
{
    (void)memory;
    free(block);
}

API FT_Error xl_ft_raw_new_library(void *memory, void **out)
{
    static struct FT_MemoryRec_ defaults = {NULL, allocate, deallocate, resize};
    if (!out) return FT_Err_Invalid_Argument;
    FT_Library library = NULL;
    FT_Error status = FT_New_Library(memory ? (FT_Memory)memory : &defaults, &library);
    *out = status ? NULL : library;
    return status;
}

// Both stream records and the allocator must outlive the decompressor.
// Some codecs access the source lazily, so retain a private copy.
API FT_Error xl_ft_compressed_open(FT_UInt codec, const uint8_t *data, size_t length, void **result)
{
    if (!result) return FT_Err_Invalid_Argument;
    *result = NULL;
    if (!data || !length || codec > 2 || length > ULONG_MAX || length > SIZE_MAX - sizeof(CompressedStream))
        return FT_Err_Invalid_Argument;
    CompressedStream *s = calloc(1, sizeof(*s) + length);
    if (!s) return FT_Err_Out_Of_Memory;
    s->memory = (struct FT_MemoryRec_){NULL, allocate, deallocate, resize};
    memcpy(s->storage, data, length);
    s->input.memory = &s->memory;
    s->input.size = (FT_ULong)length;
    s->input.base = s->storage;
    FT_Error status;
    if (codec == 0) status = FT_Stream_OpenGzip(&s->output, &s->input);
    else if (codec == 1) status = FT_Stream_OpenBzip2(&s->output, &s->input);
    else status = FT_Stream_OpenLZW(&s->output, &s->input);
    if (status) {
        free(s);
        return status;
    }
    *result = s;
    return 0;
}

API void xl_ft_compressed_close(void *handle)
{
    CompressedStream *s = handle;
    if (!s) return;
    if (s->output.close) s->output.close(&s->output);
    free(s);
}

API FT_ULong xl_ft_compressed_size(void *handle)
{
    return ((CompressedStream *)handle)->output.size;
}

API FT_ULong xl_ft_compressed_read(void *handle, FT_ULong offset, void *output, size_t length)
{
    FT_Stream stream = &((CompressedStream *)handle)->output;
    if (!length || !output || offset >= stream->size) return 0;
    FT_ULong count = stream->size - offset;
    if (length < count) count = (FT_ULong)length;
    // Gzip may return a fully inflated memory stream for small inputs.
    if (stream->read) return stream->read(stream, offset, output, count);
    if (!stream->base) return 0;
    memcpy(output, stream->base + offset, count);
    return count;
}
