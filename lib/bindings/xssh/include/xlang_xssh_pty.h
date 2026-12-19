#ifndef XLANG_XSSH_PTY_H
#define XLANG_XSSH_PTY_H

#include "xlang_xssh_messages.h"

typedef struct XL6SshTerminalCursor {
    XL6SshRange Range;
    size_t Count;
    size_t Index;
    bool Unsupported;
} XL6SshTerminalCursor;

typedef struct XL6SshPtyView {
    uint32 Recipient;
    bool WantReply;
    XL6SshRange Terminal;
    uint32 Columns;
    uint32 Rows;
    uint32 PixelWidth;
    uint32 PixelHeight;
    XL6SshRange Modes;
} XL6SshPtyView;

static inline int xl6SshTerminalModeWrite(void* output, size_t capacity, uint8 opcode, uint32 value,
                                         size_t position, size_t* next)
{
    xsshwriter writer = {output, capacity, position};
    int code = xrtSshTerminalModeWrite(&writer, opcode, value);
    *next = writer.Size;
    return code;
}

static inline int xl6SshTerminalModeEnd(void* output, size_t capacity, size_t position, size_t* next)
{
    xsshwriter writer = {output, capacity, position};
    int code = xrtSshTerminalModeEnd(&writer);
    *next = writer.Size;
    return code;
}

static inline int xl6SshTerminalModesRead(const void* input, size_t length, const XL6SshRange* range,
                                         XL6SshTerminalCursor* result)
{
    *result = (XL6SshTerminalCursor){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshterminalmodes modes;
    int code = xrtSshTerminalModesRead(payload, &modes);
    if (code == XSSH_OK) {
        result->Range = range ? *range : (XL6SshRange){0, length};
        result->Count = modes.Count;
        result->Index = modes.Index;
        result->Unsupported = modes.Unsupported;
    }
    return code;
}

static inline int xl6SshTerminalModesReadAll(const void* input, size_t length, XL6SshTerminalCursor* result)
{
    return xl6SshTerminalModesRead(input, length, NULL, result);
}

/* The input is borrowed for one call. Each validated item occupies five
 * bytes. Check the caller's cursor before reconstructing a native reader. */
static inline void xl6SshTerminalModesNext(const void* input, size_t length, const XL6SshTerminalCursor* cursor,
                                          bool* found, xsshterminalmode* result, XL6SshTerminalCursor* next)
{
    *found = false;
    *result = (xsshterminalmode){0};
    *next = *cursor;
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, &cursor->Range, &payload) ||
        cursor->Index >= cursor->Count || cursor->Count > payload.Size / 5) return;
    xsshterminalmodes modes = {
        .Reader = {payload, cursor->Index * 5}, .Count = cursor->Count, .Index = cursor->Index,
        .Unsupported = cursor->Unsupported
    };
    xsshterminalmode mode;
    if (!xrtSshTerminalModesNext(&modes, &mode) || mode.Opcode == XSSH_TTY_OP_END ||
        mode.Opcode >= XSSH_TTY_OP_UNSUPPORTED_MIN) return;
    *result = mode;
    next->Index = modes.Index;
    *found = true;
}

static inline int xl6SshChannelPtyWrite(void* output, size_t capacity, uint32 recipient, bool wantReply,
                                        xbytesview terminal, uint32 columns, uint32 rows, uint32 pixelWidth,
                                        uint32 pixelHeight, xbytesview modes, size_t position, size_t* next)
{
    xsshwriter writer = {output, capacity, position};
    int code = xrtSshChannelPtyWrite(&writer, recipient, wantReply, terminal, columns, rows, pixelWidth, pixelHeight, modes);
    *next = writer.Size;
    return code;
}

static inline int xl6SshChannelPtyRead(const void* input, size_t length, const XL6SshRange* range, XL6SshPtyView* result)
{
    *result = (XL6SshPtyView){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelrequest envelope;
    int code = xrtSshChannelRequestRead(payload, &envelope);
    if (code != XSSH_OK) return code;
    xsshchannelpty pty;
    code = xrtSshChannelPtyRead(&envelope, &pty);
    if (code == XSSH_OK) {
        result->Recipient = envelope.Recipient;
        result->WantReply = envelope.WantReply;
        result->Terminal = xl6SshMessageRange(input, pty.Terminal.Data, pty.Terminal.Size);
        result->Columns = pty.Columns;
        result->Rows = pty.Rows;
        result->PixelWidth = pty.PixelWidth;
        result->PixelHeight = pty.PixelHeight;
        result->Modes = xl6SshMessageRange(input, pty.Modes.Data, pty.Modes.Size);
    }
    return code;
}

static inline int xl6SshChannelPtyReadAll(const void* input, size_t length, XL6SshPtyView* result)
{
    return xl6SshChannelPtyRead(input, length, NULL, result);
}

#endif
