#ifndef XLANG_XHTTP_ORIGIN_H
#define XLANG_XHTTP_ORIGIN_H

#include "xlang_xhttp_headers.h"

typedef struct XL6XhttpOriginCursor XL6XhttpOriginCursor;

extern const XL6_ForeignViewDescriptorV1 xl6XhttpOriginPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpOriginCursorPolicy;

void xl6XhttpOriginDrop(xhttporigin* origin);
void xl6XhttpOriginCursorDrop(XL6XhttpOriginCursor* cursor);
int xl6XhttpOriginParse(xbytesview text, xhttporigin** output);
int xl6XhttpOriginNull(xhttporigin** output);
int xl6XhttpOriginFromUrl(const xurl* url, xhttporigin** output);
int xl6XhttpOriginFromHeaders(const xhttpheaders* headers, xhttporigin** output);
int xl6XhttpOriginCursorOpen(xbytesview text, XL6XhttpOriginCursor** output);
void xl6XhttpOriginNext(XL6XhttpOriginCursor* cursor, xhttporigin* output, int* status);
int xl6XhttpOriginListWrite(xhttporigin* const* values, size_t count, void* output, size_t capacity, size_t* size);
int xl6XhttpOriginListBuild(xhttporigin* const* values, size_t count, char** output, size_t* size);

static inline void xl6XhttpOriginValid(xbytesview wire, bool* valid)
{
    *valid = xrtHttpOriginValid(xl6XhttpBytesAsTextView(wire));
}

static inline void xl6XhttpOriginSame(const xhttporigin* left, const xhttporigin* right, bool* same)
{
    *same = xrtHttpOriginSame(left, right);
}

static inline xbytesview xl6XhttpOriginText(const xhttporigin* origin)
{
    return (xbytesview){(const uint8*)origin->Text.Data, origin->Text.Size};
}

static inline xbytesview xl6XhttpOriginScheme(const xhttporigin* origin) { return xl6XhttpPresentBytes(origin->Url.Scheme); }
static inline xbytesview xl6XhttpOriginHost(const xhttporigin* origin) { return xl6XhttpPresentBytes(origin->Url.Host); }
static inline xbytesview xl6XhttpOriginAuthority(const xhttporigin* origin) { return xl6XhttpPresentBytes(origin->Url.Authority); }
static inline xbytesview xl6XhttpOriginPortText(const xhttporigin* origin) { return xl6XhttpPresentBytes(origin->Url.PortText); }
static inline uint32 xl6XhttpOriginUrlFlags(const xhttporigin* origin) { return origin->Url.Flags; }
static inline uint16 xl6XhttpOriginPort(const xhttporigin* origin) { return origin->Url.Port; }

static inline int xl6XhttpOriginWrite(const xhttporigin* origin, void* output, size_t capacity, size_t* size)
{
    return xrtHttpOriginWrite(origin, output, capacity, size);
}

static inline int xl6XhttpOriginBuild(const xhttporigin* origin, char** output, size_t* size)
{
    *output = xrtHttpOriginBuild(origin, 1, size);
    return *output != NULL ? 0 : -1;
}

static inline bool xl6XhttpOriginTupleSame(const xhttporigin* left, const xhttporigin* right)
{
    /* Owned origins were validated on construction. Opaque null has no tuple. */
    return !((left->Flags | right->Flags) & XHTTP_ORIGIN_NULL) &&
           xrtHttpBridgeOriginTupleSame(left, right);
}

#endif
