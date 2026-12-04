#include "../include/freetype_attachment_abi.h"

#include <string.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

typedef struct {
    xl_ft_attachment_read read;
    void *read_user;
    xl_ft_attachment_close close;
    void *close_user;
    FT_Error error;
    FT_Bool closed;
} Attachment;

struct xl_ft_attachment_request {
    FT_Byte *destination;
    FT_ULong offset, count, available, written;
};

static FT_ULong read_attachment(FT_Stream stream, FT_ULong offset, FT_Byte *buffer, FT_ULong count)
{
    Attachment *attachment = stream->descriptor.pointer;
    if (attachment->error) return count ? 0 : 1;
    if (offset > stream->size || (count && !buffer))
        return count ? 0 : 1;

    FT_ULong remaining = stream->size - offset;
    xl_ft_attachment_request request = {.destination = buffer, .offset = offset, .count = count,
                                        .available = count < remaining ? count : remaining};
    attachment->error = attachment->read(&request, attachment->read_user);
    if (attachment->error) return count ? 0 : 1;
    return request.written;
}

static void close_attachment(FT_Stream stream)
{
    Attachment *attachment = stream->descriptor.pointer;
    if (!attachment->closed) {
        attachment->closed = 1;
        if (attachment->close) attachment->close(attachment->close_user);
    }
}

API FT_Error xl_ft_attach_stream(FT_Face face, FT_ULong size, xl_ft_attachment_read read, void *read_user,
                                  xl_ft_attachment_close close, void *close_user)
{
    if (!face) return FT_Err_Invalid_Face_Handle;
    if (!read) return FT_Err_Invalid_Argument;
    Attachment attachment = {.read = read, .read_user = read_user, .close = close, .close_user = close_user};
    FT_StreamRec stream = {.size = size, .descriptor.pointer = &attachment,
                           .read = read_attachment, .close = close_attachment};
    FT_Open_Args args = {.flags = FT_OPEN_STREAM, .stream = &stream};
    FT_Error status = FT_Attach_Stream(face, &args);
    close_attachment(&stream);
    return attachment.error ? attachment.error : status;
}

API FT_ULong xl_ft_attachment_offset(const xl_ft_attachment_request *request) { return request->offset; }
API FT_ULong xl_ft_attachment_count(const xl_ft_attachment_request *request) { return request->count; }
API FT_ULong xl_ft_attachment_written(const xl_ft_attachment_request *request) { return request->written; }

API FT_Error xl_ft_attachment_write(xl_ft_attachment_request *request, const uint8_t *data,
                                     size_t length, size_t offset, size_t count)
{
    if (offset > length || count > length - offset || count > request->available - request->written ||
        (count && !data)) return FT_Err_Invalid_Argument;
    if (count) {
        memmove(request->destination + request->written, data + offset, count);
        request->written += (FT_ULong)count;
    }
    return FT_Err_Ok;
}
