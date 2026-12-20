#ifndef XLANG_XHTTP_STRUCTURED_H
#define XLANG_XHTTP_STRUCTURED_H

#include "xlang_xhttp_headers.h"

/* Source and name addresses are part of XRT cursor identity. Neither
 * a transient xlang string nor the caller's mutable headers are retained. */
typedef struct XL6XhttpStructuredReader XL6XhttpStructuredReader;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpStructuredReaderPolicy;

int xl6SfOpen(xbytesview, XL6XhttpStructuredReader**);
int xl6SfFields(const xhttpheaders*, xbytesview, XL6XhttpStructuredReader**);
void xl6SfDrop(XL6XhttpStructuredReader*);
void xl6SfRewind(XL6XhttpStructuredReader*);
int xl6SfBareNext(XL6XhttpStructuredReader*);
int xl6SfItem(XL6XhttpStructuredReader*);
int xl6SfInnerNext(XL6XhttpStructuredReader*);
int xl6SfListNext(XL6XhttpStructuredReader*);
int xl6SfDictionaryNext(XL6XhttpStructuredReader*);
int xl6SfMapNext(XL6XhttpStructuredReader*);
int xl6SfCount(const XL6XhttpStructuredReader*, size_t*);
int xl6SfAt(XL6XhttpStructuredReader*, size_t);
int xl6SfFind(XL6XhttpStructuredReader*, xbytesview);
int xl6SfParameterNext(XL6XhttpStructuredReader*);
int xl6SfParameterCount(const XL6XhttpStructuredReader*, size_t*);
int xl6SfParameterAt(XL6XhttpStructuredReader*, size_t);
int xl6SfParameterFind(XL6XhttpStructuredReader*, xbytesview);
unsigned xl6SfKind(const XL6XhttpStructuredReader*);
unsigned xl6SfType(const XL6XhttpStructuredReader*);
int64 xl6SfNumber(const XL6XhttpStructuredReader*);
xbytesview xl6SfKey(const XL6XhttpStructuredReader*);
xbytesview xl6SfEncoded(const XL6XhttpStructuredReader*);
xbytesview xl6SfParameters(const XL6XhttpStructuredReader*);
xbytesview xl6SfInner(const XL6XhttpStructuredReader*);
int xl6SfDecode(const XL6XhttpStructuredReader*, void*, size_t, size_t*);

static inline bool xl6SfKeyValid(xbytesview value)
{
    xerror* saved = xrtTakeError();
    bool ok = xrtHttpStructuredKeyValid(xl6XhttpBytesAsTextView(value));
    xrtSetErrorTake(saved);
    return ok;
}

static inline bool xl6SfTokenValid(xbytesview value)
{
    xerror* saved = xrtTakeError();
    bool ok = xrtHttpStructuredTokenValid(xl6XhttpBytesAsTextView(value));
    xrtSetErrorTake(saved);
    return ok;
}

static inline bool xl6SfInnerValid(xbytesview value)
{
    xerror* saved = xrtTakeError();
    bool ok = xrtHttpStructuredInnerValid(xl6XhttpBytesAsTextView(value));
    xrtSetErrorTake(saved);
    return ok;
}

static inline bool xl6SfListValid(xbytesview value)
{
    xerror* saved = xrtTakeError();
    bool ok = xrtHttpStructuredListValid(xl6XhttpBytesAsTextView(value));
    xrtSetErrorTake(saved);
    return ok;
}

static inline bool xl6SfDictionaryValid(xbytesview value)
{
    xerror* saved = xrtTakeError();
    bool ok = xrtHttpStructuredDictionaryValid(xl6XhttpBytesAsTextView(value));
    xrtSetErrorTake(saved);
    return ok;
}

typedef struct XL6XhttpStructuredWriter XL6XhttpStructuredWriter;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpStructuredWriterPolicy;

int xl6SfCreate(XL6XhttpStructuredWriter**);
void xl6SfDestroy(XL6XhttpStructuredWriter*);
void xl6SfClear(XL6XhttpStructuredWriter*);
bool xl6SfAdd(XL6XhttpStructuredWriter*, unsigned, int64, xbytesview, xbytesview);
bool xl6SfBegin(XL6XhttpStructuredWriter*, xbytesview);
bool xl6SfEnd(XL6XhttpStructuredWriter*);
bool xl6SfParameter(XL6XhttpStructuredWriter*, xbytesview, unsigned, int64, xbytesview);
int xl6SfWriteBare(XL6XhttpStructuredWriter*, void*, size_t, size_t*);
int xl6SfWriteItem(XL6XhttpStructuredWriter*, void*, size_t, size_t*);
int xl6SfWriteList(XL6XhttpStructuredWriter*, void*, size_t, size_t*);
int xl6SfWriteDictionary(XL6XhttpStructuredWriter*, void*, size_t, size_t*);
int xl6SfWriteCacheStatus(XL6XhttpStructuredWriter*, void*, size_t, size_t*);
int xl6SfWriteProxyStatus(XL6XhttpStructuredWriter*, void*, size_t, size_t*);

int xl6SfCacheNext(XL6XhttpStructuredReader*);
int xl6SfProxyNext(XL6XhttpStructuredReader*);
int xl6SfStatusPart(const XL6XhttpStructuredReader*, unsigned, unsigned*, xbytesview*);
unsigned xl6SfFlags(const XL6XhttpStructuredReader*);
unsigned xl6SfInvalidFlags(const XL6XhttpStructuredReader*);
unsigned xl6SfIssues(const XL6XhttpStructuredReader*);
unsigned xl6SfHit(const XL6XhttpStructuredReader*);
unsigned xl6SfStored(const XL6XhttpStructuredReader*);
unsigned xl6SfCollapsed(const XL6XhttpStructuredReader*);
int64 xl6SfTtl(const XL6XhttpStructuredReader*);
int64 xl6SfForwardStatus(const XL6XhttpStructuredReader*);
int64 xl6SfReceivedStatus(const XL6XhttpStructuredReader*);
int xl6SfAliasNext(XL6XhttpStructuredReader*, int*, xbytesview*);

static inline bool xl6SfCacheValid(xbytesview text)
{
    xerror* saved = xrtTakeError();
    bool ok = xrtHttpCacheStatusValid(xl6XhttpBytesAsTextView(text));
    xrtSetErrorTake(saved);
    return ok;
}

static inline bool xl6SfProxyValid(xbytesview text)
{
    xerror* saved = xrtTakeError();
    bool ok = xrtHttpProxyStatusValid(xl6XhttpBytesAsTextView(text));
    xrtSetErrorTake(saved);
    return ok;
}

static inline bool xl6SfAliasesValid(xbytesview text)
{
    xerror* saved = xrtTakeError();
    bool ok = xrtHttpProxyAliasesValid(xl6XhttpBytesAsTextView(text));
    xrtSetErrorTake(saved);
    return ok;
}

static inline int xl6SfAliasRead(xbytesview text, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    if (xrtHttpProxyAliasRead(xl6XhttpBytesAsTextView(text), output, capacity, size)) return 1;
    if (!output || *size <= capacity || xrtErrorKind(xrtGetError()) != XERR_RANGE) return 0;
    xrtClearError();
    return 0;
}

static inline int xl6SfAliasWrite(xbytesview text, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    if (xrtHttpProxyAliasWrite(xl6XhttpBytesAsTextView(text), output, capacity, size)) return 1;
    if (!output || *size <= capacity || xrtErrorKind(xrtGetError()) != XERR_RANGE) return 0;
    xrtClearError();
    return 0;
}

static inline int xl6SfAliasesWrite(const xstrview* names, size_t count, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    if (xrtHttpProxyAliasesWrite(names, count, output, capacity, size)) return 1;
    if (!output || *size <= capacity || xrtErrorKind(xrtGetError()) != XERR_RANGE) return 0;
    xrtClearError();
    return 0;
}

static inline int xl6SfAliasesBuild(const xstrview* names, size_t count, char** output, size_t* size)
{
    *output = xrtHttpProxyAliasesBuild(names, count, size);
    return *output ? 0 : -1;
}

int xl6SfDigestNext(XL6XhttpStructuredReader*);
int xl6SfPreferenceNext(XL6XhttpStructuredReader*);
int xl6SfVerify(const XL6XhttpStructuredReader*, xbytesview);

static inline bool xl6SfDigestValid(xbytesview text)
{
    xerror* saved = xrtTakeError();
    bool ok = xrtHttpDigestValid(xl6XhttpBytesAsTextView(text));
    xrtSetErrorTake(saved);
    return ok;
}

static inline bool xl6SfPreferenceValid(xbytesview text)
{
    xerror* saved = xrtTakeError();
    bool ok = xrtHttpDigestPreferenceValid(xl6XhttpBytesAsTextView(text));
    xrtSetErrorTake(saved);
    return ok;
}

static inline int xl6SfDigestWrite(xbytesview name, xbytesview digest, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    if (xrtHttpDigestWrite(xl6XhttpBytesAsTextView(name), digest, output, capacity, size)) return 1;
    if (output && *size > capacity && xrtErrorKind(xrtGetError()) == XERR_RANGE) xrtClearError();
    return 0;
}

static inline int xl6SfDigestPreferenceWrite(xbytesview name, uint8 weight, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    if (xrtHttpDigestPreferenceWrite(xl6XhttpBytesAsTextView(name), weight, output, capacity, size)) return 1;
    if (output && *size > capacity && xrtErrorKind(xrtGetError()) == XERR_RANGE) xrtClearError();
    return 0;
}

static inline int xl6SfDigestSha256Write(xbytesview input, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    if (xrtHttpDigestSha256Write(input.Data, input.Size, output, capacity, size)) return 1;
    if (output && *size > capacity && xrtErrorKind(xrtGetError()) == XERR_RANGE) xrtClearError();
    return 0;
}

static inline int xl6SfDigestSha512Write(xbytesview input, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    if (xrtHttpDigestSha512Write(input.Data, input.Size, output, capacity, size)) return 1;
    if (output && *size > capacity && xrtErrorKind(xrtGetError()) == XERR_RANGE) xrtClearError();
    return 0;
}

#endif
