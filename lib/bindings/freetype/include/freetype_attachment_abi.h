#pragma once

#include "freetype_binding_abi.h"
#include <limits.h>

typedef struct xl_ft_attachment_request xl_ft_attachment_request;
typedef FT_Error (*xl_ft_attachment_read)(xl_ft_attachment_request *, void *);
typedef void (*xl_ft_attachment_close)(void *);

FT_Error xl_ft_attach_file(FT_Face face, const char *path);
FT_Error xl_ft_attach_stream(FT_Face face, FT_ULong size, xl_ft_attachment_read read, void *read_user,
                              xl_ft_attachment_close close, void *close_user);
FT_ULong xl_ft_attachment_offset(const xl_ft_attachment_request *request);
FT_ULong xl_ft_attachment_count(const xl_ft_attachment_request *request);
FT_ULong xl_ft_attachment_written(const xl_ft_attachment_request *request);
FT_Error xl_ft_attachment_write(xl_ft_attachment_request *request, const uint8_t *data,
                                 size_t length, size_t offset, size_t count);

static inline FT_Error xl_ft_attach_memory(FT_Face face, const uint8_t *data, size_t size)
{
    if (size > LONG_MAX || (size && !data)) return FT_Err_Invalid_Argument;
    static const FT_Byte empty = 0;
    FT_Open_Args args = {.flags = FT_OPEN_MEMORY, .memory_base = data ? data : &empty,
                        .memory_size = (FT_Long)size};
    return FT_Attach_Stream(face, &args);
}
