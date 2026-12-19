#ifndef XLANG_XSSH_REQUESTS_H
#define XLANG_XSSH_REQUESTS_H

#include "xlang_xssh_messages.h"

typedef struct XL6SshChannelBreakView {
    uint32 Recipient;
    bool WantReply;
    uint32 LengthMs;
} XL6SshChannelBreakView;

static inline int xl6SshChannelBreakWrite(void* output, size_t capacity, uint32 recipient, bool wantReply, uint32 lengthMs,
                                           size_t position, size_t* next)
{
    xsshwriter writer = {output, capacity, position};
    int code = xrtSshChannelBreakWrite(&writer, recipient, wantReply, lengthMs);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelBreakRead(const void* input, size_t length, const XL6SshRange* range,
                                          XL6SshChannelBreakView* result)
{
    *result = (XL6SshChannelBreakView){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelrequest request;
    int code = xrtSshChannelRequestRead(payload, &request);
    if (code != XSSH_OK) return code;
    uint32 value;
    code = xrtSshChannelBreakRead(&request, &value);
    if (code == XSSH_OK) {
        result->Recipient = request.Recipient;
        result->WantReply = request.WantReply;
        result->LengthMs = value;
    }
    return code;
}

static inline int xl6SshChannelBreakReadAll(const void* input, size_t length, XL6SshChannelBreakView* result)
{
    return xl6SshChannelBreakRead(input, length, NULL, result);
}

typedef struct XL6SshChannelEnvView {
    uint32 Recipient;
    bool WantReply;
    XL6SshRange Name;
    XL6SshRange Value;
} XL6SshChannelEnvView;

static inline int xl6SshChannelEnvWrite(void* output, size_t capacity, uint32 recipient, bool wantReply, xbytesview name, xbytesview value,
                                           size_t position, size_t* next)
{
    xsshwriter writer = {output, capacity, position};
    int code = xrtSshChannelEnvWrite(&writer, recipient, wantReply, name, value);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelEnvRead(const void* input, size_t length, const XL6SshRange* range,
                                          XL6SshChannelEnvView* result)
{
    *result = (XL6SshChannelEnvView){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelrequest request;
    int code = xrtSshChannelRequestRead(payload, &request);
    if (code != XSSH_OK) return code;
    xsshchannelenv value;
    code = xrtSshChannelEnvRead(&request, &value);
    if (code == XSSH_OK) {
        result->Recipient = request.Recipient;
        result->WantReply = request.WantReply;
        result->Name = xl6SshMessageRange(input, value.Name.Data, value.Name.Size);
        result->Value = xl6SshMessageRange(input, value.Value.Data, value.Value.Size);
    }
    return code;
}

static inline int xl6SshChannelEnvReadAll(const void* input, size_t length, XL6SshChannelEnvView* result)
{
    return xl6SshChannelEnvRead(input, length, NULL, result);
}

typedef struct XL6SshChannelExecView {
    uint32 Recipient;
    bool WantReply;
    XL6SshRange Command;
} XL6SshChannelExecView;

static inline int xl6SshChannelExecWrite(void* output, size_t capacity, uint32 recipient, bool wantReply, xbytesview command,
                                           size_t position, size_t* next)
{
    xsshwriter writer = {output, capacity, position};
    int code = xrtSshChannelExecWrite(&writer, recipient, wantReply, command);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelExecRead(const void* input, size_t length, const XL6SshRange* range,
                                          XL6SshChannelExecView* result)
{
    *result = (XL6SshChannelExecView){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelrequest request;
    int code = xrtSshChannelRequestRead(payload, &request);
    if (code != XSSH_OK) return code;
    xbytesview value;
    code = xrtSshChannelExecRead(&request, &value);
    if (code == XSSH_OK) {
        result->Recipient = request.Recipient;
        result->WantReply = request.WantReply;
        result->Command = xl6SshMessageRange(input, value.Data, value.Size);
    }
    return code;
}

static inline int xl6SshChannelExecReadAll(const void* input, size_t length, XL6SshChannelExecView* result)
{
    return xl6SshChannelExecRead(input, length, NULL, result);
}

typedef struct XL6SshChannelExitSignalView {
    uint32 Recipient;
    bool WantReply;
    XL6SshRange Signal;
    bool CoreDumped;
    XL6SshRange Message;
    XL6SshRange Language;
} XL6SshChannelExitSignalView;

static inline int xl6SshChannelExitSignalWrite(void* output, size_t capacity, uint32 recipient, xstrview signal, bool coreDumped, xstrview message, xstrview language,
                                           size_t position, size_t* next)
{
    xsshwriter writer = {output, capacity, position};
    int code = xrtSshChannelExitSignalWrite(&writer, recipient, signal, coreDumped, message, language);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelExitSignalRead(const void* input, size_t length, const XL6SshRange* range,
                                          XL6SshChannelExitSignalView* result)
{
    *result = (XL6SshChannelExitSignalView){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelrequest request;
    int code = xrtSshChannelRequestRead(payload, &request);
    if (code != XSSH_OK) return code;
    xsshchannelexitsignal value;
    code = xrtSshChannelExitSignalRead(&request, &value);
    if (code == XSSH_OK) {
        result->Recipient = request.Recipient;
        result->WantReply = request.WantReply;
        result->Signal = xl6SshMessageRange(input, value.Signal.Data, value.Signal.Size);
        result->CoreDumped = value.CoreDumped;
        result->Message = xl6SshMessageRange(input, value.Message.Data, value.Message.Size);
        result->Language = xl6SshMessageRange(input, value.Language.Data, value.Language.Size);
    }
    return code;
}

static inline int xl6SshChannelExitSignalReadAll(const void* input, size_t length, XL6SshChannelExitSignalView* result)
{
    return xl6SshChannelExitSignalRead(input, length, NULL, result);
}

typedef struct XL6SshChannelExitStatusView {
    uint32 Recipient;
    bool WantReply;
    uint32 Status;
} XL6SshChannelExitStatusView;

static inline int xl6SshChannelExitStatusWrite(void* output, size_t capacity, uint32 recipient, uint32 status,
                                           size_t position, size_t* next)
{
    xsshwriter writer = {output, capacity, position};
    int code = xrtSshChannelExitStatusWrite(&writer, recipient, status);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelExitStatusRead(const void* input, size_t length, const XL6SshRange* range,
                                          XL6SshChannelExitStatusView* result)
{
    *result = (XL6SshChannelExitStatusView){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelrequest request;
    int code = xrtSshChannelRequestRead(payload, &request);
    if (code != XSSH_OK) return code;
    uint32 value;
    code = xrtSshChannelExitStatusRead(&request, &value);
    if (code == XSSH_OK) {
        result->Recipient = request.Recipient;
        result->WantReply = request.WantReply;
        result->Status = value;
    }
    return code;
}

static inline int xl6SshChannelExitStatusReadAll(const void* input, size_t length, XL6SshChannelExitStatusView* result)
{
    return xl6SshChannelExitStatusRead(input, length, NULL, result);
}

typedef struct XL6SshChannelShellView {
    uint32 Recipient;
    bool WantReply;
} XL6SshChannelShellView;

static inline int xl6SshChannelShellWrite(void* output, size_t capacity, uint32 recipient, bool wantReply,
                                           size_t position, size_t* next)
{
    xsshwriter writer = {output, capacity, position};
    int code = xrtSshChannelShellWrite(&writer, recipient, wantReply);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelShellRead(const void* input, size_t length, const XL6SshRange* range,
                                          XL6SshChannelShellView* result)
{
    *result = (XL6SshChannelShellView){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelrequest request;
    int code = xrtSshChannelRequestRead(payload, &request);
    if (code != XSSH_OK) return code;
    code = xrtSshChannelShellRead(&request);
    if (code == XSSH_OK) {
        result->Recipient = request.Recipient;
        result->WantReply = request.WantReply;
    }
    return code;
}

static inline int xl6SshChannelShellReadAll(const void* input, size_t length, XL6SshChannelShellView* result)
{
    return xl6SshChannelShellRead(input, length, NULL, result);
}

typedef struct XL6SshChannelSignalView {
    uint32 Recipient;
    bool WantReply;
    XL6SshRange Signal;
} XL6SshChannelSignalView;

static inline int xl6SshChannelSignalWrite(void* output, size_t capacity, uint32 recipient, xstrview signal,
                                           size_t position, size_t* next)
{
    xsshwriter writer = {output, capacity, position};
    int code = xrtSshChannelSignalWrite(&writer, recipient, signal);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelSignalRead(const void* input, size_t length, const XL6SshRange* range,
                                          XL6SshChannelSignalView* result)
{
    *result = (XL6SshChannelSignalView){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelrequest request;
    int code = xrtSshChannelRequestRead(payload, &request);
    if (code != XSSH_OK) return code;
    xstrview value;
    code = xrtSshChannelSignalRead(&request, &value);
    if (code == XSSH_OK) {
        result->Recipient = request.Recipient;
        result->WantReply = request.WantReply;
        result->Signal = xl6SshMessageRange(input, value.Data, value.Size);
    }
    return code;
}

static inline int xl6SshChannelSignalReadAll(const void* input, size_t length, XL6SshChannelSignalView* result)
{
    return xl6SshChannelSignalRead(input, length, NULL, result);
}

typedef struct XL6SshChannelSubsystemView {
    uint32 Recipient;
    bool WantReply;
    XL6SshRange Subsystem;
} XL6SshChannelSubsystemView;

static inline int xl6SshChannelSubsystemWrite(void* output, size_t capacity, uint32 recipient, bool wantReply, xbytesview subsystem,
                                           size_t position, size_t* next)
{
    xsshwriter writer = {output, capacity, position};
    int code = xrtSshChannelSubsystemWrite(&writer, recipient, wantReply, subsystem);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelSubsystemRead(const void* input, size_t length, const XL6SshRange* range,
                                          XL6SshChannelSubsystemView* result)
{
    *result = (XL6SshChannelSubsystemView){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelrequest request;
    int code = xrtSshChannelRequestRead(payload, &request);
    if (code != XSSH_OK) return code;
    xbytesview value;
    code = xrtSshChannelSubsystemRead(&request, &value);
    if (code == XSSH_OK) {
        result->Recipient = request.Recipient;
        result->WantReply = request.WantReply;
        result->Subsystem = xl6SshMessageRange(input, value.Data, value.Size);
    }
    return code;
}

static inline int xl6SshChannelSubsystemReadAll(const void* input, size_t length, XL6SshChannelSubsystemView* result)
{
    return xl6SshChannelSubsystemRead(input, length, NULL, result);
}

typedef struct XL6SshChannelWindowChangeView {
    uint32 Recipient;
    bool WantReply;
    uint32 Columns;
    uint32 Rows;
    uint32 PixelWidth;
    uint32 PixelHeight;
} XL6SshChannelWindowChangeView;

static inline int xl6SshChannelWindowChangeWrite(void* output, size_t capacity, uint32 recipient, uint32 columns, uint32 rows, uint32 pixelWidth, uint32 pixelHeight,
                                           size_t position, size_t* next)
{
    xsshwriter writer = {output, capacity, position};
    int code = xrtSshChannelWindowChangeWrite(&writer, recipient, columns, rows, pixelWidth, pixelHeight);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelWindowChangeRead(const void* input, size_t length, const XL6SshRange* range,
                                          XL6SshChannelWindowChangeView* result)
{
    *result = (XL6SshChannelWindowChangeView){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelrequest request;
    int code = xrtSshChannelRequestRead(payload, &request);
    if (code != XSSH_OK) return code;
    xsshchannelwindowchange value;
    code = xrtSshChannelWindowChangeRead(&request, &value);
    if (code == XSSH_OK) {
        result->Recipient = request.Recipient;
        result->WantReply = request.WantReply;
        result->Columns = value.Columns;
        result->Rows = value.Rows;
        result->PixelWidth = value.PixelWidth;
        result->PixelHeight = value.PixelHeight;
    }
    return code;
}

static inline int xl6SshChannelWindowChangeReadAll(const void* input, size_t length, XL6SshChannelWindowChangeView* result)
{
    return xl6SshChannelWindowChangeRead(input, length, NULL, result);
}

typedef struct XL6SshChannelXonXoffView {
    uint32 Recipient;
    bool WantReply;
    bool ClientCanDo;
} XL6SshChannelXonXoffView;

static inline int xl6SshChannelXonXoffWrite(void* output, size_t capacity, uint32 recipient, bool clientCanDo,
                                           size_t position, size_t* next)
{
    xsshwriter writer = {output, capacity, position};
    int code = xrtSshChannelXonXoffWrite(&writer, recipient, clientCanDo);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelXonXoffRead(const void* input, size_t length, const XL6SshRange* range,
                                          XL6SshChannelXonXoffView* result)
{
    *result = (XL6SshChannelXonXoffView){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelrequest request;
    int code = xrtSshChannelRequestRead(payload, &request);
    if (code != XSSH_OK) return code;
    bool value;
    code = xrtSshChannelXonXoffRead(&request, &value);
    if (code == XSSH_OK) {
        result->Recipient = request.Recipient;
        result->WantReply = request.WantReply;
        result->ClientCanDo = value;
    }
    return code;
}

static inline int xl6SshChannelXonXoffReadAll(const void* input, size_t length, XL6SshChannelXonXoffView* result)
{
    return xl6SshChannelXonXoffRead(input, length, NULL, result);
}

#endif
