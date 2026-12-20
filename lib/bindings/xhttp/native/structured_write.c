#include "xlang_xhttp_structured.h"
#include "xlang_xhttp_staging.h"

/* Keep only lengths between calls. Expanding either array cannot stale
 * a view. Native descriptors exist for just the synchronous write. */
enum { SF_ROOT, SF_GROUP, SF_CHILD, SF_PARAM, SF_OUTER };
enum { SF_SMALL = 8, SF_BYTES = 128 };

typedef struct {
    unsigned kind;
    unsigned type;
    int64 number;
    size_t keySize;
    size_t dataSize;
} SfNode;

typedef union {
    xhttpstructuredmembervalue members[SF_SMALL];
    xhttpstructureddictionaryentry entries[SF_SMALL];
} SfRoots;

struct XL6XhttpStructuredWriter {
    SfNode local[SF_SMALL];
    char storage[SF_BYTES];
    SfNode* nodes;
    char* bytes;
    size_t count, capacity;
    size_t size, byteCapacity;
    bool inside;
    bool keyed;
    bool outer;
    /* Reused for writes larger than the stack buffers. */
    void* scratch;
    size_t scratchSize;
};

void xl6SfDestroy(XL6XhttpStructuredWriter* self)
{
    if (!self) return;
    if (self->nodes != self->local) xrtFree(self->nodes);
    if (self->bytes != self->storage) xrtFree(self->bytes);
    if (self->scratch) xrtFree(self->scratch);
    xrtFree(self);
}

static bool destroyWriter(void* raw)
{
    xl6SfDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpStructuredWriterPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.structured.writer",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyWriter
};

int xl6SfCreate(XL6XhttpStructuredWriter** output)
{
    XL6XhttpStructuredWriter* self = xrtCalloc(1, sizeof(*self));
    *output = self;
    if (!self) return -1;
    self->nodes = self->local;
    self->capacity = SF_SMALL;
    self->bytes = self->storage;
    self->byteCapacity = SF_BYTES;
    return 0;
}

void xl6SfClear(XL6XhttpStructuredWriter* self)
{
    self->size = self->count = 0;
    self->inside = self->keyed = self->outer = false;
}

static bool invalid(void)
{
    xrtSetErrorKind(XERR_ARGUMENT);
    return false;
}

static bool tooLarge(void)
{
    xrtSetErrorKind(XERR_RANGE);
    return false;
}

static bool addNode(XL6XhttpStructuredWriter* self, unsigned kind, unsigned type, int64 number,
                    xbytesview data, xbytesview key)
{
    if (kind != SF_GROUP && (type < XHTTP_STRUCTURED_INTEGER || type > XHTTP_STRUCTURED_DISPLAY))
        return invalid();
    if (key.Size > SIZE_MAX - self->size || data.Size > SIZE_MAX - self->size - key.Size)
        return tooLarge();
    size_t size = self->size + key.Size + data.Size;
    SfNode* nodes = xl6XhttpGrow(self->nodes, self->local, self->count, self->count + 1,
                                 sizeof(*nodes), &self->capacity);
    if (!nodes) return false;
    self->nodes = nodes;
    char* bytes = xl6XhttpGrow(self->bytes, self->storage, self->size, size, 1, &self->byteCapacity);
    if (!bytes) return false;
    self->bytes = bytes;
    if (key.Size) memcpy(self->bytes + self->size, key.Data, key.Size);
    if (data.Size) memcpy(self->bytes + self->size + key.Size, data.Data, data.Size);
    self->nodes[self->count++] = (SfNode){kind, type, number, key.Size, data.Size};
    self->size = size;
    return true;
}

bool xl6SfAdd(XL6XhttpStructuredWriter* self, unsigned type, int64 number, xbytesview data, xbytesview key)
{
    if (self->inside ? key.Size != 0 : self->count && self->keyed != (key.Size != 0)) return invalid();
    if (!addNode(self, self->inside ? SF_CHILD : SF_ROOT, type, number, data, key)) return false;
    if (!self->inside) self->keyed = key.Size != 0;
    self->outer = false;
    return true;
}

bool xl6SfBegin(XL6XhttpStructuredWriter* self, xbytesview key)
{
    if (self->inside || (self->count && self->keyed != (key.Size != 0))) return invalid();
    if (!addNode(self, SF_GROUP, 0, 0, (xbytesview){0}, key)) return false;
    self->inside = true;
    self->keyed = key.Size != 0;
    self->outer = false;
    return true;
}

bool xl6SfEnd(XL6XhttpStructuredWriter* self)
{
    if (!self->inside) return invalid();
    self->inside = false;
    self->outer = true;
    return true;
}

bool xl6SfParameter(XL6XhttpStructuredWriter* self, xbytesview key, unsigned type, int64 number, xbytesview data)
{
    if (!self->count || !key.Size || (self->inside && self->nodes[self->count - 1].kind == SF_GROUP))
        return invalid();
    return addNode(self, self->outer ? SF_OUTER : SF_PARAM, type, number, data, key);
}

enum { SF_WRITE_BARE, SF_WRITE_ITEM, SF_WRITE_LIST, SF_WRITE_DICTIONARY, SF_WRITE_CACHE, SF_WRITE_PROXY };

static int writeField(XL6XhttpStructuredWriter* self, unsigned target, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    if (self->inside || (self->count && self->keyed != (target == SF_WRITE_DICTIONARY)))
        return invalid();
    bool single = target != SF_WRITE_LIST && target != SF_WRITE_DICTIONARY;
    if (single && (!self->count || self->nodes[0].kind != SF_ROOT)) return invalid();

    SfRoots roots = {0};
    xhttpstructureditemvalue smallItems[SF_SMALL] = {0};
    xhttpstructuredparameterentry smallParams[SF_SMALL] = {0};
    xhttpstructureddictionaryentry* entries = roots.entries;
    xhttpstructuredmembervalue* members = roots.members;
    xhttpstructureditemvalue* children = smallItems;
    xhttpstructuredparameterentry* params = smallParams;
    if (self->count > SF_SMALL) {
        /* Native arrays all use the same alignment (views and int64 values).
         * Each node contributes exactly one record to the temporary arrays. */
        size_t nRoots = 0, nChildren = 0;
        for (size_t i = 0; i < self->count; ++i) {
            unsigned kind = self->nodes[i].kind;
            if (kind == SF_CHILD) ++nChildren;
            else if (kind == SF_ROOT || kind == SF_GROUP) ++nRoots;
        }
        if (self->count > SIZE_MAX / sizeof(*entries)) return tooLarge();
        size_t rootBytes = nRoots * (self->keyed ? sizeof(*entries) : sizeof(*members));
        size_t childBytes = nChildren * sizeof(*children);
        size_t needed = rootBytes + childBytes + (self->count - nRoots - nChildren) * sizeof(*params);
        if (!xl6XhttpScratch(&self->scratch, &self->scratchSize, needed)) return 0;
        entries = self->scratch;
        members = self->scratch;
        children = (xhttpstructureditemvalue*)((char*)self->scratch + rootBytes);
        params = (xhttpstructuredparameterentry*)((char*)self->scratch + rootBytes + childBytes);
    }

    size_t count = 0, inner = 0, total = 0;
    const char* next = self->bytes;
    xhttpstructuredmembervalue* member = NULL;
    xhttpstructureditemvalue* item = NULL;
    for (size_t i = 0; i < self->count; ++i) {
        const SfNode* node = &self->nodes[i];
        xstrview key = {next, node->keySize};
        xhttpstructuredvalue value = {(xhttpstructuredtype)node->type, node->number,
            {next + node->keySize, node->dataSize}};
        next += node->keySize + node->dataSize;
        switch (node->kind) {
        case SF_ROOT:
        case SF_GROUP:
            if (self->keyed) {
                entries[count].Key = key;
                member = &entries[count].Member;
            } else {
                member = &members[count];
            }
            ++count;
            if (node->kind == SF_GROUP) {
                member->Kind = XHTTP_STRUCTURED_MEMBER_INNER_LIST;
            } else {
                member->Kind = XHTTP_STRUCTURED_MEMBER_ITEM;
                item = &member->Item;
                item->Bare = value;
            }
            break;
        case SF_CHILD:
            item = &children[inner++];
            if (!member->InnerCount++) member->Inner = item;
            item->Bare = value;
            break;
        case SF_OUTER:
            if (!member->ParameterCount++) member->Parameters = &params[total];
            params[total++] = (xhttpstructuredparameterentry){key, value};
            break;
        case SF_PARAM:
            if (!item->ParameterCount++) item->Parameters = &params[total];
            params[total++] = (xhttpstructuredparameterentry){key, value};
            break;
        }
    }
    if (single && count != 1) return invalid();
    bool ok;
    switch (target) {
    case SF_WRITE_BARE:
        if (item->ParameterCount) return invalid();
        ok = xrtHttpStructuredBareWrite(&item->Bare, output, capacity, size);
        break;
    case SF_WRITE_ITEM:
        ok = xrtHttpStructuredItemWrite(item, output, capacity, size);
        break;
    case SF_WRITE_LIST:
        ok = xrtHttpStructuredListWrite(members, count, output, capacity, size);
        break;
    case SF_WRITE_DICTIONARY:
        ok = xrtHttpStructuredDictionaryWrite(entries, count, output, capacity, size);
        break;
    case SF_WRITE_CACHE:
        ok = xrtHttpCacheStatusWrite(item, output, capacity, size);
        break;
    case SF_WRITE_PROXY:
        ok = xrtHttpProxyStatusWrite(item, output, capacity, size);
        break;
    default:
        return invalid();
    }
    if (!ok && output && *size > capacity && xrtErrorKind(xrtGetError()) == XERR_RANGE) xrtClearError();
    return ok;
}

int xl6SfWriteBare(XL6XhttpStructuredWriter* self, void* output, size_t capacity, size_t* size)
{
    return writeField(self, SF_WRITE_BARE, output, capacity, size);
}

int xl6SfWriteItem(XL6XhttpStructuredWriter* self, void* output, size_t capacity, size_t* size)
{
    return writeField(self, SF_WRITE_ITEM, output, capacity, size);
}

int xl6SfWriteList(XL6XhttpStructuredWriter* self, void* output, size_t capacity, size_t* size)
{
    return writeField(self, SF_WRITE_LIST, output, capacity, size);
}

int xl6SfWriteDictionary(XL6XhttpStructuredWriter* self, void* output, size_t capacity, size_t* size)
{
    return writeField(self, SF_WRITE_DICTIONARY, output, capacity, size);
}

int xl6SfWriteCacheStatus(XL6XhttpStructuredWriter* self, void* output, size_t capacity, size_t* size)
{
    return writeField(self, SF_WRITE_CACHE, output, capacity, size);
}

int xl6SfWriteProxyStatus(XL6XhttpStructuredWriter* self, void* output, size_t capacity, size_t* size)
{
    return writeField(self, SF_WRITE_PROXY, output, capacity, size);
}
