#include "xlang_xhttp_lists.h"
#include "xlang_xhttp_staging.h"

enum { LIST_NONE, LIST_LINK, LIST_VIA, LIST_FORWARDED };
enum { LOCAL_ROWS = 8, LOCAL_TEXT = 160, PARTS = 5 };

typedef struct {
    size_t length[PARTS];
    unsigned flags;
    bool child;
} ListRow;

struct XL6XhttpListWriter {
    unsigned kind;
    ListRow* rows;
    size_t used, capacity, count;
    char* text;
    size_t size, textCapacity;
    void* scratch;
    size_t scratchSize;
    ListRow local[LOCAL_ROWS];
    char storage[LOCAL_TEXT];
};

void xl6ListDestroy(XL6XhttpListWriter* self)
{
    if (!self) return;
    if (self->rows != self->local) xrtFree(self->rows);
    if (self->text != self->storage) xrtFree(self->text);
    if (self->scratch) xrtFree(self->scratch);
    xrtFree(self);
}

static bool destroyWriter(void* raw)
{
    xl6ListDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpListWriterPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.list.writer",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyWriter
};

int xl6ListCreate(XL6XhttpListWriter** output)
{
    XL6XhttpListWriter* self = xrtCalloc(1, sizeof(*self));
    *output = self;
    if (!self) return -1;
    self->rows = self->local;
    self->capacity = LOCAL_ROWS;
    self->text = self->storage;
    self->textCapacity = LOCAL_TEXT;
    return 0;
}

size_t xl6ListCount(const XL6XhttpListWriter* self)
{
    return self->count;
}

void xl6ListClear(XL6XhttpListWriter* self)
{
    self->kind = LIST_NONE;
    self->count = self->used = self->size = 0;
}

static bool append(XL6XhttpListWriter* self, unsigned kind, bool child, unsigned flags,
                   const xbytesview parts[PARTS])
{
    if ((self->kind && self->kind != kind) || (child && !self->count)) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    size_t size = self->size;
    for (unsigned i = 0; i < PARTS; ++i) {
        if (parts[i].Size > SIZE_MAX - size) {
            xrtSetErrorKind(XERR_RANGE);
            return false;
        }
        size += parts[i].Size;
    }
    ListRow* rows = xl6XhttpGrow(self->rows, self->local, self->used, self->used + 1,
                                 sizeof(*rows), &self->capacity);
    if (!rows) return false;
    self->rows = rows;
    char* text = xl6XhttpGrow(self->text, self->storage, self->size, size, 1, &self->textCapacity);
    if (!text) return false;
    self->text = text;
    ListRow* row = &self->rows[self->used++];
    row->child = child;
    row->flags = flags;
    for (unsigned i = 0; i < PARTS; ++i) {
        row->length[i] = parts[i].Size;
        if (parts[i].Size) memcpy(text + self->size, parts[i].Data, parts[i].Size);
        self->size += parts[i].Size;
    }
    if (!child) ++self->count;
    self->kind = kind;
    return true;
}

bool xl6ListLink(XL6XhttpListWriter* self, xbytesview target, xbytesview relations)
{
    const xbytesview parts[PARTS] = {target, relations};
    return append(self, LIST_LINK, false, 0, parts);
}

bool xl6ListParameter(XL6XhttpListWriter* self, xbytesview name, xbytesview value, unsigned flags)
{
    const xbytesview parts[PARTS] = {name, value};
    return append(self, LIST_LINK, true, flags, parts);
}

bool xl6ListVia(XL6XhttpListWriter* self, xbytesview version, xbytesview pseudonym,
                xbytesview protocol, xbytesview port, xbytesview comment, unsigned flags)
{
    const xbytesview parts[PARTS] = {protocol, version, pseudonym, port, comment};
    if (protocol.Size) flags |= XHTTP_VIA_HAS_PROTOCOL_NAME;
    if (port.Size) flags |= XHTTP_VIA_HAS_PORT;
    if (comment.Size) flags |= XHTTP_VIA_HAS_COMMENT;
    return append(self, LIST_VIA, false, flags, parts);
}

bool xl6ListForwarded(XL6XhttpListWriter* self, xbytesview node, xbytesview by,
                      xbytesview host, xbytesview proto)
{
    const xbytesview parts[PARTS] = {node, by, host, proto};
    unsigned flags = 0;
    if (node.Size) flags |= XHTTP_FORWARDED_HAS_FOR;
    if (by.Size) flags |= XHTTP_FORWARDED_HAS_BY;
    if (host.Size) flags |= XHTTP_FORWARDED_HAS_HOST;
    if (proto.Size) flags |= XHTTP_FORWARDED_HAS_PROTO;
    return append(self, LIST_FORWARDED, false, flags, parts);
}

bool xl6ListExtension(XL6XhttpListWriter* self, xbytesview name, xbytesview value)
{
    const xbytesview parts[PARTS] = {name, value};
    return append(self, LIST_FORWARDED, true, 0, parts);
}

typedef union {
    struct {
        xhttplinkvalue rows[LOCAL_ROWS];
        xhttplinkparamvalue pairs[LOCAL_ROWS];
    } links;
    xhttpviavalue via[LOCAL_ROWS];
    struct {
        xhttpforwardedvalue rows[LOCAL_ROWS];
        xhttpforwardedpairvalue pairs[LOCAL_ROWS];
    } forwarded;
} LocalList;

/* Link parameters and Forwarded extensions immediately follow their
 * parent in the input. XRT needs two separate contiguous arrays. */
static void* project(XL6XhttpListWriter* self, LocalList* local)
{
    if (!self->count) {
        xrtSetErrorKind(XERR_STATE);
        return NULL;
    }
    size_t stride = self->kind == LIST_LINK ? sizeof(xhttplinkvalue)
        : self->kind == LIST_VIA ? sizeof(xhttpviavalue) : sizeof(xhttpforwardedvalue);
    size_t pairStride = self->kind == LIST_LINK ? sizeof(xhttplinkparamvalue) : sizeof(xhttpforwardedpairvalue);
    void* rows;
    void* pairs = NULL;
    if (self->used > LOCAL_ROWS) {
        if (self->used > SIZE_MAX / stride) {
            xrtSetErrorKind(XERR_RANGE);
            return NULL;
        }
        size_t bytes = self->count * stride;
        size_t size = bytes + (self->used - self->count) * pairStride;
        rows = xl6XhttpScratch(&self->scratch, &self->scratchSize, size);
        if (!rows) return NULL;
        pairs = (char*)rows + bytes;
    } else {
        memset(local, 0, sizeof(*local));
        if (self->kind == LIST_LINK) {
            rows = local->links.rows;
            pairs = local->links.pairs;
        } else if (self->kind == LIST_VIA) {
            rows = local->via;
        } else {
            rows = local->forwarded.rows;
            pairs = local->forwarded.pairs;
        }
    }
    size_t n = 0, m = 0;
    const char* text = self->text;
    for (size_t i = 0; i < self->used; ++i) {
        const ListRow* row = &self->rows[i];
        xstrview p[PARTS];
        for (unsigned j = 0; j < PARTS; ++j) {
            p[j] = (xstrview){text, row->length[j]};
            text += row->length[j];
        }
        if (self->kind == LIST_LINK) {
            xhttplinkvalue* links = rows;
            if (row->child) {
                xhttplinkparamvalue* item = (xhttplinkparamvalue*)pairs + m++;
                *item = (xhttplinkparamvalue){p[0], p[1], row->flags};
                if (!links[n-1].ParameterCount++) links[n-1].Parameters = item;
            } else {
                links[n++] = (xhttplinkvalue){p[0], p[1], NULL, 0};
            }
        } else if (self->kind == LIST_VIA) {
            xhttpviavalue* via = rows;
            via[n++] = (xhttpviavalue){p[0], p[1], p[2], p[3], p[4], row->flags};
        } else {
            xhttpforwardedvalue* hops = rows;
            if (row->child) {
                xhttpforwardedpairvalue* item = (xhttpforwardedpairvalue*)pairs + m++;
                *item = (xhttpforwardedpairvalue){p[0], p[1]};
                if (!hops[n-1].ExtensionCount++) hops[n-1].Extensions = item;
            } else {
                hops[n++] = (xhttpforwardedvalue){p[0], p[1], p[2], p[3], NULL, 0, row->flags};
            }
        }
    }
    return rows;
}

static int writeList(XL6XhttpListWriter* self, bool single, size_t index,
                     void* output, size_t capacity, size_t* size)
{
    LocalList small;
    *size = 0;
    if (single && index >= self->count) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    void* data = project(self, &small);
    if (!data) return 0;
    bool ok;
    if (self->kind == LIST_LINK) {
        ok = single ? xrtHttpLinkElementWrite((xhttplinkvalue*)data + index, output, capacity, size)
                    : xrtHttpLinkWrite(data, self->count, output, capacity, size);
    } else if (self->kind == LIST_VIA) {
        ok = single ? xrtHttpViaElementWrite((xhttpviavalue*)data + index, output, capacity, size)
                    : xrtHttpViaWrite(data, self->count, output, capacity, size);
    } else {
        ok = single ? xrtHttpForwardedElementWrite((xhttpforwardedvalue*)data + index, output, capacity, size)
                    : xrtHttpForwardedWrite(data, self->count, output, capacity, size);
    }
    if (!ok && output && *size > capacity && xrtErrorKind(xrtGetError()) == XERR_RANGE) xrtClearError();
    return ok;
}

int xl6ListWriteOne(XL6XhttpListWriter* self, size_t index, void* output, size_t capacity, size_t* size)
{
    return writeList(self, true, index, output, capacity, size);
}

int xl6ListWrite(XL6XhttpListWriter* self, void* output, size_t capacity, size_t* size)
{
    return writeList(self, false, 0, output, capacity, size);
}

int xl6ListBuild(XL6XhttpListWriter* self, char** output, size_t* size)
{
    LocalList small;
    *size = 0;
    *output = NULL;
    void* data = project(self, &small);
    if (!data) return -1;
    if (self->kind == LIST_LINK) *output = xrtHttpLinkBuild(data, self->count, size);
    else if (self->kind == LIST_VIA) *output = xrtHttpViaBuild(data, self->count, size);
    else *output = xrtHttpForwardedBuild(data, self->count, size);
    return *output ? 0 : -1;
}
