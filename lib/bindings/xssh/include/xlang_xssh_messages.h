#ifndef XLANG_XSSH_MESSAGES_H
#define XLANG_XSSH_MESSAGES_H

#include "xlang_xssh_wire.h"

/* A missing range selects the whole input. An explicit zero length is empty.
 * The subtraction is safe even for a caller-supplied SIZE_MAX offset. */
static inline bool xl6SshMessagePayload(const void* data, size_t length,
                                        const XL6SshRange* range, xbytesview* payload)
{
    if (!range) {
        *payload = (xbytesview){data, length};
        return true;
    }
    if (range->Offset > length || range->Size > length - range->Offset) return false;
    payload->Data = data ? (cbytes)data + range->Offset : NULL;
    payload->Size = range->Size;
    return true;
}

/* Successful reads borrow fields from the payload, including empty fields at
 * its end. Publish absolute offsets relative to the original input. */
static inline XL6SshRange xl6SshMessageRange(const void* base, const void* start, size_t length)
{
    return (XL6SshRange){(size_t)((cbytes)start - (cbytes)base), length};
}

typedef struct XL6SshChannelOpenView {
    XL6SshRange Type;
    uint32 Sender;
    uint32 Window;
    uint32 MaxPacket;
    XL6SshRange Fields;
} XL6SshChannelOpenView;

typedef struct XL6SshChannelOpenConfirmationView {
    uint32 Recipient;
    uint32 Sender;
    uint32 Window;
    uint32 MaxPacket;
    XL6SshRange Fields;
} XL6SshChannelOpenConfirmationView;

typedef struct XL6SshChannelOpenFailureView {
    uint32 Recipient;
    uint32 Reason;
    XL6SshRange Description;
    XL6SshRange Language;
} XL6SshChannelOpenFailureView;

typedef struct XL6SshChannelWindowAdjustView {
    uint32 Recipient;
    uint32 Bytes;
} XL6SshChannelWindowAdjustView;

typedef struct XL6SshChannelDataView {
    uint32 Recipient;
    XL6SshRange Data;
} XL6SshChannelDataView;

typedef struct XL6SshChannelExtendedDataView {
    uint32 Recipient;
    uint32 Type;
    XL6SshRange Data;
} XL6SshChannelExtendedDataView;

typedef struct XL6SshChannelRequestView {
    uint32 Recipient;
    XL6SshRange Type;
    bool WantReply;
    XL6SshRange Fields;
} XL6SshChannelRequestView;

typedef struct XL6SshGlobalRequestView {
    XL6SshRange Name;
    bool WantReply;
    XL6SshRange Fields;
} XL6SshGlobalRequestView;

static inline int xl6SshChannelOpenWrite(void* output, size_t capacity, xstrview kind, uint32 sender,
                                         uint32 window, uint32 maxPacket, xbytesview fields, size_t size,
                                         size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshChannelOpenWrite(&writer, kind, sender, window, maxPacket, fields);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelOpenRead(const void* input, size_t length, const XL6SshRange* range,
                                        XL6SshChannelOpenView* result)
{
    xbytesview payload;
    *result = (XL6SshChannelOpenView){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelopen value;
    int code = xrtSshChannelOpenRead(payload, &value);
    if (code == XSSH_OK) {
        result->Type = xl6SshMessageRange(input, value.Type.Data, value.Type.Size);
        result->Sender = value.Sender;
        result->Window = value.Window;
        result->MaxPacket = value.MaxPacket;
        result->Fields = xl6SshMessageRange(input, value.Fields.Data, value.Fields.Size);
    }
    return code;
}

static inline int xl6SshChannelOpenReadAll(const void* input, size_t length, XL6SshChannelOpenView* result)
{
    return xl6SshChannelOpenRead(input, length, NULL, result);
}

static inline int xl6SshChannelOpenConfirmationWrite(void* output, size_t capacity, uint32 recipient,
                                                     uint32 sender, uint32 window, uint32 maxPacket,
                                                     xbytesview fields, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshChannelOpenConfirmationWrite(&writer, recipient, sender, window, maxPacket, fields);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelOpenConfirmationRead(const void* input, size_t length, const XL6SshRange* range,
                                                    XL6SshChannelOpenConfirmationView* result)
{
    xbytesview payload;
    *result = (XL6SshChannelOpenConfirmationView){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelconfirmation value;
    int code = xrtSshChannelOpenConfirmationRead(payload, &value);
    if (code == XSSH_OK) {
        result->Recipient = value.Recipient;
        result->Sender = value.Sender;
        result->Window = value.Window;
        result->MaxPacket = value.MaxPacket;
        result->Fields = xl6SshMessageRange(input, value.Fields.Data, value.Fields.Size);
    }
    return code;
}

static inline int xl6SshChannelOpenConfirmationReadAll(const void* input, size_t length,
                                                       XL6SshChannelOpenConfirmationView* result)
{
    return xl6SshChannelOpenConfirmationRead(input, length, NULL, result);
}

static inline int xl6SshChannelOpenFailureWrite(void* output, size_t capacity, uint32 recipient, uint32 reason,
                                                xstrview description, xstrview language, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshChannelOpenFailureWrite(&writer, recipient, reason, description, language);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelOpenFailureRead(const void* input, size_t length, const XL6SshRange* range,
                                               XL6SshChannelOpenFailureView* result)
{
    xbytesview payload;
    *result = (XL6SshChannelOpenFailureView){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelopenfailure value;
    int code = xrtSshChannelOpenFailureRead(payload, &value);
    if (code == XSSH_OK) {
        result->Recipient = value.Recipient;
        result->Reason = value.Reason;
        result->Description = xl6SshMessageRange(input, value.Description.Data, value.Description.Size);
        result->Language = xl6SshMessageRange(input, value.Language.Data, value.Language.Size);
    }
    return code;
}

static inline int xl6SshChannelOpenFailureReadAll(const void* input, size_t length,
                                                  XL6SshChannelOpenFailureView* result)
{
    return xl6SshChannelOpenFailureRead(input, length, NULL, result);
}

static inline int xl6SshChannelWindowAdjustWrite(void* output, size_t capacity, uint32 recipient, uint32 amount,
                                                 size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshChannelWindowAdjustWrite(&writer, recipient, amount);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelWindowAdjustRead(const void* input, size_t length, const XL6SshRange* range,
                                                XL6SshChannelWindowAdjustView* result)
{
    xbytesview payload;
    *result = (XL6SshChannelWindowAdjustView){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchanneladjust value;
    int code = xrtSshChannelWindowAdjustRead(payload, &value);
    if (code == XSSH_OK) {
        result->Recipient = value.Recipient;
        result->Bytes = value.Bytes;
    }
    return code;
}

static inline int xl6SshChannelWindowAdjustReadAll(const void* input, size_t length,
                                                   XL6SshChannelWindowAdjustView* result)
{
    return xl6SshChannelWindowAdjustRead(input, length, NULL, result);
}

static inline int xl6SshChannelDataWrite(void* output, size_t capacity, uint32 recipient, xbytesview payload,
                                         size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshChannelDataWrite(&writer, recipient, payload);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelDataRead(const void* input, size_t length, const XL6SshRange* range,
                                        XL6SshChannelDataView* result)
{
    xbytesview payload;
    *result = (XL6SshChannelDataView){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchanneldata value;
    int code = xrtSshChannelDataRead(payload, &value);
    if (code == XSSH_OK) {
        result->Recipient = value.Recipient;
        result->Data = xl6SshMessageRange(input, value.Data.Data, value.Data.Size);
    }
    return code;
}

static inline int xl6SshChannelDataReadAll(const void* input, size_t length, XL6SshChannelDataView* result)
{
    return xl6SshChannelDataRead(input, length, NULL, result);
}

static inline int xl6SshChannelExtendedDataWrite(void* output, size_t capacity, uint32 recipient, uint32 kind,
                                                 xbytesview payload, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshChannelExtendedDataWrite(&writer, recipient, kind, payload);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelExtendedDataRead(const void* input, size_t length, const XL6SshRange* range,
                                                XL6SshChannelExtendedDataView* result)
{
    xbytesview payload;
    *result = (XL6SshChannelExtendedDataView){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelextendeddata value;
    int code = xrtSshChannelExtendedDataRead(payload, &value);
    if (code == XSSH_OK) {
        result->Recipient = value.Recipient;
        result->Type = value.Type;
        result->Data = xl6SshMessageRange(input, value.Data.Data, value.Data.Size);
    }
    return code;
}

static inline int xl6SshChannelExtendedDataReadAll(const void* input, size_t length,
                                                   XL6SshChannelExtendedDataView* result)
{
    return xl6SshChannelExtendedDataRead(input, length, NULL, result);
}

static inline int xl6SshChannelEofWrite(void* output, size_t capacity, uint32 recipient, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshChannelEofWrite(&writer, recipient);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelEofRead(const void* input, size_t length, const XL6SshRange* range, uint32* result)
{
    xbytesview payload;
    *result = (uint32){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshChannelEofRead(payload, result);
}

static inline int xl6SshChannelEofReadAll(const void* input, size_t length, uint32* result)
{
    return xl6SshChannelEofRead(input, length, NULL, result);
}

static inline int xl6SshChannelCloseWrite(void* output, size_t capacity, uint32 recipient, size_t size,
                                          size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshChannelCloseWrite(&writer, recipient);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelCloseRead(const void* input, size_t length, const XL6SshRange* range,
                                         uint32* result)
{
    xbytesview payload;
    *result = (uint32){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshChannelCloseRead(payload, result);
}

static inline int xl6SshChannelCloseReadAll(const void* input, size_t length, uint32* result)
{
    return xl6SshChannelCloseRead(input, length, NULL, result);
}

static inline int xl6SshChannelRequestWrite(void* output, size_t capacity, uint32 recipient, xstrview kind,
                                            bool wantReply, xbytesview fields, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshChannelRequestWrite(&writer, recipient, kind, wantReply, fields);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelRequestRead(const void* input, size_t length, const XL6SshRange* range,
                                           XL6SshChannelRequestView* result)
{
    xbytesview payload;
    *result = (XL6SshChannelRequestView){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelrequest value;
    int code = xrtSshChannelRequestRead(payload, &value);
    if (code == XSSH_OK) {
        result->Recipient = value.Recipient;
        result->Type = xl6SshMessageRange(input, value.Type.Data, value.Type.Size);
        result->WantReply = value.WantReply;
        result->Fields = xl6SshMessageRange(input, value.Fields.Data, value.Fields.Size);
    }
    return code;
}

static inline int xl6SshChannelRequestReadAll(const void* input, size_t length, XL6SshChannelRequestView* result)
{
    return xl6SshChannelRequestRead(input, length, NULL, result);
}

static inline int xl6SshChannelSuccessWrite(void* output, size_t capacity, uint32 recipient, size_t size,
                                            size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshChannelSuccessWrite(&writer, recipient);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelSuccessRead(const void* input, size_t length, const XL6SshRange* range,
                                           uint32* result)
{
    xbytesview payload;
    *result = (uint32){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshChannelSuccessRead(payload, result);
}

static inline int xl6SshChannelSuccessReadAll(const void* input, size_t length, uint32* result)
{
    return xl6SshChannelSuccessRead(input, length, NULL, result);
}

static inline int xl6SshChannelFailureWrite(void* output, size_t capacity, uint32 recipient, size_t size,
                                            size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshChannelFailureWrite(&writer, recipient);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelFailureRead(const void* input, size_t length, const XL6SshRange* range,
                                           uint32* result)
{
    xbytesview payload;
    *result = (uint32){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshChannelFailureRead(payload, result);
}

static inline int xl6SshChannelFailureReadAll(const void* input, size_t length, uint32* result)
{
    return xl6SshChannelFailureRead(input, length, NULL, result);
}

static inline int xl6SshGlobalRequestWrite(void* output, size_t capacity, xstrview name, bool wantReply,
                                           xbytesview fields, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshGlobalRequestWrite(&writer, name, wantReply, fields);
    *next = writer.Size;
    return code;
}

static inline int xl6SshGlobalRequestRead(const void* input, size_t length, const XL6SshRange* range,
                                          XL6SshGlobalRequestView* result)
{
    xbytesview payload;
    *result = (XL6SshGlobalRequestView){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshglobalrequest value;
    int code = xrtSshGlobalRequestRead(payload, &value);
    if (code == XSSH_OK) {
        result->Name = xl6SshMessageRange(input, value.Name.Data, value.Name.Size);
        result->WantReply = value.WantReply;
        result->Fields = xl6SshMessageRange(input, value.Fields.Data, value.Fields.Size);
    }
    return code;
}

static inline int xl6SshGlobalRequestReadAll(const void* input, size_t length, XL6SshGlobalRequestView* result)
{
    return xl6SshGlobalRequestRead(input, length, NULL, result);
}

static inline int xl6SshGlobalSuccessWrite(void* output, size_t capacity, xbytesview fields, size_t size,
                                           size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshGlobalSuccessWrite(&writer, fields);
    *next = writer.Size;
    return code;
}

static inline int xl6SshGlobalSuccessRead(const void* input, size_t length, const XL6SshRange* range,
                                          XL6SshRange* result)
{
    xbytesview payload;
    *result = (XL6SshRange){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xbytesview value;
    int code = xrtSshGlobalSuccessRead(payload, &value);
    if (code == XSSH_OK) {
        *result = xl6SshMessageRange(input, value.Data, value.Size);
    }
    return code;
}

static inline int xl6SshGlobalSuccessReadAll(const void* input, size_t length, XL6SshRange* result)
{
    return xl6SshGlobalSuccessRead(input, length, NULL, result);
}

static inline int xl6SshGlobalFailureWrite(void* output, size_t capacity, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshGlobalFailureWrite(&writer);
    *next = writer.Size;
    return code;
}

static inline int xl6SshGlobalFailureRead(const void* input, size_t length, const XL6SshRange* range)
{
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshGlobalFailureRead(payload);
}

static inline int xl6SshGlobalFailureReadAll(const void* input, size_t length)
{
    return xl6SshGlobalFailureRead(input, length, NULL);
}

#endif
