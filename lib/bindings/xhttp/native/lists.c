#include "xlang_xhttp_lists.h"
#include <string.h>

/* The XRT cursors compare source addresses on each step. Snapshot the
 * wire text or the header collection once, before initializing a cursor. */
typedef struct {
    xhttpheaders* headers;
    xstrview wire;
    bool active;
} ListInput;

static void* openList(size_t bytes, xbytesview wire, const xhttpheaders* headers)
{
    if (wire.Size > SIZE_MAX - bytes) {
        xrtSetErrorKind(XERR_RANGE);
        return NULL;
    }
    ListInput* input = xrtCalloc(1, bytes + wire.Size);
    if (!input) return NULL;
    if (headers) {
        input->headers = xrtHttpHeadersClone(headers);
        if (!input->headers) {
            xrtFree(input);
            return NULL;
        }
    } else {
        char* data = (char*)input + bytes;
        if (wire.Size) memcpy(data, wire.Data, wire.Size);
        input->wire = (xstrview){data, wire.Size};
    }
    return input;
}

static bool destroyList(void* raw)
{
    ListInput* input = raw;
    if (input && input->headers) xrtHttpHeadersDestroy(input->headers);
    if (input) xrtFree(input);
    return true;
}

static int invalidListState(void)
{
    xrtSetErrorKind(XERR_STATE);
    return XHTTP_NEXT_ERROR;
}

static int listOutput(bool success, void* output, size_t capacity, size_t* size)
{
    if (!success && output && *size > capacity && xrtErrorKind(xrtGetError()) == XERR_RANGE)
        xrtClearError();
    return success;
}

struct XL6XhttpLinkReader {
    ListInput input;
    union {
        xhttplinkcursor single;
        xhttplinkfieldcursor fields;
    } cursor;
    xhttplink current;
};

const XL6_ForeignViewDescriptorV1 xl6XhttpLinkReaderPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.link.reader",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyList
};

void xl6LinkRewind(XL6XhttpLinkReader* self)
{
    self->input.active = false;
    if (self->input.headers) xrtHttpLinkFieldCursorInit(&self->cursor.fields);
    else xrtHttpLinkCursorInit(&self->cursor.single);
}

void xl6LinkDrop(XL6XhttpLinkReader* self)
{
    destroyList(self);
}

int xl6LinkOpen(xbytesview text, XL6XhttpLinkReader** output)
{
    *output = openList(sizeof(**output), text, NULL);
    if (!*output) return -1;
    xl6LinkRewind(*output);
    return 0;
}

int xl6LinkFields(const xhttpheaders* headers, XL6XhttpLinkReader** output)
{
    *output = openList(sizeof(**output), (xbytesview){0}, headers);
    if (!*output) return -1;
    xl6LinkRewind(*output);
    return 0;
}

int xl6LinkParse(XL6XhttpLinkReader* self)
{
    xl6LinkRewind(self);
    if (self->input.headers) return invalidListState();
    self->input.active = xrtHttpLinkElementParse(self->input.wire, &self->current);
    return self->input.active ? XHTTP_NEXT_ITEM : XHTTP_NEXT_ERROR;
}

int xl6LinkNext(XL6XhttpLinkReader* self)
{
    const xhttpheaders* headers = self->input.headers;
    int state = headers
        ? xrtHttpLinkFieldNext(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers),
            &self->cursor.fields, &self->current)
        : xrtHttpLinkNext(self->input.wire, &self->cursor.single, &self->current);
    self->input.active = state == XHTTP_NEXT_ITEM;
    return state;
}

unsigned xl6LinkFlags(const XL6XhttpLinkReader* self)
{
    return self->input.active ? self->current.Flags : 0;
}

xbytesview xl6LinkElement(const XL6XhttpLinkReader* self)
{
    return self->input.active
        ? xl6XhttpPresentBytes(self->current.Element) : (xbytesview){0};
}

xbytesview xl6LinkTarget(const XL6XhttpLinkReader* self)
{
    return self->input.active
        ? xl6XhttpPresentBytes(self->current.Target) : (xbytesview){0};
}

xbytesview xl6LinkParameters(const XL6XhttpLinkReader* self)
{
    return self->input.active
        ? xl6XhttpPresentBytes(self->current.Parameters) : (xbytesview){0};
}

struct XL6XhttpViaReader {
    ListInput input;
    union {
        xhttpviacursor single;
        xhttpviafieldcursor fields;
    } cursor;
    xhttpvia current;
};

const XL6_ForeignViewDescriptorV1 xl6XhttpViaReaderPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.via.reader",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyList
};

void xl6ViaRewind(XL6XhttpViaReader* self)
{
    self->input.active = false;
    if (self->input.headers) xrtHttpViaFieldCursorInit(&self->cursor.fields);
    else xrtHttpViaCursorInit(&self->cursor.single);
}

void xl6ViaDrop(XL6XhttpViaReader* self)
{
    destroyList(self);
}

int xl6ViaOpen(xbytesview text, XL6XhttpViaReader** output)
{
    *output = openList(sizeof(**output), text, NULL);
    if (!*output) return -1;
    xl6ViaRewind(*output);
    return 0;
}

int xl6ViaFields(const xhttpheaders* headers, XL6XhttpViaReader** output)
{
    *output = openList(sizeof(**output), (xbytesview){0}, headers);
    if (!*output) return -1;
    xl6ViaRewind(*output);
    return 0;
}

int xl6ViaParse(XL6XhttpViaReader* self)
{
    xl6ViaRewind(self);
    if (self->input.headers) return invalidListState();
    self->input.active = xrtHttpViaElementParse(self->input.wire, &self->current);
    return self->input.active ? XHTTP_NEXT_ITEM : XHTTP_NEXT_ERROR;
}

int xl6ViaNext(XL6XhttpViaReader* self)
{
    const xhttpheaders* headers = self->input.headers;
    int state = headers
        ? xrtHttpViaFieldNext(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers),
            &self->cursor.fields, &self->current)
        : xrtHttpViaNext(self->input.wire, &self->cursor.single, &self->current);
    self->input.active = state == XHTTP_NEXT_ITEM;
    return state;
}

unsigned xl6ViaFlags(const XL6XhttpViaReader* self)
{
    return self->input.active ? self->current.Flags : 0;
}

xbytesview xl6ViaElement(const XL6XhttpViaReader* self)
{
    return self->input.active
        ? xl6XhttpPresentBytes(self->current.Element) : (xbytesview){0};
}

xbytesview xl6ViaProtocolName(const XL6XhttpViaReader* self)
{
    return self->input.active && (self->current.Flags & XHTTP_VIA_HAS_PROTOCOL_NAME)
        ? xl6XhttpPresentBytes(self->current.ProtocolName) : (xbytesview){0};
}

xbytesview xl6ViaProtocolVersion(const XL6XhttpViaReader* self)
{
    return self->input.active
        ? xl6XhttpPresentBytes(self->current.ProtocolVersion) : (xbytesview){0};
}

xbytesview xl6ViaReceivedBy(const XL6XhttpViaReader* self)
{
    return self->input.active
        ? xl6XhttpPresentBytes(self->current.ReceivedBy) : (xbytesview){0};
}

xbytesview xl6ViaPseudonym(const XL6XhttpViaReader* self)
{
    return self->input.active
        ? xl6XhttpPresentBytes(self->current.Pseudonym) : (xbytesview){0};
}

xbytesview xl6ViaPort(const XL6XhttpViaReader* self)
{
    return self->input.active && (self->current.Flags & XHTTP_VIA_HAS_PORT)
        ? xl6XhttpPresentBytes(self->current.Port) : (xbytesview){0};
}

xbytesview xl6ViaComment(const XL6XhttpViaReader* self)
{
    return self->input.active && (self->current.Flags & XHTTP_VIA_HAS_COMMENT)
        ? xl6XhttpPresentBytes(self->current.Comment) : (xbytesview){0};
}

struct XL6XhttpForwardedReader {
    ListInput input;
    union {
        xhttpforwardedcursor single;
        xhttpforwardedfieldcursor fields;
    } cursor;
    xhttpforwarded current;
    size_t offset;
};

const XL6_ForeignViewDescriptorV1 xl6XhttpForwardedReaderPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.forwarded.reader",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyList
};

void xl6ForwardedRewind(XL6XhttpForwardedReader* self)
{
    self->input.active = false;
    self->offset = 0;
    if (self->input.headers) xrtHttpForwardedFieldCursorInit(&self->cursor.fields);
    else xrtHttpForwardedCursorInit(&self->cursor.single);
}

void xl6ForwardedDrop(XL6XhttpForwardedReader* self)
{
    destroyList(self);
}

int xl6ForwardedOpen(xbytesview text, XL6XhttpForwardedReader** output)
{
    *output = openList(sizeof(**output), text, NULL);
    if (!*output) return -1;
    xl6ForwardedRewind(*output);
    return 0;
}

int xl6ForwardedFields(const xhttpheaders* headers, XL6XhttpForwardedReader** output)
{
    *output = openList(sizeof(**output), (xbytesview){0}, headers);
    if (!*output) return -1;
    xl6ForwardedRewind(*output);
    return 0;
}

int xl6ForwardedParse(XL6XhttpForwardedReader* self)
{
    xl6ForwardedRewind(self);
    if (self->input.headers) return invalidListState();
    self->input.active = xrtHttpForwardedElementParse(self->input.wire, &self->current);
    return self->input.active ? XHTTP_NEXT_ITEM : XHTTP_NEXT_ERROR;
}

int xl6ForwardedNext(XL6XhttpForwardedReader* self)
{
    const xhttpheaders* headers = self->input.headers;
    int state = headers
        ? xrtHttpForwardedFieldNext(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers),
            &self->cursor.fields, &self->current)
        : xrtHttpForwardedNext(self->input.wire, &self->cursor.single, &self->current);
    self->input.active = state == XHTTP_NEXT_ITEM;
    self->offset = 0;
    return state;
}

unsigned xl6ForwardedFlags(const XL6XhttpForwardedReader* self)
{
    return self->input.active ? self->current.Flags : 0;
}

xbytesview xl6ForwardedElement(const XL6XhttpForwardedReader* self)
{
    return self->input.active
        ? xl6XhttpPresentBytes(self->current.Element) : (xbytesview){0};
}

size_t xl6LinkParamCount(const XL6XhttpLinkReader* self)
{
    return self->input.active ? self->current.ParamCount : 0;
}

size_t xl6LinkLanguageCount(const XL6XhttpLinkReader* self)
{
    return self->input.active ? self->current.HrefLangCount : 0;
}

int xl6LinkParam(const XL6XhttpLinkReader* self, xbytesview key, int* state,
                 uint32* flags, xbytesview* name, xbytesview* value)
{
    xhttpparam param = {0};
    int status = self->input.active
        ? (int)xrtHttpLinkParam(&self->current, xl6XhttpBytesAsTextView(key), &param)
        : invalidListState();
    return xl6XhttpProjectParam((xhttpnext)status, &param, state, flags, name, value);
}

int xl6LinkRelation(const XL6XhttpLinkReader* self, xbytesview relation)
{
    if (!self->input.active) return invalidListState();
    return xrtHttpLinkRelationFind(&self->current, xl6XhttpBytesAsTextView(relation));
}

int xl6LinkAnchor(const XL6XhttpLinkReader* self, char** output, size_t* size)
{
    *output = NULL;
    *size = 0;
    if (!self->input.active) return invalidListState();
    *output = xrtHttpLinkAnchorBuild(&self->current, size);
    return *output ? 0 : -1;
}

int xl6LinkAnchorWrite(const XL6XhttpLinkReader* self, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    if (!self->input.active) return invalidListState();
    bool ok = xrtHttpLinkAnchorWrite(&self->current, output, capacity, size);
    return listOutput(ok, output, capacity, size);
}

int xl6LinkTitle(const XL6XhttpLinkReader* self, char** output, size_t* size)
{
    *output = NULL;
    *size = 0;
    if (!self->input.active) return invalidListState();
    *output = xrtHttpLinkTitleBuild(&self->current, size);
    return *output ? 0 : -1;
}

int xl6LinkTitleWrite(const XL6XhttpLinkReader* self, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    if (!self->input.active) return invalidListState();
    bool ok = xrtHttpLinkTitleWrite(&self->current, output, capacity, size);
    return listOutput(ok, output, capacity, size);
}

int xl6LinkResolve(const XL6XhttpLinkReader* self, const xurl* base, char** output, size_t* size)
{
    *output = NULL;
    *size = 0;
    if (!self->input.active) return invalidListState();
    *output = xrtHttpLinkTargetResolveBuild(&self->current, base, size);
    return *output ? 0 : -1;
}

int xl6LinkResolveWrite(const XL6XhttpLinkReader* self, const xurl* base, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    if (!self->input.active) return invalidListState();
    bool ok = xrtHttpLinkTargetResolve(&self->current, base, output, capacity, size);
    return listOutput(ok, output, capacity, size);
}

int xl6ViaDecode(const XL6XhttpViaReader* self, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    if (!self->input.active || !(self->current.Flags & XHTTP_VIA_HAS_COMMENT)) return invalidListState();
    bool ok = xrtHttpViaCommentDecode(self->current.Comment, output, capacity, size);
    return listOutput(ok, output, capacity, size);
}

int xl6ForwardedCount(const XL6XhttpForwardedReader* self, size_t* count)
{
    const xhttpheaders* headers = self->input.headers;
    return headers
        ? xrtHttpForwardedFieldCount(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), count)
        : xrtHttpForwardedCount(self->input.wire, count);
}

size_t xl6ForwardedPairCount(const XL6XhttpForwardedReader* self)
{
    return self->input.active ? self->current.PairCount : 0;
}

int xl6ForwardedPairNext(XL6XhttpForwardedReader* self, int* state, uint32* flags,
                         xbytesview* name, xbytesview* value)
{
    xhttpparam param = {0};
    int status = self->input.active
        ? (int)xrtHttpForwardedPairNext(self->current.Element, &self->offset, &param)
        : invalidListState();
    return xl6XhttpProjectParam((xhttpnext)status, &param, state, flags, name, value);
}

int xl6ForwardedGet(const XL6XhttpForwardedReader* self, unsigned key, int* state,
                    uint32* flags, xbytesview* name, xbytesview* value)
{
    const xhttpparam* pair = NULL;
    int status;
    if (!self->input.active) status = invalidListState();
    else {
        switch (key) {
        case XHTTP_FORWARDED_HAS_FOR: pair = &self->current.For; break;
        case XHTTP_FORWARDED_HAS_BY: pair = &self->current.By; break;
        case XHTTP_FORWARDED_HAS_HOST: pair = &self->current.Host; break;
        case XHTTP_FORWARDED_HAS_PROTO: pair = &self->current.Proto; break;
        }
        if (pair) status = self->current.Flags & key ? XHTTP_NEXT_ITEM : XHTTP_NEXT_END;
        else {
            xrtSetErrorKind(XERR_ARGUMENT);
            status = XHTTP_NEXT_ERROR;
        }
    }
    return xl6XhttpProjectParam((xhttpnext)status, pair, state, flags, name, value);
}
