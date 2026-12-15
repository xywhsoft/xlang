#include "xlang_xtp_codec.h"

static xtppacket packet(const XL6XtpHeader* header, xbytesview name, xbytesview body, xtpparams params)
{
    xtpcommand command = {(xtpcommandkind)header->CommandKind, {0}};
    if (command.Kind == XTP_COMMAND_ID) command = xtpCmdID(header->CommandID);
    if (command.Kind == XTP_COMMAND_NAME) command = xtpCmdName((xstrview){(const char*)name.Data, name.Size});
    return (xtppacket){header->MessageID, (xtpmessagekind)header->Type, command, params,
                       body, header->Status, header->Replayable, header->ResultAck};
}

int xl6XtpEncodeSize(const xtpcodecconfig* config,
    const XL6XtpHeader* header, xbytesview name, xbytesview body,
    size_t* size)
{
    xtppacket input = packet(header, name, body, xtpTable(NULL, 0));
    return xtpEncodeSize(&input, 1, config, size);
}

int xl6XtpEncode(void* output, size_t capacity, const xtpcodecconfig* config,
    const XL6XtpHeader* header, xbytesview name, xbytesview body,
    size_t* size)
{
    xtppacket input = packet(header, name, body, xtpTable(NULL, 0));
    return xtpEncode(&input, 1, config, output, capacity, size);
}

int xl6XtpEncodeSizeArray(const xtpcodecconfig* config,
    const XL6XtpHeader* header, xbytesview name, xbytesview body,
    const xbytesview* params, size_t count, size_t* size)
{
    xtppacket input = packet(header, name, body, xtpArray(params, count));
    return xtpEncodeSize(&input, 1, config, size);
}

int xl6XtpEncodeArray(void* output, size_t capacity, const xtpcodecconfig* config,
    const XL6XtpHeader* header, xbytesview name, xbytesview body,
    const xbytesview* params, size_t count, size_t* size)
{
    xtppacket input = packet(header, name, body, xtpArray(params, count));
    return xtpEncode(&input, 1, config, output, capacity, size);
}

int xl6XtpEncodeSizeTable(const xtpcodecconfig* config,
    const XL6XtpHeader* header, xbytesview name, xbytesview body,
    const xtpfield* params, size_t count, size_t* size)
{
    xtppacket input = packet(header, name, body, xtpTable(params, count));
    return xtpEncodeSize(&input, 1, config, size);
}

int xl6XtpEncodeTable(void* output, size_t capacity, const xtpcodecconfig* config,
    const XL6XtpHeader* header, xbytesview name, xbytesview body,
    const xtpfield* params, size_t count, size_t* size)
{
    xtppacket input = packet(header, name, body, xtpTable(params, count));
    return xtpEncode(&input, 1, config, output, capacity, size);
}

static XL6XtpSpan span(const void* input, xbytesview view)
{
    return (XL6XtpSpan){view.Data ? (size_t)(view.Data - (const unsigned char*)input) : 0, view.Size};
}

int xl6XtpDecode(const xtpcodecconfig* config, const void* input, size_t size, XL6XtpFrame* output)
{
    xtpframeview frame;
    xtpresult result = xtpDecode((xbytesview){input, size}, config, &frame);
    if (result != XTP_OK) return result;
    xl6XtpFrameInfo(&frame, output);
    return result;
}

void xl6XtpFrameInfo(const xtpframeview* frame, XL6XtpFrame* output)
{
    const void* input = frame->Packet.Data;
    xtpcommand route = frame->Command;
    XL6XtpHeader header = {frame->MessageID, frame->Type, route.Kind,
                           route.Kind == XTP_COMMAND_ID ? route.As.ID : 0,
                           frame->Status, frame->Replayable, frame->ResultAck};
    XL6XtpSpan name = {0};
    if (route.Kind == XTP_COMMAND_NAME)
        name = span(input, (xbytesview){(const unsigned char*)route.As.Name.Data, route.As.Name.Size});
    *output = (XL6XtpFrame){header, name, span(input, frame->Body), frame->Params.Kind, frame->Params.Count};
}

/* The native view and cursor borrow a validated packet only inside
 * their respective synchronous visitors. Export byte offsets, never pointers. */
int xl6XtpVisit(const xtpcodecconfig* config, const void* input, size_t size,
    XL6XtpFrameVisitor visit, void* user)
{
    xtpframeview frame;
    xtpresult result = xtpDecode((xbytesview){input, size}, config, &frame);
    if (result == XTP_OK) visit(&frame, user);
    return result;
}

void xl6XtpParams(const xtpframeview* frame, XL6XtpParamVisitor visit, void* user)
{
    XL6XtpIterator iter = {xtpParams(&frame->Params), frame->Packet.Data};
    visit(&iter, user);
}

int xl6XtpParamNext(XL6XtpIterator* iter, XL6XtpEntry* output)
{
    xtpparamentry entry;
    xtpparamresult status = xtpParamNext(&iter->Iter, &entry);
    if (status == XTP_PARAM_FOUND) {
        xbytesview key = {(const uint8_t*)entry.Key.Data, entry.Key.Size};
        *output = (XL6XtpEntry){entry.Index, entry.HasKey, span(iter->Base, key), span(iter->Base, entry.Value)};
    }
    return status;
}

int xl6XtpViewAt(const xtpframeview* frame, size_t index, XL6XtpSpan* output)
{
    xbytesview value = {0};
    xtpparamresult status = xtpParamAt(&frame->Params, index, &value);
    *output = span(frame->Packet.Data, value);
    return status;
}

int xl6XtpViewFind(const xtpframeview* frame, xbytesview key, XL6XtpSpan* output)
{
    xbytesview value = {0};
    xtpparamresult status = xtpParamFind(&frame->Params, (xstrview){(const char*)key.Data, key.Size}, &value);
    *output = span(frame->Packet.Data, value);
    return status;
}

/* The wire view may only be consumed while the validated input is still live.
 * Revalidate each independent lookup. No pointers survive the foreign call. */
int xl6XtpParamAt(const xtpcodecconfig* config, const void* input, size_t size,
    size_t index, int* status, XL6XtpSpan* output)
{
    xtpframeview frame;
    xtpresult result = xtpDecode((xbytesview){input, size}, config, &frame);
    if (result != XTP_OK) return result;
    *status = xl6XtpViewAt(&frame, index, output);
    return result;
}

int xl6XtpParamFind(const xtpcodecconfig* config, const void* input, size_t size,
    xbytesview key, int* status, XL6XtpSpan* output)
{
    xtpframeview frame;
    xtpresult result = xtpDecode((xbytesview){input, size}, config, &frame);
    if (result != XTP_OK) return result;
    *status = xl6XtpViewFind(&frame, key, output);
    return result;
}

int xl6XtpSlice(xbytesview input, const XL6XtpSpan* part, xbytesview* output)
{
    if (part->Offset > input.Size || part->Size > input.Size - part->Offset) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    *output = (xbytesview){part->Size ? input.Data + part->Offset : (const uint8_t*)"", part->Size};
    return 1;
}
