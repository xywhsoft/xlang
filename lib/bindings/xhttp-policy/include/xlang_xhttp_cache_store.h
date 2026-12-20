#ifndef XLANG_XHTTP_CACHE_STORE_H
#define XLANG_XHTTP_CACHE_STORE_H

#include "xlang_xhttp_cache_validate.h"

typedef struct XL6XhttpCacheRecordInput {
    uint32 Version;
    uint16 Status;
    uint32 Flags;
    uint64 Length;
    xtime ResponseTime;
    double RequestClock;
    double ResponseClock;
} XL6XhttpCacheRecordInput;

extern const XL6_ForeignViewDescriptorV1 xl6XhttpCacheRecordPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpCachePolicy;

static inline xhttpcachekey xl6XhttpCacheKey(xbytesview method, xbytesview uri, xbytesview partition,
    const xhttpheaders* request)
{
    return (xhttpcachekey){xl6XhttpBytesAsTextView(method), xl6XhttpBytesAsTextView(uri),
        xl6XhttpBytesAsTextView(partition), request ? xrtHttpHeadersData(request) : NULL,
        request ? xrtHttpHeadersCount(request) : 0};
}

static inline bool xl6XhttpCacheKeyValidate(xbytesview method, xbytesview uri)
{
    xhttpcachekey key;
    return xrtHttpCacheKeyInit(&key, xl6XhttpBytesAsTextView(method), xl6XhttpBytesAsTextView(uri));
}

static inline int xl6XhttpCacheRecordInputInit(xbytesview method, xbytesview uri, uint16 status,
    XL6XhttpCacheRecordInput* output)
{
    const xhttpcachekey key = {xl6XhttpBytesAsTextView(method), xl6XhttpBytesAsTextView(uri), {0}, NULL, 0};
    xhttpcacherecordinput native;
    if (!xrtHttpCacheRecordInputInit(&native, &key, status)) return 0;
    *output = (XL6XhttpCacheRecordInput){native.Version, native.Status, native.Flags, native.Length,
        native.ResponseTime, native.RequestClock, native.ResponseClock};
    return 1;
}

static inline int xl6XhttpCacheRecordCreate(xbytesview method, xbytesview uri, xbytesview partition,
    const xhttpheaders* request, const XL6XhttpCacheRecordInput* input, xbytesview reason,
    const xhttpheaders* response, const xhttpheaders* trailers, const xhttpcachepart* parts, size_t count,
    xhttpcacherecord** output)
{
    const xhttpcacherecordinput native = {
        .Key = xl6XhttpCacheKey(method, uri, partition, request), .Version = input->Version, .Status = input->Status,
        .Flags = input->Flags, .Reason = xl6XhttpBytesAsTextView(reason),
        .Fields = response ? xrtHttpHeadersData(response) : NULL,
        .FieldCount = response ? xrtHttpHeadersCount(response) : 0,
        .Trailers = trailers ? xrtHttpHeadersData(trailers) : NULL,
        .TrailerCount = trailers ? xrtHttpHeadersCount(trailers) : 0, .Parts = parts, .PartCount = count,
        .Length = input->Length, .ResponseTime = input->ResponseTime,
        .RequestClock = input->RequestClock, .ResponseClock = input->ResponseClock
    };
    *output = xrtHttpCacheRecordCreate(&native);
    return *output ? 0 : -1;
}

static inline int xl6XhttpCacheRecordCreateSingle(xbytesview method, xbytesview uri, xbytesview partition,
    const xhttpheaders* request, const XL6XhttpCacheRecordInput* input, xbytesview reason,
    const xhttpheaders* response, const xhttpheaders* trailers, uint64 offset, xbytesview data,
    xhttpcacherecord** output)
{
    const xhttpcachepart part = {offset, data};
    return xl6XhttpCacheRecordCreate(method, uri, partition, request, input, reason, response, trailers, &part, 1, output);
}

static inline int xl6XhttpCacheRecordRetain(const xhttpcacherecord* record, xhttpcacherecord** output)
{
    *output = xrtHttpCacheRecordRetain(record);
    return *output ? 0 : -1;
}

static inline void xl6XhttpCacheRecordKey(const xhttpcacherecord* record, xbytesview* method,
    xbytesview* uri, xbytesview* partition)
{
    const xhttpcachekey* key = xrtHttpCacheRecordKey(record);
    *method = xl6XhttpPresentBytes(key->Method);
    *uri = xl6XhttpPresentBytes(key->URI);
    *partition = xl6XhttpPresentBytes(key->Partition);
}

static inline size_t xl6XhttpCacheRecordKeyFieldCount(const xhttpcacherecord* record)
{
    return xrtHttpCacheRecordKey(record)->FieldCount;
}

static inline void xl6XhttpCacheCopyFieldViews(const xhttpfield* field, xbytesview* name, xbytesview* value)
{
    *name = field ? xl6XhttpPresentBytes(field->Name) : (xbytesview){0};
    *value = field ? xl6XhttpPresentBytes(field->Value) : (xbytesview){0};
}

static inline void xl6XhttpCacheRecordKeyFieldAt(const xhttpcacherecord* record, size_t index,
    xbytesview* name, xbytesview* value)
{
    const xhttpcachekey* key = xrtHttpCacheRecordKey(record);
    xl6XhttpCacheCopyFieldViews(index < key->FieldCount ? &key->Fields[index] : NULL, name, value);
}

static inline void xl6XhttpCacheRecordReason(const xhttpcacherecord* record, xbytesview* output)
{
    *output = xl6XhttpPresentBytes(xrtHttpCacheRecordReason(record));
}

static inline void xl6XhttpCacheRecordFieldAt(const xhttpcacherecord* record, size_t index,
    xbytesview* name, xbytesview* value)
{
    xl6XhttpCacheCopyFieldViews(xrtHttpCacheRecordFieldAt(record, index), name, value);
}

static inline void xl6XhttpCacheRecordField(const xhttpcacherecord* record, xbytesview name, xbytesview* value)
{
    const xhttpfield* field = xrtHttpCacheRecordField(record, xl6XhttpBytesAsTextView(name));
    *value = field ? xl6XhttpPresentBytes(field->Value) : (xbytesview){0};
}

static inline void xl6XhttpCacheRecordTrailerAt(const xhttpcacherecord* record, size_t index,
    xbytesview* name, xbytesview* value)
{
    xl6XhttpCacheCopyFieldViews(xrtHttpCacheRecordTrailerAt(record, index), name, value);
}

static inline void xl6XhttpCacheRecordPartAt(const xhttpcacherecord* record, size_t index, uint64* offset, xbytesview* data)
{
    const xhttpcachepart* part = xrtHttpCacheRecordPartAt(record, index);
    *offset = part ? part->Offset : 0;
    *data = part ? part->Data : (xbytesview){0};
}

static inline void xl6XhttpCacheRecordVaryAt(const xhttpcacherecord* record, size_t index, xbytesview* output)
{
    const xstrview value = xrtHttpCacheRecordVaryAt(record, index);
    *output = value.Data ? xl6XhttpPresentBytes(value) : (xbytesview){0};
}

static inline void xl6XhttpCacheRecordMatches(const xhttpcacherecord* record, xbytesview method,
    xbytesview uri, xbytesview partition, const xhttpheaders* request, bool* matches)
{
    const xhttpcachekey key = xl6XhttpCacheKey(method, uri, partition, request);
    *matches = xrtHttpCacheRecordMatches(record, &key);
}

static inline int xl6XhttpCacheRecordEntry(const xhttpcacherecord* record, XL6XhttpCacheEntryFacts* facts)
{
    xhttpcacheentry entry;
    if (!xrtHttpCacheRecordEntry(record, &entry)) return 0;
    *facts = (XL6XhttpCacheEntryFacts){entry.ResponseTime, entry.Flags};
    return 1;
}

static inline int xl6XhttpCacheCreate(const xhttpcacheconfig* config, xhttpcache** output)
{
    *output = xrtHttpCacheCreate(config);
    return *output ? 0 : -1;
}

static inline int xl6XhttpCacheCreateDefault(xhttpcache** output) { return xl6XhttpCacheCreate(NULL, output); }

int xl6XhttpCacheReadOnly(const xhttpcache*, xhttpcache**);

static inline int xl6XhttpCacheRetain(const xhttpcache* cache, xhttpcache** output)
{
    *output = xrtHttpCacheRetain(cache);
    return *output ? 0 : -1;
}

static inline int xl6XhttpCacheGet(xhttpcache* cache, xbytesview method, xbytesview uri, xbytesview partition,
    const xhttpheaders* request, xhttpcacherecord** output)
{
    const xhttpcachekey key = xl6XhttpCacheKey(method, uri, partition, request);
    return xrtHttpCacheGet(cache, &key, output) == XHTTP_CACHE_LOOKUP_ERROR ? -1 : 0;
}

static inline void xl6XhttpCachePut(xhttpcache* cache, xhttpcacherecord* record, int* status)
{
    *status = xrtHttpCachePut(cache, record);
}

static inline void xl6XhttpCacheInsert(xhttpcache* cache, xhttpcacherecord* record, int* status)
{
    *status = xrtHttpCacheInsert(cache, record);
}

static inline void xl6XhttpCacheReplace(xhttpcache* cache, const xhttpcacherecord* expected,
    xhttpcacherecord* replacement, int* status)
{
    *status = xrtHttpCacheReplace(cache, expected, replacement);
}

static inline void xl6XhttpCacheRemoveRecord(xhttpcache* cache, const xhttpcacherecord* expected, int* status)
{
    *status = xrtHttpCacheRemoveRecord(cache, expected);
}

static inline int xl6XhttpCacheRemove(xhttpcache* cache, xbytesview method, xbytesview uri, xbytesview partition,
    const xhttpheaders* request, size_t* removed)
{
    const xhttpcachekey key = xl6XhttpCacheKey(method, uri, partition, request);
    return xrtHttpCacheRemove(cache, &key, removed);
}

static inline int xl6XhttpCacheRemoveURI(xhttpcache* cache, xbytesview uri, xbytesview partition, size_t* removed)
{
    return xrtHttpCacheRemoveURI(cache, xl6XhttpBytesAsTextView(uri), xl6XhttpBytesAsTextView(partition), removed);
}

static inline int xl6XhttpCacheStats(xhttpcache* cache, xhttpcachestats* output)
{
    return xrtHttpCacheStats(cache, output);
}

#endif
