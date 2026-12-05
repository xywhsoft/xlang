#include "headers_reference.h"
#include "xlang_xhttp_body_coding.h"
#include "xlang_xhttp_body_stream.h"

static void finish(double start, const xmemdebugsnapshot* before, uint64 checksum, XhttpHeadersBenchResult* result)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpHeadersBenchResult){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
}

int xhttpBenchCCold(xbytesview block, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpheaders* headers = xrtHttpHeadersParse(xl6XhttpBytesAsTextView(block), NULL, NULL);
        if (!headers) return 0;
        checksum += xrtHttpHeadersCount(headers);
        xrtHttpHeadersDestroy(headers);
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCValue(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        const xhttpfield* field = xrtHttpHeadersGet(headers, XRT_STR_LITERAL("x-marker"));
        if (!field) return 0;
        checksum += field->Value.Size;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCSelect(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result)
{
    static const xstrview tags[] = {XRT_STR_INIT("en-GB"), XRT_STR_INIT("fr-CA"), XRT_STR_INIT("en-US")};
    const xhttpfield* fields = xrtHttpHeadersData(headers);
    size_t count = xrtHttpHeadersCount(headers);
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        size_t selected;
        if (xrtHttpAcceptLanguageSelect(fields, count, tags, sizeof(tags) / sizeof(tags[0]), &selected)
            != XHTTP_NEXT_ITEM) return 0;
        checksum += selected;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCMimeLookup(uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index)
        checksum += xrtMimeByExt(XRT_STR_LITERAL(".TXT")).Size;
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCMediaParse(xbytesview input, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xstrview text = xl6XhttpBytesAsTextView(input);
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xmediatype media;
        if (!xrtHttpMediaTypeParse(text, &media)) return 0;
        if (xrtHttpMediaTypeCompressible(&media)) ++checksum;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCMediaRange(xbytesview input, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xstrview list = xl6XhttpBytesAsTextView(input);
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpmediarange range;
        size_t startOffset = 0;
        if (xrtHttpMediaRangeNext(list, &startOffset, &range) != XHTTP_NEXT_ITEM) return 0;
        checksum += range.Quality;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCAcceptSelect(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result)
{
    static const xstrview available[] = {XRT_STR_INIT("application/json"), XRT_STR_INIT("text/html"), XRT_STR_INIT("image/png")};
    const xhttpfield* fields = xrtHttpHeadersData(headers);
    size_t count = xrtHttpHeadersCount(headers);
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        size_t selected;
        if (xrtHttpAcceptSelect(fields, count, available, sizeof(available) / sizeof(available[0]), &selected)
            != XHTTP_NEXT_ITEM) return 0;
        checksum += selected;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCBodyCopy(xbytesview input, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpbody* body = xrtHttpBodyCopy(input);
        if (!body) return 0;
        checksum += xrtHttpBodyLength(body);
        xrtHttpBodyDestroy(body);
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCBodyNext(xhttpbody* body, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xhttpbodyreader* reader = xrtHttpBodyOpen(body);
    if (!reader) return 0;
    xhttpbodychunk chunk = {0};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        if (xrtHttpBodyNext(reader, 64, &chunk) != XHTTP_BODY_DATA) {
            xrtHttpBodyReaderDestroy(reader);
            return 0;
        }
        checksum += chunk.Size;
        xrtHttpBodyChunkRelease(&chunk);
    }
    finish(start, &before, checksum, result);
    xrtHttpBodyReaderDestroy(reader);
    return 1;
}

int xhttpBenchCStreamOpen(uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpbodystream* producer = NULL;
        xhttpbody* body = xrtHttpBodyStreamCreate(NULL, &producer);
        if (!body) return 0;
        checksum += xrtHttpBodyLength(body) == XHTTP_BODY_UNKNOWN;
        xrtHttpBodyStreamDestroy(producer);
        xrtHttpBodyDestroy(body);
    }
    finish(start, &before, checksum, result);
    return 1;
}

static void releaseStreamValue(void* owner, cbytes data, size_t size)
{
    (void)data;
    (void)size;
    xrtValueRelease(owner);
}

int xhttpBenchCStreamWrite(xbytesview payload, bool pinned, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xhttpbodystream* producer = NULL;
    xhttpbody* body = xrtHttpBodyStreamCreate(NULL, &producer);
    if (!body) return 0;
    xhttpbodyreader* reader = xrtHttpBodyOpen(body);
    xvalue* value = pinned ? xrtValueBytes(payload) : NULL;
    int success = 0;
    if (!reader || (pinned && (!value || !xrtValueGetBytes(value, &payload)))) goto done;

    xhttpbodychunk chunk = {0};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpbodystreamresult written;
        if (pinned) {
            xvalue* lease = xrtValueRetain(value);
            if (!lease) goto done;
            written = xrtHttpBodyStreamWriteRef(producer, payload, releaseStreamValue, lease);
            if (written != XHTTP_BODY_STREAM_OK) xrtValueRelease(lease);
        } else {
            written = xrtHttpBodyStreamWrite(producer, payload);
        }
        if (written != XHTTP_BODY_STREAM_OK || xrtHttpBodyNext(reader, payload.Size, &chunk) != XHTTP_BODY_DATA) goto done;
        checksum += chunk.Size;
        xrtHttpBodyChunkRelease(&chunk);
    }
    finish(start, &before, checksum, result);
    success = 1;

done:
    xrtValueRelease(value);
    xrtHttpBodyReaderDestroy(reader);
    xrtHttpBodyStreamDestroy(producer);
    xrtHttpBodyDestroy(body);
    return success;
}

int xhttpBenchCBodyDeflate(xhttpbody* body, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpbody* compressed = xrtHttpBodyDeflate(body, NULL);
        if (!compressed) return 0;
        checksum += xrtHttpBodyLength(compressed) == XHTTP_BODY_UNKNOWN;
        xrtHttpBodyDestroy(compressed);
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCBodyDecode(xhttpbody* body, const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpbody* decoded = NULL;
        xhttpbodydecoderesult status = xrtHttpBodyDecodeFields(body,
            xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), NULL, &decoded);
        if (status != XHTTP_BODY_DECODE_APPLIED || !decoded) {
            xrtHttpBodyDestroy(decoded);
            return 0;
        }
        checksum += xrtHttpBodyLength(decoded) == XHTTP_BODY_UNKNOWN;
        xrtHttpBodyDestroy(decoded);
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCEncodingParse(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result)
{
    const xhttpfield* fields = xrtHttpHeadersData(headers);
    size_t count = xrtHttpHeadersCount(headers);
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpacceptencoding state;
        if (!xrtHttpAcceptEncodingParse(fields, count, &state)) return 0;
        checksum += state.Gzip;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCEncodingSelect(const xhttpacceptencoding* state, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index)
        checksum += xrtHttpAcceptEncodingSelect(state, 7u, XHTTP_CODING_NONE);
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCEncodingNext(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result)
{
    const xhttpfield* fields = xrtHttpHeadersData(headers);
    size_t count = xrtHttpHeadersCount(headers);
    xhttpcontentencodingcursor startCursor;
    xrtHttpContentEncodingCursorInit(&startCursor);
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpcontentencodingcursor cursor = startCursor;
        xhttpcontentencodingitem item;
        if (xrtHttpContentEncodingNext(fields, count, &cursor, &item) != XHTTP_NEXT_ITEM) return 0;
        checksum += item.Coding + item.Token.Size;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCEncodingWrite(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result)
{
    const xhttpfield* fields = xrtHttpHeadersData(headers);
    size_t count = xrtHttpHeadersCount(headers);
    uint8 output[256];
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpcontentencodingplan plan;
        size_t size;
        if (!xrtHttpContentEncodingPlan(fields, count, &plan) ||
            !xrtHttpContentEncodingWrite(fields, count, output, sizeof(output), &size)) return 0;
        checksum += plan.DecoderCount + size;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCRequestCreate(xstrview method, xstrview url, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttprequest* request = xrtHttpRequestCreate(method, url);
        if (!request) return 0;
        checksum += xrtHttpRequestHeaderCount(request) + 1;
        xrtHttpRequestDestroy(request);
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCRequestHeader(const xhttprequest* request, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        const xhttpfield* field = xrtHttpRequestHeader(request, XRT_STR_LITERAL("X-Trace"));
        if (!field) return 0;
        checksum += field->Value.Size;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCRequestBody(const xhttprequest* request, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpbody* body = xrtHttpBodyRef(xrtHttpRequestBody(request));
        if (!body) return 0;
        checksum += xrtHttpBodyLength(body);
        xrtHttpBodyDestroy(body);
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCRequestParams(const xhttprequest* source, const xqueryparams* params, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xhttprequest* request = xrtHttpRequestClone(source);
    if (!request) return 0;
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        if (!xrtHttpRequestSetQueryParams(request, params) || !xrtHttpRequestSetForm(request, params)) {
            xrtHttpRequestDestroy(request);
            return 0;
        }
        checksum += xrtHttpRequestHeaderCount(request);
    }
    finish(start, &before, checksum, result);
    xrtHttpRequestDestroy(request);
    return 1;
}

int xhttpBenchCPlanCreate(const xhttprequest* request, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttp1requestplan* plan = xrtHttp1RequestPrepare(request, NULL);
        if (!plan) return 0;
        checksum += xrtHttp1RequestPlanBodyMode(plan) + xrtHttp1RequestPlanBodyLength(plan);
        xrtHttp1RequestPlanDestroy(plan);
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCPlanScalars(const xhttp1requestplan* plan, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index)
        checksum += xrtHttp1RequestPlanPort(plan) + xrtHttp1RequestPlanBodyMode(plan) + xrtHttp1RequestPlanBodyLength(plan);
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCPlanHead(const xhttp1requestplan* plan, bool owned, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xbytesview head = xrtHttp1RequestPlanHead(plan);
        if (owned) {
            xvalue* value = xrtValueBytes(head);
            if (!value) return 0;
            if (!xrtValueGetBytes(value, &head)) {
                xrtValueRelease(value);
                return 0;
            }
            checksum += head.Size;
            xrtValueRelease(value);
        } else {
            checksum += head.Size;
        }
    }
    finish(start, &before, checksum, result);
    return 1;
}

static xhttp1exchange* openReferenceExchange(const xhttprequest* request)
{
    xhttp1requestplan* plan = xrtHttp1RequestPrepare(request, NULL);
    if (!plan) return NULL;
    xhttp1exchange* exchange = xrtHttp1ExchangeCreate(plan, NULL, NULL);
    if (!exchange) xrtHttp1RequestPlanDestroy(plan);
    return exchange;
}

int xhttpBenchCExchangeOpen(const xhttprequest* request, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttp1exchange* exchange = openReferenceExchange(request);
        if (!exchange) return 0;
        checksum += !xrtHttp1ExchangeRequestComplete(exchange);
        xrtHttp1ExchangeDestroy(exchange);
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchCExchangeOutput(xhttp1exchange* exchange, bool owned, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xbytesview wire;
        if (xrtHttp1ExchangeOutput(exchange, 64, &wire) != XHTTP1_OUTPUT_DATA) return 0;
        if (owned) {
            xvalue* copy = xrtValueBytes(wire);
            if (!copy) return 0;
            bool obtained = xrtValueGetBytes(copy, &wire);
            checksum += wire.Size;
            xrtValueRelease(copy);
            if (!obtained) return 0;
        } else {
            checksum += wire.Size;
        }
    }
    finish(start, &before, checksum, result);
    return 1;
}

static bool roundTripReferenceExchange(xhttp1exchange* exchange, xbytesview reply, uint64* checksum)
{
    xbytesview wire;
    if (xrtHttp1ExchangeOutput(exchange, 4096, &wire) != XHTTP1_OUTPUT_DATA) return false;
    xvalue* copy = xrtValueBytes(wire);
    if (!copy) return false;
    bool sent = xrtValueGetBytes(copy, &wire) && xrtHttp1ExchangeOutputConsume(exchange, wire.Size);
    xrtValueRelease(copy);
    if (!sent || xrtHttp1ExchangeOutput(exchange, 4096, &wire) != XHTTP1_OUTPUT_DONE) return false;
    size_t accepted;
    if (xrtHttp1ExchangeFeed(exchange, reply, false, &accepted) != XHTTP1_FEED_DONE || accepted != reply.Size)
        return false;
    xhttpresponse* response = xrtHttp1ExchangeTakeResponse(exchange);
    if (!response) return false;
    *checksum += accepted + xrtHttpResponseStatus(response) + xrtHttpResponseBodyBytes(response);
    xrtHttpResponseDestroy(response);
    return true;
}

int xhttpBenchCExchangeRoundTrip(const xhttprequest* request, xbytesview reply,
    uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttp1exchange* exchange = openReferenceExchange(request);
        if (!exchange) return 0;
        bool completed = roundTripReferenceExchange(exchange, reply, &checksum);
        xrtHttp1ExchangeDestroy(exchange);
        if (!completed) return 0;
    }
    finish(start, &before, checksum, result);
    return 1;
}
