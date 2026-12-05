#include "xlang_xhttp_multipart.h"

struct XL6XhttpMultipartParts {
    xvalue* Source;
    xbytesview Body;
    size_t Count;
    xmultipartpart Parts[];
};

int xl6XhttpMultipartPartsOpen(const xvalue* source, const xmultipartboundary* boundary,
    const xmultipartlimits* limits, void* diagnostic, size_t capacity, XL6XhttpMultipartParts** output)
{
    *output = NULL;
    xbytesview body;
    size_t count;
    if (!xl6XhttpMultipartDiagnosticValid(diagnostic, capacity) || !xrtValueGetBytes(source, &body) ||
        !xrtMultipartParse(body, boundary, NULL, 0, &count, limits, diagnostic)) return -1;
    if (count > (SIZE_MAX - sizeof(XL6XhttpMultipartParts)) / sizeof(xmultipartpart)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6XhttpMultipartParts* result = xrtMalloc(sizeof(*result) + count * sizeof(*result->Parts));
    if (!result) return -1;
    if (!xrtMultipartParse(body, boundary, result->Parts, count, &result->Count, limits, diagnostic)) {
        xrtFree(result);
        return -1;
    }
    result->Source = xrtValueRetain(source);
    if (!result->Source) {
        xrtFree(result);
        return -1;
    }
    result->Body = body;
    *output = result;
    return 0;
}

void xl6XhttpMultipartPartsDrop(XL6XhttpMultipartParts* parts)
{
    if (!parts) return;
    xrtValueRelease(parts->Source);
    xrtFree(parts);
}

size_t xl6XhttpMultipartPartsCount(const XL6XhttpMultipartParts* parts)
{
    return parts->Count;
}

int xl6XhttpMultipartPartsAt(const XL6XhttpMultipartParts* parts, size_t index, XL6XhttpMultipartPart* output)
{
    if (index >= parts->Count) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    *output = xl6XhttpMultipartPartView(&parts->Parts[index], parts->Body);
    return 1;
}

void xl6XhttpMultipartPartsBytes(const XL6XhttpMultipartParts* parts, const XL6XhttpAuthSlice* slice, xbytesview* output)
{
    xl6XhttpAuthSliceBytes(parts->Body.Data, parts->Body.Size, slice, output);
}

int xl6XhttpMultipartReaderOpen(const xmultipartboundary* boundary, const xmultipartlimits* limits,
    xmultipartreader** output)
{
    *output = NULL;
    xmultipartreader* reader = xrtMalloc(sizeof(*reader));
    if (!reader) return -1;
    if (!xrtMultipartReaderInit(reader, boundary, limits)) {
        xrtFree(reader);
        return -1;
    }
    *output = reader;
    return 0;
}

void xl6XhttpMultipartReaderDrop(xmultipartreader* reader)
{
    if (reader) xrtFree(reader);
}

static bool destroyMultipartParts(void* raw)
{
    xl6XhttpMultipartPartsDrop(raw);
    return true;
}

static bool destroyMultipartReader(void* raw)
{
    xl6XhttpMultipartReaderDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpMultipartPartsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.multipart.parts", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyMultipartParts
};

const XL6_ForeignViewDescriptorV1 xl6XhttpMultipartReaderPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.multipart.reader", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyMultipartReader
};
