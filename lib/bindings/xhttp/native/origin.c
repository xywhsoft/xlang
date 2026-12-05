#include "xlang_xhttp_origin.h"
#include <string.h>

typedef struct XL6XhttpOwnedOrigin {
    xhttporigin value;
    char* replacement;
    char storage[];
} XL6XhttpOwnedOrigin;

struct XL6XhttpOriginCursor {
    xhttporigincursor cursor;
    xstrview wire;
    char storage[];
};

static bool originStorageSize(const xhttporigin* origin, size_t* size)
{
    if (origin->Text.Data != NULL) {
        *size = origin->Text.Size;
        return true;
    }
    if (origin->Url.Scheme.Size > SIZE_MAX - origin->Url.Authority.Size) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    *size = origin->Url.Scheme.Size + origin->Url.Authority.Size;
    return true;
}

static xstrview rebaseOriginView(xstrview value, xstrview original, const char* copy)
{
    if (value.Size == 0) return (xstrview){value.Data == NULL ? NULL : "", 0};
    // Nonempty origin components from the native parser borrow the source slice.
    return (xstrview){copy + (size_t)((uintptr_t)value.Data - (uintptr_t)original.Data), value.Size};
}

static xhttporigin copyOrigin(const xhttporigin* source, char* storage)
{
    xhttporigin copy = *source;
    if (source->Text.Data != NULL) {
        memcpy(storage, source->Text.Data, source->Text.Size);
        copy.Text.Data = storage;
        copy.Url.Scheme = rebaseOriginView(source->Url.Scheme, source->Text, storage);
        copy.Url.Authority = rebaseOriginView(source->Url.Authority, source->Text, storage);
    } else if (source->Url.Scheme.Size != 0) {
        memcpy(storage, source->Url.Scheme.Data, source->Url.Scheme.Size);
        copy.Url.Scheme.Data = storage;
        storage += source->Url.Scheme.Size;
        memcpy(storage, source->Url.Authority.Data, source->Url.Authority.Size);
        copy.Url.Authority.Data = storage;
    }
    copy.Url.Host = rebaseOriginView(source->Url.Host, source->Url.Authority, copy.Url.Authority.Data);
    copy.Url.PortText = rebaseOriginView(source->Url.PortText, source->Url.Authority, copy.Url.Authority.Data);
    // These empty views cannot become borrowed references into the original URL or field.
    copy.Url.UserInfo = (xstrview){0};
    copy.Url.Path = (xstrview){0};
    copy.Url.Query = (xstrview){0};
    copy.Url.Fragment = (xstrview){0};
    return copy;
}

static int ownOrigin(const xhttporigin* source, xhttporigin** output)
{
    size_t size;
    if (!originStorageSize(source, &size)) return -1;
    if (size > SIZE_MAX - sizeof(XL6XhttpOwnedOrigin)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6XhttpOwnedOrigin* owner = xrtMalloc(sizeof(*owner) + size);
    if (!owner) return -1;
    owner->value = copyOrigin(source, owner->storage);
    owner->replacement = NULL;
    *output = &owner->value;
    return 0;
}

int xl6XhttpOriginParse(xbytesview text, xhttporigin** output)
{
    *output = NULL;
    xhttporigin source;
    if (!xrtHttpOriginParse(xl6XhttpBytesAsTextView(text), &source)) return -1;
    return ownOrigin(&source, output);
}

int xl6XhttpOriginNull(xhttporigin** output)
{
    *output = NULL;
    xhttporigin source;
    xrtHttpOriginNull(&source);
    return ownOrigin(&source, output);
}

int xl6XhttpOriginFromUrl(const xurl* url, xhttporigin** output)
{
    *output = NULL;
    xhttporigin source;
    if (!xrtHttpOriginFromUrl(url, &source)) return -1;
    return ownOrigin(&source, output);
}

int xl6XhttpOriginFromHeaders(const xhttpheaders* headers, xhttporigin** output)
{
    *output = NULL;
    xhttporigin source;
    xhttpnext status = xrtHttpOriginFields(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), &source);
    if (status == XHTTP_NEXT_ERROR) return -1;
    return status == XHTTP_NEXT_END ? 0 : ownOrigin(&source, output);
}

void xl6XhttpOriginDrop(xhttporigin* origin)
{
    if (origin) {
        XL6XhttpOwnedOrigin* owner = (XL6XhttpOwnedOrigin*)origin;
        xrtFree(owner->replacement);
        xrtFree(owner);
    }
}

int xl6XhttpOriginCursorOpen(xbytesview text, XL6XhttpOriginCursor** output)
{
    *output = NULL;
    if (text.Size > SIZE_MAX - sizeof(XL6XhttpOriginCursor)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6XhttpOriginCursor* owner = xrtMalloc(sizeof(*owner) + text.Size);
    if (!owner) return -1;
    if (text.Size != 0) memcpy(owner->storage, text.Data, text.Size);
    owner->wire = (xstrview){owner->storage, text.Size};
    xrtHttpOriginCursorInit(&owner->cursor);
    *output = owner;
    return 0;
}

void xl6XhttpOriginNext(XL6XhttpOriginCursor* owner, xhttporigin* output, int* status)
{
    xhttporigincursor next = owner->cursor;
    xhttporigin source;
    *status = xrtHttpOriginNext(owner->wire, &next, &source);
    if (*status == XHTTP_NEXT_END) owner->cursor = next;
    if (*status != XHTTP_NEXT_ITEM) return;

    // The native iterator's source always includes the complete wire element.
    char* replacement = xrtMalloc(source.Text.Size);
    if (!replacement) {
        *status = XHTTP_NEXT_ERROR;
        return;
    }
    XL6XhttpOwnedOrigin* destination = (XL6XhttpOwnedOrigin*)output;
    char* previous = destination->replacement;
    destination->value = copyOrigin(&source, replacement);
    destination->replacement = replacement;
    owner->cursor = next;
    xrtFree(previous);
}

void xl6XhttpOriginCursorDrop(XL6XhttpOriginCursor* cursor)
{
    xrtFree(cursor);
}

static bool destroyOrigin(void* origin)
{
    xl6XhttpOriginDrop(origin);
    return true;
}

static bool destroyOriginCursor(void* cursor)
{
    xl6XhttpOriginCursorDrop(cursor);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpOriginPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.origin", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyOrigin
};

const XL6_ForeignViewDescriptorV1 xl6XhttpOriginCursorPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.origin-cursor", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyOriginCursor
};

enum { OriginStackCount = 8 };

static xhttporigin* originArray(xhttporigin* const* input, size_t count, xhttporigin* stack)
{
    if (count > SIZE_MAX / sizeof(xhttporigin)) {
        xrtSetErrorKind(XERR_RANGE);
        return NULL;
    }
    xhttporigin* values = count <= OriginStackCount ? stack : xrtMalloc(count * sizeof(*values));
    if (!values) return NULL;
    for (size_t index = 0; index < count; ++index) values[index] = *input[index];
    return values;
}

int xl6XhttpOriginListWrite(xhttporigin* const* input, size_t count, void* output, size_t capacity, size_t* size)
{
    xhttporigin stack[OriginStackCount];
    xhttporigin* values = originArray(input, count, stack);
    if (!values) return 0;
    bool written = xrtHttpOriginListWrite(values, count, output, capacity, size);
    if (values != stack) xrtFree(values);
    return written;
}

int xl6XhttpOriginListBuild(xhttporigin* const* input, size_t count, char** output, size_t* size)
{
    *output = NULL;
    xhttporigin stack[OriginStackCount];
    xhttporigin* values = originArray(input, count, stack);
    if (!values) return -1;
    *output = xrtHttpOriginBuild(values, count, size);
    if (values != stack) xrtFree(values);
    return *output != NULL ? 0 : -1;
}
