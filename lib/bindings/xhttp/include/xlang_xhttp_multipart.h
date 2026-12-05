#ifndef XLANG_XHTTP_MULTIPART_H
#define XLANG_XHTTP_MULTIPART_H

#include "xlang_xhttp_auth.h"
#include <string.h>

typedef struct XL6XhttpMultipartDiagnostic {
    int Code;
    size_t Offset;
} XL6XhttpMultipartDiagnostic;

typedef struct XL6XhttpMultipartParam {
    XL6XhttpAuthSlice Name, Value;
    uint32 Flags;
} XL6XhttpMultipartParam;

typedef struct XL6XhttpDisposition {
    XL6XhttpAuthSlice Type, Parameters;
    XL6XhttpMultipartParam Name, FileName, FileNameExt;
    uint32 Flags;
} XL6XhttpDisposition;

typedef struct XL6XhttpMultipartPart {
    XL6XhttpAuthSlice Headers, Body, Type, Subtype, Parameters, TransferEncoding;
    XL6XhttpDisposition Disposition;
    size_t HeaderCount;
    uint32 Flags;
} XL6XhttpMultipartPart;

typedef struct XL6XhttpMultipartParts XL6XhttpMultipartParts;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpMultipartPartsPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpMultipartReaderPolicy;

int xl6XhttpMultipartPartsOpen(const xvalue* source, const xmultipartboundary* boundary,
    const xmultipartlimits* limits, void* diagnostic, size_t capacity, XL6XhttpMultipartParts** output);
void xl6XhttpMultipartPartsDrop(XL6XhttpMultipartParts* parts);
size_t xl6XhttpMultipartPartsCount(const XL6XhttpMultipartParts* parts);
int xl6XhttpMultipartPartsAt(const XL6XhttpMultipartParts* parts, size_t index, XL6XhttpMultipartPart* output);
void xl6XhttpMultipartPartsBytes(const XL6XhttpMultipartParts* parts, const XL6XhttpAuthSlice* slice, xbytesview* output);
int xl6XhttpMultipartReaderOpen(const xmultipartboundary* boundary, const xmultipartlimits* limits,
    xmultipartreader** output);
void xl6XhttpMultipartReaderDrop(xmultipartreader* reader);

static inline size_t xl6XhttpMultipartDiagnosticSize(void) { return sizeof(xmultiparterrorinfo); }
static inline size_t xl6XhttpMultipartBoundarySize(void) { return sizeof(xmultipartboundary); }

static inline bool xl6XhttpMultipartDiagnosticValid(const void* storage, size_t capacity)
{
    if (!storage || capacity >= sizeof(xmultiparterrorinfo)) return true;
    xrtSetErrorKind(XERR_RANGE);
    return false;
}

static inline void xl6XhttpReadMultipartDiagnostic(const void* storage, size_t capacity, XL6XhttpMultipartDiagnostic* output)
{
    *output = (XL6XhttpMultipartDiagnostic){0};
    if (!storage || capacity < sizeof(xmultiparterrorinfo)) {
        xrtSetErrorKind(XERR_RANGE);
        return;
    }
    xmultiparterrorinfo native;
    memcpy(&native, storage, sizeof(native));
    *output = (XL6XhttpMultipartDiagnostic){native.Code, native.Offset};
}

static inline void xl6XhttpReadMultipartBoundary(const void* storage, size_t capacity, xmultipartboundary* output)
{
    *output = (xmultipartboundary){0};
    if (!storage || capacity < sizeof(*output)) {
        xrtSetErrorKind(XERR_RANGE);
        return;
    }
    memcpy(output, storage, sizeof(*output));
}

static inline int xl6XhttpMultipartBoundaryParse(xbytesview text, xmultipartboundary* output)
{
    return xrtMultipartBoundaryParse(xl6XhttpBytesAsTextView(text), output);
}

static inline int xl6XhttpMultipartBoundaryFromContentType(xbytesview text, xmultipartboundary* output)
{
    return xrtMultipartBoundaryFromContentType(xl6XhttpBytesAsTextView(text), output);
}

static inline int xl6XhttpMultipartBoundaryRandom(xmultipartboundary* output)
{
    return xrtMultipartBoundaryRandom(output);
}

static inline void xl6XhttpMultipartBoundaryBytes(const xmultipartboundary* boundary, xbytesview* output)
{
    *output = xl6XhttpAuthOptionalBytes(xrtMultipartBoundaryView(boundary));
}

static inline XL6XhttpMultipartParam xl6XhttpMultipartParamView(const xhttpparam* param, xbytesview source)
{
    return (XL6XhttpMultipartParam){
        .Name = xl6XhttpAuthSlice(param->Name, source.Data, source.Size),
        .Value = xl6XhttpAuthSlice(param->Value, source.Data, source.Size), .Flags = param->Flags
    };
}

static inline XL6XhttpDisposition xl6XhttpDispositionView(const xcontentdisposition* disposition, xbytesview source)
{
    return (XL6XhttpDisposition){
        .Type = xl6XhttpAuthSlice(disposition->Type, source.Data, source.Size),
        .Parameters = xl6XhttpAuthSlice(disposition->Parameters, source.Data, source.Size),
        .Name = xl6XhttpMultipartParamView(&disposition->Name, source),
        .FileName = xl6XhttpMultipartParamView(&disposition->FileName, source),
        .FileNameExt = xl6XhttpMultipartParamView(&disposition->FileNameExt, source),
        .Flags = disposition->Flags
    };
}

static inline XL6XhttpMultipartPart xl6XhttpMultipartPartView(const xmultipartpart* part, xbytesview source)
{
    return (XL6XhttpMultipartPart){
        .Headers = xl6XhttpAuthSlice(part->Headers, source.Data, source.Size),
        .Body = xl6XhttpAuthSlice(xl6XhttpBytesAsTextView(part->Body), source.Data, source.Size),
        .Type = xl6XhttpAuthSlice(part->ContentType.Type, source.Data, source.Size),
        .Subtype = xl6XhttpAuthSlice(part->ContentType.Subtype, source.Data, source.Size),
        .Parameters = xl6XhttpAuthSlice(part->ContentType.Parameters, source.Data, source.Size),
        .TransferEncoding = xl6XhttpAuthSlice(part->TransferEncoding, source.Data, source.Size),
        .Disposition = xl6XhttpDispositionView(&part->Disposition, source),
        .HeaderCount = part->HeaderCount, .Flags = part->Flags
    };
}

static inline bool xl6XhttpMultipartRestoreParam(const XL6XhttpMultipartParam* view, xbytesview source, xhttpparam* output)
{
    output->Flags = view->Flags;
    return xl6XhttpAuthSliceView(source.Data, source.Size, &view->Name, &output->Name) &&
        xl6XhttpAuthSliceView(source.Data, source.Size, &view->Value, &output->Value);
}

static inline bool xl6XhttpRestoreDisposition(const XL6XhttpDisposition* view, xbytesview source,
    xcontentdisposition* output)
{
    output->Flags = view->Flags;
    return xl6XhttpAuthSliceView(source.Data, source.Size, &view->Type, &output->Type) &&
        xl6XhttpAuthSliceView(source.Data, source.Size, &view->Parameters, &output->Parameters) &&
        xl6XhttpMultipartRestoreParam(&view->Name, source, &output->Name) &&
        xl6XhttpMultipartRestoreParam(&view->FileName, source, &output->FileName) &&
        xl6XhttpMultipartRestoreParam(&view->FileNameExt, source, &output->FileNameExt);
}

static inline int xl6XhttpMultipartNext(xbytesview body, const xmultipartboundary* boundary, size_t start,
    void* diagnostic, size_t capacity, int* status, size_t* next, XL6XhttpMultipartPart* output)
{
    if (!xl6XhttpMultipartDiagnosticValid(diagnostic, capacity)) return -1;
    xmultipartpart raw = {0};
    *next = start;
    *status = xrtMultipartNext(body, boundary, next, &raw, diagnostic);
    *output = *status == XHTTP_NEXT_ITEM ? xl6XhttpMultipartPartView(&raw, body) : (XL6XhttpMultipartPart){0};
    return *status == XHTTP_NEXT_ERROR ? -1 : 0;
}

static inline bool xl6XhttpMultipartValidate(xbytesview body, const xmultipartboundary* boundary,
    const xmultipartlimits* limits, void* diagnostic, size_t capacity)
{
    return xl6XhttpMultipartDiagnosticValid(diagnostic, capacity) &&
        xrtMultipartValidate(body, boundary, limits, diagnostic);
}

static inline int xl6XhttpMultipartValidateCount(xbytesview body, const xmultipartboundary* boundary,
    const xmultipartlimits* limits, uint32 flags, void* diagnostic, size_t capacity, size_t* count)
{
    return xl6XhttpMultipartDiagnosticValid(diagnostic, capacity) &&
        xrtMultipartValidateCount(body, boundary, limits, flags, count, diagnostic);
}

static inline bool xl6XhttpMultipartFormPartValid(xbytesview body, const XL6XhttpMultipartPart* part)
{
    xmultipartpart raw = {.Flags = part->Flags};
    return xl6XhttpRestoreDisposition(&part->Disposition, body, &raw.Disposition) && xrtMultipartFormPartValid(&raw);
}

/* Preserve the required size on a short buffer without swallowing other errors. */
static inline int xl6XhttpMultipartWriteStatus(bool written, size_t capacity, const size_t* size)
{
    if (written) return 1;
    if (*size <= capacity || xrtErrorKind(xrtGetError()) != XERR_RANGE) return -1;
    xrtClearError();
    return 0;
}

#define XL6_XHTTP_MULTIPART_PART_TEXT(Name) \
static inline int xl6XhttpMultipartPart##Name##Write(xbytesview body, const XL6XhttpMultipartPart* part, \
    void* output, size_t capacity, size_t* size) \
{ \
    *size = 0; \
    xmultipartpart raw = {.Flags = part->Flags}; \
    if (!xl6XhttpRestoreDisposition(&part->Disposition, body, &raw.Disposition)) return -1; \
    return xl6XhttpMultipartWriteStatus(xrtMultipartPart##Name##Write(&raw, output, capacity, size), capacity, size); \
}
XL6_XHTTP_MULTIPART_PART_TEXT(Name)
XL6_XHTTP_MULTIPART_PART_TEXT(FileName)
#undef XL6_XHTTP_MULTIPART_PART_TEXT

static inline int xl6XhttpMultipartReaderRead(xmultipartreader* reader, xbytesview input, bool end,
    int* status, size_t* consumed, XL6XhttpMultipartPart* part, XL6XhttpAuthSlice* data)
{
    xmultipartpart raw = {0};
    xbytesview view = {0};
    *status = xrtMultipartReaderRead(reader, input, end, consumed, &raw, &view, NULL);
    *part = *status == XMULTIPART_READ_PART ? xl6XhttpMultipartPartView(&raw, input) : (XL6XhttpMultipartPart){0};
    *data = xl6XhttpAuthSlice(xl6XhttpBytesAsTextView(view), input.Data, input.Size);
    if (*status == XMULTIPART_READ_ERROR && reader->Error != XMULTIPART_ERROR_NONE) {
        xrtClearError();
        return 0;
    }
    return *status == XMULTIPART_READ_ERROR ? -1 : 0;
}

static inline void xl6XhttpMultipartReaderDiagnostic(const xmultipartreader* reader, XL6XhttpMultipartDiagnostic* output)
{
    *output = (XL6XhttpMultipartDiagnostic){reader->Error, reader->ErrorOffset};
}

static inline int xl6XhttpMultipartContentTypeWrite(const xmultipartboundary* boundary,
    void* output, size_t capacity, size_t* size)
{
    *size = 0;
    return xl6XhttpMultipartWriteStatus(xrtMultipartContentTypeWrite(boundary, output, capacity, size), capacity, size);
}

static inline int xl6XhttpMultipartPartHeadWrite(const xmultipartboundary* boundary, const xhttpheaders* fields,
    void* output, size_t capacity, size_t* size)
{
    *size = 0;
    bool written = xrtMultipartPartHeadWrite(boundary, xrtHttpHeadersData(fields), xrtHttpHeadersCount(fields),
        output, capacity, size);
    return xl6XhttpMultipartWriteStatus(written, capacity, size);
}

static inline int xl6XhttpMultipartFormHeadWrite(const xmultipartboundary* boundary, xbytesview name,
    xbytesview contentType, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    bool written = xrtMultipartFormHeadWrite(boundary, xl6XhttpBytesAsTextView(name), NULL,
        xl6XhttpBytesAsTextView(contentType), output, capacity, size);
    return xl6XhttpMultipartWriteStatus(written, capacity, size);
}

static inline int xl6XhttpMultipartFileHeadWrite(const xmultipartboundary* boundary, xbytesview name,
    xbytesview filename, xbytesview contentType, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    const xstrview saved = xl6XhttpBytesAsTextView(filename);
    bool written = xrtMultipartFormHeadWrite(boundary, xl6XhttpBytesAsTextView(name), &saved,
        xl6XhttpBytesAsTextView(contentType), output, capacity, size);
    return xl6XhttpMultipartWriteStatus(written, capacity, size);
}

static inline int xl6XhttpMultipartPartEndWrite(void* output, size_t capacity, size_t* size)
{
    *size = 0;
    return xl6XhttpMultipartWriteStatus(xrtMultipartPartEndWrite(output, capacity, size), capacity, size);
}

static inline int xl6XhttpMultipartPartWrite(const xmultipartboundary* boundary, const xhttpheaders* fields,
    xbytesview body, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    bool written = xrtMultipartPartWrite(boundary, xrtHttpHeadersData(fields), xrtHttpHeadersCount(fields), body,
        output, capacity, size);
    return xl6XhttpMultipartWriteStatus(written, capacity, size);
}

static inline int xl6XhttpMultipartFieldWrite(const xmultipartboundary* boundary, xbytesview name,
    xbytesview data, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    bool written = xrtMultipartFieldWrite(boundary, xl6XhttpBytesAsTextView(name), data, output, capacity, size);
    return xl6XhttpMultipartWriteStatus(written, capacity, size);
}

static inline int xl6XhttpMultipartFileWrite(const xmultipartboundary* boundary, xbytesview name,
    xbytesview filename, xbytesview contentType, xbytesview body, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    bool written = xrtMultipartFileWrite(boundary, xl6XhttpBytesAsTextView(name), xl6XhttpBytesAsTextView(filename),
        xl6XhttpBytesAsTextView(contentType), body, output, capacity, size);
    return xl6XhttpMultipartWriteStatus(written, capacity, size);
}

static inline int xl6XhttpMultipartCloseWrite(const xmultipartboundary* boundary, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    return xl6XhttpMultipartWriteStatus(xrtMultipartCloseWrite(boundary, output, capacity, size), capacity, size);
}

#endif
