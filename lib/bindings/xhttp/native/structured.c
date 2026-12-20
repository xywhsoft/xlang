#include "xlang_xhttp_structured.h"
#include <string.h>

struct XL6XhttpStructuredReader {
    xhttpheaders* headers;
    xstrview input;
    size_t offset;
    unsigned mode;
    xhttpstructuredfieldcursor field;
    xhttpstructuredmapcursor map;
    xhttpstructureddictionarymember current;
    unsigned status;
    union {
        xhttpdigest digest;
        xhttpcachestatus cache;
        xhttpproxystatus proxy;
    } value;
    union {
        xhttpcachestatuscursor cache;
        xhttpcachestatusfieldcursor caches;
        xhttpproxystatuscursor proxy;
        xhttpproxystatusfieldcursor proxies;
        xhttpproxyaliascursor alias;
        xhttpdigestcursor digest;
    } cursor;
    char storage[];
};

enum { SF_BARE = 1, SF_PARAMETER, SF_INNER, SF_LIST, SF_DICTIONARY, SF_MAP, SF_CACHE, SF_PROXY, SF_ALIAS, SF_DIGEST, SF_PREFERENCE };

void xl6SfDrop(XL6XhttpStructuredReader* self)
{
    if (!self) return;
    if (self->headers) xrtHttpHeadersDestroy(self->headers);
    xrtFree(self);
}

static bool destroyReader(void* raw)
{
    xl6SfDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpStructuredReaderPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.structured.reader",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyReader
};

void xl6SfRewind(XL6XhttpStructuredReader* self)
{
    self->offset = 0;
    self->mode = 0;
    self->status = 0;
    self->current = (xhttpstructureddictionarymember){0};
    xrtHttpStructuredFieldCursorInit(&self->field);
    xrtHttpStructuredMapCursorInit(&self->map);
}

static int makeReader(xbytesview input, const xhttpheaders* fields, XL6XhttpStructuredReader** output)
{
    *output = NULL;
    if (input.Size > SIZE_MAX - sizeof(XL6XhttpStructuredReader)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6XhttpStructuredReader* self = xrtMalloc(sizeof(*self) + input.Size);
    if (!self) return -1;
    self->headers = fields ? xrtHttpHeadersClone(fields) : NULL;
    if (fields && !self->headers) {
        xrtFree(self);
        return -1;
    }
    if (input.Size) memcpy(self->storage, input.Data, input.Size);
    self->input = (xstrview){self->storage, input.Size};
    xl6SfRewind(self);
    *output = self;
    return 0;
}

int xl6SfOpen(xbytesview value, XL6XhttpStructuredReader** output)
{
    return makeReader(value, NULL, output);
}

int xl6SfFields(const xhttpheaders* fields, xbytesview name, XL6XhttpStructuredReader** output)
{
    return makeReader(name, fields, output);
}

static int wrongSource(XL6XhttpStructuredReader* self)
{
    self->status = 0;
    self->current = (xhttpstructureddictionarymember){0};
    xrtSetErrorKind(XERR_STATE);
    return XHTTP_NEXT_ERROR;
}

/* A cursor may be continued only with the same grammar. Random lookup
 * replaces the published member without changing the sequential cursor. */
static bool enter(XL6XhttpStructuredReader* self, unsigned mode)
{
    if ((self->mode && self->mode != mode) || (self->headers && mode < SF_LIST)) return false;
    self->mode = mode;
    return true;
}

static int publish(XL6XhttpStructuredReader* self, xhttpnext state, xhttpstructureddictionarymember entry)
{
    self->status = 0;
    self->current = state == XHTTP_NEXT_ITEM ? entry : (xhttpstructureddictionarymember){0};
    return state;
}

static int publishItem(XL6XhttpStructuredReader* self, xhttpnext state, xstrview key, xhttpstructureditem item)
{
    xhttpstructureddictionarymember entry = {0};
    entry.Key = key;
    entry.Member.Kind = XHTTP_STRUCTURED_MEMBER_ITEM;
    entry.Member.Bare = item.Bare;
    entry.Member.Parameters = item.Parameters;
    return publish(self, state, entry);
}

int xl6SfBareNext(XL6XhttpStructuredReader* self)
{
    if (!enter(self, SF_BARE)) return wrongSource(self);
    xhttpstructureditem item = {0};
    xhttpnext state = xrtHttpStructuredBareNext(self->input, &self->offset, &item.Bare);
    return publishItem(self, state, (xstrview){0}, item);
}

int xl6SfItem(XL6XhttpStructuredReader* self)
{
    xhttpstructureditem item = {0};
    xhttpnext state;
    if (self->headers)
        state = xrtHttpStructuredItemField(xrtHttpHeadersData(self->headers),
            xrtHttpHeadersCount(self->headers), self->input, &item);
    else
        state = xrtHttpStructuredItemParse(self->input, &item) ? XHTTP_NEXT_ITEM : XHTTP_NEXT_ERROR;
    return publishItem(self, state, (xstrview){0}, item);
}

int xl6SfInnerNext(XL6XhttpStructuredReader* self)
{
    if (!enter(self, SF_INNER)) return wrongSource(self);
    xhttpstructureditem item = {0};
    xhttpnext state = xrtHttpStructuredInnerNext(self->input, &self->offset, &item);
    return publishItem(self, state, (xstrview){0}, item);
}

int xl6SfListNext(XL6XhttpStructuredReader* self)
{
    if (!enter(self, SF_LIST)) return wrongSource(self);
    xhttpstructureddictionarymember entry = {0};
    xhttpnext state = self->headers
        ? xrtHttpStructuredListFieldNext(xrtHttpHeadersData(self->headers),
            xrtHttpHeadersCount(self->headers), self->input, &self->field, &entry.Member)
        : xrtHttpStructuredListNext(self->input, &self->offset, &entry.Member);
    return publish(self, state, entry);
}

int xl6SfDictionaryNext(XL6XhttpStructuredReader* self)
{
    if (!enter(self, SF_DICTIONARY)) return wrongSource(self);
    xhttpstructureddictionarymember entry = {0};
    xhttpnext state = self->headers
        ? xrtHttpStructuredDictionaryFieldNext(xrtHttpHeadersData(self->headers),
            xrtHttpHeadersCount(self->headers), self->input, &self->field, &entry)
        : xrtHttpStructuredDictionaryNext(self->input, &self->offset, &entry);
    return publish(self, state, entry);
}

int xl6SfMapNext(XL6XhttpStructuredReader* self)
{
    if (!enter(self, SF_MAP)) return wrongSource(self);
    xhttpstructureddictionarymember entry = {0};
    xhttpnext state = self->headers
        ? xrtHttpStructuredDictionaryMapFieldNext(xrtHttpHeadersData(self->headers),
            xrtHttpHeadersCount(self->headers), self->input, &self->map, &entry)
        : xrtHttpStructuredDictionaryMapNext(self->input, &self->map, &entry);
    return publish(self, state, entry);
}

int xl6SfCount(const XL6XhttpStructuredReader* self, size_t* count)
{
    *count = self->headers
        ? xrtHttpStructuredDictionaryFieldCount(xrtHttpHeadersData(self->headers),
            xrtHttpHeadersCount(self->headers), self->input)
        : xrtHttpStructuredDictionaryCount(self->input);
    return *count != XRT_NPOS;
}

int xl6SfAt(XL6XhttpStructuredReader* self, size_t index)
{
    xhttpstructureddictionarymember entry = {0};
    xhttpnext state = self->headers
        ? xrtHttpStructuredDictionaryFieldAt(xrtHttpHeadersData(self->headers),
            xrtHttpHeadersCount(self->headers), self->input, index, &entry)
        : xrtHttpStructuredDictionaryAt(self->input, index, &entry);
    return publish(self, state, entry);
}

int xl6SfFind(XL6XhttpStructuredReader* self, xbytesview key)
{
    xhttpstructureddictionarymember entry = {0};
    xstrview name = xl6XhttpBytesAsTextView(key);
    xhttpnext state = self->headers
        ? xrtHttpStructuredDictionaryFieldFind(xrtHttpHeadersData(self->headers),
            xrtHttpHeadersCount(self->headers), self->input, name, &entry)
        : xrtHttpStructuredDictionaryFind(self->input, name, &entry);
    return publish(self, state, entry);
}

static int publishParameter(XL6XhttpStructuredReader* self, xhttpnext state, xhttpstructuredparameter value)
{
    xhttpstructureditem item = {.Bare = value.Value};
    return publishItem(self, state, value.Key, item);
}

int xl6SfParameterNext(XL6XhttpStructuredReader* self)
{
    if (!enter(self, SF_PARAMETER)) return wrongSource(self);
    xhttpstructuredparameter value = {0};
    xhttpnext state = xrtHttpStructuredParameterNext(self->input, &self->offset, &value);
    return publishParameter(self, state, value);
}

int xl6SfParameterCount(const XL6XhttpStructuredReader* self, size_t* count)
{
    if (self->headers) {
        *count = 0;
        xrtSetErrorKind(XERR_STATE);
        return 0;
    }
    *count = xrtHttpStructuredParameterCount(self->input);
    return *count != XRT_NPOS;
}

int xl6SfParameterAt(XL6XhttpStructuredReader* self, size_t index)
{
    if (self->headers) return wrongSource(self);
    xhttpstructuredparameter value = {0};
    xhttpnext state = xrtHttpStructuredParameterAt(self->input, index, &value);
    return publishParameter(self, state, value);
}

int xl6SfParameterFind(XL6XhttpStructuredReader* self, xbytesview key)
{
    if (self->headers) return wrongSource(self);
    xhttpstructuredparameter value = {0};
    xhttpnext state = xrtHttpStructuredParameterFind(self->input, xl6XhttpBytesAsTextView(key), &value);
    return publishParameter(self, state, value);
}

unsigned xl6SfKind(const XL6XhttpStructuredReader* self)
{
    return self->current.Member.Kind;
}

unsigned xl6SfType(const XL6XhttpStructuredReader* self)
{
    return self->current.Member.Bare.Type;
}

int64 xl6SfNumber(const XL6XhttpStructuredReader* self)
{
    return self->current.Member.Bare.Number;
}

static xbytesview part(xstrview text)
{
    return (xbytesview){(const uint8*)text.Data, text.Size};
}

xbytesview xl6SfKey(const XL6XhttpStructuredReader* self)
{
    return part(self->current.Key);
}

xbytesview xl6SfEncoded(const XL6XhttpStructuredReader* self)
{
    return part(self->current.Member.Bare.Encoded);
}

xbytesview xl6SfParameters(const XL6XhttpStructuredReader* self)
{
    return part(self->current.Member.Parameters);
}

xbytesview xl6SfInner(const XL6XhttpStructuredReader* self)
{
    return part(self->current.Member.Inner);
}

int xl6SfDecode(const XL6XhttpStructuredReader* self, void* output, size_t capacity, size_t* size)
{
    const xhttpstructuredbare* bare = &self->current.Member.Bare;
    bool ok;
    *size = 0;
    switch (bare->Type) {
    case XHTTP_STRUCTURED_STRING:
        ok = xrtHttpStructuredStringDecode(bare, output, capacity, size);
        break;
    case XHTTP_STRUCTURED_BYTES:
        ok = self->status == SF_DIGEST
            ? xrtHttpDigestRead(&self->value.digest, output, capacity, size)
            : xrtHttpStructuredBytesDecode(bare, output, capacity, size);
        break;
    case XHTTP_STRUCTURED_DISPLAY:
        ok = xrtHttpStructuredDisplayDecode(bare, output, capacity, size);
        break;
    default:
        xrtSetErrorKind(XERR_STATE);
        return 0;
    }
    if (!ok && output && *size > capacity && xrtErrorKind(xrtGetError()) == XERR_RANGE) xrtClearError();
    return ok;
}

int xl6SfCacheNext(XL6XhttpStructuredReader* self)
{
    if (!self->mode) {
        if (self->headers) {
            if (!xrtHttpFieldNameEqual(self->input, (xstrview){"Cache-Status", 12})) return wrongSource(self);
            xrtHttpCacheStatusFieldCursorInit(&self->cursor.caches);
        } else xrtHttpCacheStatusCursorInit(&self->cursor.cache);
    }
    if (!enter(self, SF_CACHE)) return wrongSource(self);
    xhttpcachestatus* result = &self->value.cache;
    xhttpnext state = self->headers
        ? xrtHttpCacheStatusFieldNext(xrtHttpHeadersData(self->headers),
            xrtHttpHeadersCount(self->headers), &self->cursor.caches, result)
        : xrtHttpCacheStatusNext(self->input, &self->cursor.cache, result);
    if (state != XHTTP_NEXT_ITEM) return publish(self, state, (xhttpstructureddictionarymember){0});
    publishItem(self, state, (xstrview){0}, (xhttpstructureditem){result->Cache, result->Parameters});
    self->status = SF_CACHE;
    return state;
}

int xl6SfProxyNext(XL6XhttpStructuredReader* self)
{
    if (!self->mode) {
        if (self->headers) {
            if (!xrtHttpFieldNameEqual(self->input, (xstrview){"Proxy-Status", 12})) return wrongSource(self);
            xrtHttpProxyStatusFieldCursorInit(&self->cursor.proxies);
        } else xrtHttpProxyStatusCursorInit(&self->cursor.proxy);
    }
    if (!enter(self, SF_PROXY)) return wrongSource(self);
    xhttpproxystatus* result = &self->value.proxy;
    xhttpnext state = self->headers
        ? xrtHttpProxyStatusFieldNext(xrtHttpHeadersData(self->headers),
            xrtHttpHeadersCount(self->headers), &self->cursor.proxies, result)
        : xrtHttpProxyStatusNext(self->input, &self->cursor.proxy, result);
    if (state != XHTTP_NEXT_ITEM) return publish(self, state, (xhttpstructureddictionarymember){0});
    publishItem(self, state, (xstrview){0}, (xhttpstructureditem){result->Proxy, result->Parameters});
    self->status = SF_PROXY;
    return state;
}

int xl6SfStatusPart(const XL6XhttpStructuredReader* self, unsigned flag, unsigned* type, xbytesview* data)
{
    const xhttpstructuredbare* partValue = NULL;
    *type = 0;
    *data = (xbytesview){0};
    if (self->status == SF_CACHE) {
        switch (flag) {
        case XHTTP_CACHE_STATUS_HAS_FORWARD: partValue = &self->value.cache.Forward; break;
        case XHTTP_CACHE_STATUS_HAS_KEY: partValue = &self->value.cache.Key; break;
        case XHTTP_CACHE_STATUS_HAS_DETAIL: partValue = &self->value.cache.Detail; break;
        }
    } else if (self->status == SF_PROXY) {
        switch (flag) {
        case XHTTP_PROXY_STATUS_HAS_ERROR: partValue = &self->value.proxy.Error; break;
        case XHTTP_PROXY_STATUS_HAS_NEXT_HOP: partValue = &self->value.proxy.NextHop; break;
        case XHTTP_PROXY_STATUS_HAS_NEXT_PROTOCOL: partValue = &self->value.proxy.NextProtocol; break;
        case XHTTP_PROXY_STATUS_HAS_DETAILS: partValue = &self->value.proxy.Details; break;
        case XHTTP_PROXY_STATUS_HAS_NEXT_HOP_ALIASES: partValue = &self->value.proxy.NextHopAliases; break;
        }
    }
    if (!partValue) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    *type = partValue->Type;
    *data = part(partValue->Encoded);
    return 0;
}

unsigned xl6SfFlags(const XL6XhttpStructuredReader* self)
{
    if (self->status == SF_PROXY) return self->value.proxy.Flags;
    return self->status == SF_CACHE ? self->value.cache.Flags : 0;
}

unsigned xl6SfInvalidFlags(const XL6XhttpStructuredReader* self)
{
    if (self->status == SF_PROXY) return self->value.proxy.InvalidFlags;
    return self->status == SF_CACHE ? self->value.cache.InvalidFlags : 0;
}

unsigned xl6SfIssues(const XL6XhttpStructuredReader* self)
{
    return self->status == SF_CACHE ? self->value.cache.Issues : 0;
}

unsigned xl6SfHit(const XL6XhttpStructuredReader* self)
{
    return self->status == SF_CACHE ? self->value.cache.Hit : 0;
}

unsigned xl6SfStored(const XL6XhttpStructuredReader* self)
{
    return self->status == SF_CACHE ? self->value.cache.Stored : 0;
}

unsigned xl6SfCollapsed(const XL6XhttpStructuredReader* self)
{
    return self->status == SF_CACHE ? self->value.cache.Collapsed : 0;
}

int64 xl6SfTtl(const XL6XhttpStructuredReader* self)
{
    return self->status == SF_CACHE ? self->value.cache.Ttl : 0;
}

int64 xl6SfForwardStatus(const XL6XhttpStructuredReader* self)
{
    return self->status == SF_CACHE ? self->value.cache.ForwardStatus : 0;
}

int64 xl6SfReceivedStatus(const XL6XhttpStructuredReader* self)
{
    return self->status == SF_PROXY ? self->value.proxy.ReceivedStatus : 0;
}

int xl6SfAliasNext(XL6XhttpStructuredReader* self, int* status, xbytesview* text)
{
    *text = (xbytesview){0};
    *status = XHTTP_NEXT_ERROR;
    if (!self->mode) xrtHttpProxyAliasCursorInit(&self->cursor.alias);
    if (self->headers || !enter(self, SF_ALIAS)) return wrongSource(self);
    xstrview alias = {0};
    *status = xrtHttpProxyAliasNext(self->input, &self->cursor.alias, &alias);
    publish(self, XHTTP_NEXT_END, (xhttpstructureddictionarymember){0});
    if (*status == XHTTP_NEXT_ITEM) *text = part(alias);
    return *status == XHTTP_NEXT_ERROR ? -1 : 0;
}

static int digestTarget(XL6XhttpStructuredReader* self, unsigned mode)
{
    bool preference = mode == SF_PREFERENCE;
    int target = XHTTP_DIGEST_CONTENT;
    if (self->headers) {
        xstrview content = preference ? (xstrview){"Want-Content-Digest", 19} : (xstrview){"Content-Digest", 14};
        xstrview repr = preference ? (xstrview){"Want-Repr-Digest", 16} : (xstrview){"Repr-Digest", 11};
        if (xrtHttpFieldNameEqual(self->input, repr)) target = XHTTP_DIGEST_REPRESENTATION;
        else if (!xrtHttpFieldNameEqual(self->input, content)) return wrongSource(self);
    }
    if (!self->mode) xrtHttpDigestCursorInit(&self->cursor.digest);
    if (!enter(self, mode)) return wrongSource(self);
    return target;
}

int xl6SfDigestNext(XL6XhttpStructuredReader* self)
{
    int target = digestTarget(self, SF_DIGEST);
    if (target < 0) return XHTTP_NEXT_ERROR;
    xhttpdigest* result = &self->value.digest;
    xhttpnext state = self->headers
        ? xrtHttpDigestFieldNext(xrtHttpHeadersData(self->headers), xrtHttpHeadersCount(self->headers),
            (xhttpdigesttarget)target, &self->cursor.digest, result)
        : xrtHttpDigestNext(self->input, &self->cursor.digest, result);
    if (state != XHTTP_NEXT_ITEM) return publish(self, state, (xhttpstructureddictionarymember){0});
    publishItem(self, state, result->Algorithm, (xhttpstructureditem){result->Value, result->Parameters});
    self->status = SF_DIGEST;
    return state;
}

int xl6SfPreferenceNext(XL6XhttpStructuredReader* self)
{
    int target = digestTarget(self, SF_PREFERENCE);
    if (target < 0) return XHTTP_NEXT_ERROR;
    xhttpdigestpreference result = {0};
    xhttpnext state = self->headers
        ? xrtHttpDigestPreferenceFieldNext(xrtHttpHeadersData(self->headers), xrtHttpHeadersCount(self->headers),
            (xhttpdigesttarget)target, &self->cursor.digest, &result)
        : xrtHttpDigestPreferenceNext(self->input, &self->cursor.digest, &result);
    xhttpstructureditem item = {{XHTTP_STRUCTURED_INTEGER, result.Weight, {0}}, result.Parameters};
    return publishItem(self, state, result.Algorithm, item);
}

int xl6SfVerify(const XL6XhttpStructuredReader* self, xbytesview data)
{
    if (self->status != SF_DIGEST) {
        xrtSetErrorKind(XERR_STATE);
        return XHTTP_DIGEST_MATCH_ERROR;
    }
    return xrtHttpDigestSha2Verify(&self->value.digest, data.Data, data.Size);
}
