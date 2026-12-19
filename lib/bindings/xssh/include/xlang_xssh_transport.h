#ifndef XLANG_XSSH_TRANSPORT_H
#define XLANG_XSSH_TRANSPORT_H

#include "xlang_xssh_messages.h"

typedef struct XL6SshDisconnectView {
    uint32 Reason;
    XL6SshRange Description;
    XL6SshRange Language;
} XL6SshDisconnectView;

static inline int xl6SshDisconnectWrite(void* output, size_t capacity, uint32 reason, xstrview description, xstrview language,
                                      size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshDisconnectWrite(&writer, reason, description, language);
    *next = writer.Size;
    return code;
}

static inline int xl6SshDisconnectRead(const void* input, size_t length, const XL6SshRange* range, XL6SshDisconnectView* result)
{
    xbytesview payload;
    *result = (XL6SshDisconnectView){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshdisconnect value;
    int code = xrtSshDisconnectRead(payload, &value);
    if (code == XSSH_OK) {
        result->Reason = value.Reason;
        result->Description = xl6SshMessageRange(input, value.Description.Data, value.Description.Size);
        result->Language = xl6SshMessageRange(input, value.Language.Data, value.Language.Size);
    }
    return code;
}

static inline int xl6SshDisconnectReadAll(const void* input, size_t length, XL6SshDisconnectView* result)
{
    return xl6SshDisconnectRead(input, length, NULL, result);
}

typedef struct XL6SshDebugView {
    bool AlwaysDisplay;
    XL6SshRange Message;
    XL6SshRange Language;
} XL6SshDebugView;

static inline int xl6SshDebugWrite(void* output, size_t capacity, bool alwaysDisplay, xstrview message, xstrview language,
                                      size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshDebugWrite(&writer, alwaysDisplay, message, language);
    *next = writer.Size;
    return code;
}

static inline int xl6SshDebugRead(const void* input, size_t length, const XL6SshRange* range, XL6SshDebugView* result)
{
    xbytesview payload;
    *result = (XL6SshDebugView){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshdebug value;
    int code = xrtSshDebugRead(payload, &value);
    if (code == XSSH_OK) {
        result->AlwaysDisplay = value.AlwaysDisplay;
        result->Message = xl6SshMessageRange(input, value.Message.Data, value.Message.Size);
        result->Language = xl6SshMessageRange(input, value.Language.Data, value.Language.Size);
    }
    return code;
}

static inline int xl6SshDebugReadAll(const void* input, size_t length, XL6SshDebugView* result)
{
    return xl6SshDebugRead(input, length, NULL, result);
}

typedef struct XL6SshIgnoreView {
    XL6SshRange Data;
} XL6SshIgnoreView;

static inline int xl6SshIgnoreWrite(void* output, size_t capacity, xbytesview payload,
                                      size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshIgnoreWrite(&writer, payload);
    *next = writer.Size;
    return code;
}

static inline int xl6SshIgnoreRead(const void* input, size_t length, const XL6SshRange* range, XL6SshIgnoreView* result)
{
    xbytesview payload;
    *result = (XL6SshIgnoreView){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshignore value;
    int code = xrtSshIgnoreRead(payload, &value);
    if (code == XSSH_OK) {
        result->Data = xl6SshMessageRange(input, value.Data.Data, value.Data.Size);
    }
    return code;
}

static inline int xl6SshIgnoreReadAll(const void* input, size_t length, XL6SshIgnoreView* result)
{
    return xl6SshIgnoreRead(input, length, NULL, result);
}

static inline int xl6SshUnimplementedWrite(void* output, size_t capacity, uint32 sequence,
                                      size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshUnimplementedWrite(&writer, sequence);
    *next = writer.Size;
    return code;
}

static inline int xl6SshUnimplementedRead(const void* input, size_t length, const XL6SshRange* range, uint32* result)
{
    xbytesview payload;
    *result = (uint32){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshUnimplementedRead(payload, result);
}

static inline int xl6SshUnimplementedReadAll(const void* input, size_t length, uint32* result)
{
    return xl6SshUnimplementedRead(input, length, NULL, result);
}

typedef struct XL6SshServiceView {
    XL6SshRange Name;
} XL6SshServiceView;

static inline int xl6SshServiceRequestWrite(void* output, size_t capacity, xstrview name,
                                      size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshServiceRequestWrite(&writer, name);
    *next = writer.Size;
    return code;
}

static inline int xl6SshServiceRequestRead(const void* input, size_t length, const XL6SshRange* range, XL6SshServiceView* result)
{
    xbytesview payload;
    *result = (XL6SshServiceView){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshservice value;
    int code = xrtSshServiceRequestRead(payload, &value);
    if (code == XSSH_OK) {
        result->Name = xl6SshMessageRange(input, value.Name.Data, value.Name.Size);
    }
    return code;
}

static inline int xl6SshServiceRequestReadAll(const void* input, size_t length, XL6SshServiceView* result)
{
    return xl6SshServiceRequestRead(input, length, NULL, result);
}

static inline int xl6SshServiceAcceptWrite(void* output, size_t capacity, xstrview name,
                                      size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshServiceAcceptWrite(&writer, name);
    *next = writer.Size;
    return code;
}

static inline int xl6SshServiceAcceptRead(const void* input, size_t length, const XL6SshRange* range, XL6SshServiceView* result)
{
    xbytesview payload;
    *result = (XL6SshServiceView){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshservice value;
    int code = xrtSshServiceAcceptRead(payload, &value);
    if (code == XSSH_OK) {
        result->Name = xl6SshMessageRange(input, value.Name.Data, value.Name.Size);
    }
    return code;
}

static inline int xl6SshServiceAcceptReadAll(const void* input, size_t length, XL6SshServiceView* result)
{
    return xl6SshServiceAcceptRead(input, length, NULL, result);
}

static inline int xl6SshNewKeysWrite(void* output, size_t capacity,
                                      size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshNewKeysWrite(&writer);
    *next = writer.Size;
    return code;
}

static inline int xl6SshNewKeysRead(const void* input, size_t length, const XL6SshRange* range)
{
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshNewKeysRead(payload);
}

static inline int xl6SshNewKeysReadAll(const void* input, size_t length)
{
    return xl6SshNewKeysRead(input, length, NULL);
}

static inline int xl6SshNewCompressWrite(void* output, size_t capacity,
                                      size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshNewCompressWrite(&writer);
    *next = writer.Size;
    return code;
}

static inline int xl6SshNewCompressRead(const void* input, size_t length, const XL6SshRange* range)
{
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshNewCompressRead(payload);
}

static inline int xl6SshNewCompressReadAll(const void* input, size_t length)
{
    return xl6SshNewCompressRead(input, length, NULL);
}

static inline int xl6SshMessageType(const void* input, size_t length, const XL6SshRange* range, uint8* result)
{
    *result = 0;
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshMessageType(payload, result);
}

static inline int xl6SshMessageTypeAll(const void* input, size_t length, uint8* result)
{
    return xl6SshMessageType(input, length, NULL, result);
}

typedef struct XL6SshExtensionView {
    XL6SshRange Name;
    XL6SshRange Value;
} XL6SshExtensionView;

typedef struct XL6SshExtensionCursor {
    XL6SshRange Range;
    size_t Position;
    uint32 Count;
    uint32 Index;
} XL6SshExtensionCursor;

static inline int xl6SshExtInfoWrite(void* output, size_t capacity, const xsshextension* entries,
                                     size_t count, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshExtInfoWrite(&writer, entries, count);
    *next = writer.Size;
    return code;
}

static inline int xl6SshExtInfoRead(const void* input, size_t length, const XL6SshRange* range,
                                    XL6SshExtensionCursor* result)
{
    *result = (XL6SshExtensionCursor){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshextinfo info;
    int code = xrtSshExtInfoRead(payload, &info);
    if (code == XSSH_OK) {
        result->Range = range ? *range : (XL6SshRange){0, length};
        result->Position = info.Reader.Position;
        result->Count = info.Count;
        result->Index = info.Index;
    }
    return code;
}

static inline int xl6SshExtInfoReadAll(const void* input, size_t length, XL6SshExtensionCursor* result)
{
    return xl6SshExtInfoRead(input, length, NULL, result);
}

static inline void xl6SshExtInfoNext(const void* input, size_t length, const XL6SshExtensionCursor* cursor,
                                     bool* found, XL6SshExtensionView* result, XL6SshExtensionCursor* next)
{
    *found = false;
    *result = (XL6SshExtensionView){0};
    *next = *cursor;
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, &cursor->Range, &payload) ||
        cursor->Position < 5 || cursor->Position > payload.Size || cursor->Index >= cursor->Count ||
        cursor->Count - cursor->Index > (payload.Size - cursor->Position) / 8) return;
    xsshextinfo info = {
        .Count = cursor->Count, .Index = cursor->Index, .Reader = {payload, cursor->Position}
    };
    xsshextension value;
    if (!xrtSshExtInfoNext(&info, &value) || !xrtSshNameValid(value.Name)) return;
    result->Name = xl6SshMessageRange(input, value.Name.Data, value.Name.Size);
    result->Value = xl6SshMessageRange(input, value.Value.Data, value.Value.Size);
    next->Position = info.Reader.Position;
    next->Index = info.Index;
    *found = true;
}

#endif
