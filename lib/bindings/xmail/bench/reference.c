#include "reference.h"
#include <string.h>

void xmailBenchHeap(MailHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (MailHeap){heap.AllocCount, heap.ReallocCount};
}

size_t xmailBenchEncodedSize(const void* data, size_t size, size_t lineSize)
{
    size_t count = 0;
    str result = xrtMailBase64(data, size, lineSize, &count);
    if (!result) return 0;
    xrtFree(result);
    return count;
}

size_t xmailBenchDecodedSize(xstrview text)
{
    size_t count = 0;
    bytes result = xrtMailBase64Decode(text, &count);
    if (!result) return 0;
    xrtFree(result);
    return count;
}

static inline xstrview asText(xbytesview bytesView)
{
    return (xstrview){(const char*)bytesView.Data, bytesView.Size};
}

bool xmailBenchInspect(xbytesview source)
{
    xmailmessageview message;
    return xrtMailMessageParse(asText(source), 0, 0, &message) && message.HeaderCount == 2;
}

bool xmailBenchValueInto(void* buffer, size_t capacity, xbytesview source, xstrview name, int count)
{
    for (int i = 0; i < count; ++i) {
        xmailmessageview message;
        xmailheaderview header;
        if (!xrtMailMessageParse(asText(source), 0, 0, &message) ||
            xrtMailMessageHeader(&message, name, 1, &header) != XMAIL_NEXT_ITEM ||
            header.Value.Size != 4 || header.Value.Size > capacity) return false;
        memcpy(buffer, header.Value.Data, header.Value.Size);
    }
    return true;
}

bool xmailBenchLookup(xbytesview source, xstrview name)
{
    xmailmessageview message;
    xmailheaderview header;
    return xrtMailMessageParse(asText(source), 0, 0, &message) &&
           xrtMailMessageHeader(&message, name, 1, &header) == XMAIL_NEXT_ITEM &&
           header.Name.Size == 5 && header.Value.Size == 4;
}

bool xmailBenchReuse(xbytesview source, xstrview name, int count)
{
    xmailmessageview message;
    if (!xrtMailMessageParse(asText(source), 0, 0, &message)) return false;
    for (int i = 0; i < count; ++i) {
        xmailheaderview header;
        if (xrtMailMessageHeader(&message, name, 1, &header) != XMAIL_NEXT_ITEM ||
            header.Name.Size != 5 || header.Value.Size != 4) return false;
    }
    return true;
}

/* Control for the two owned byte results produced by the language binding. */
bool xmailBenchOwned(xbytesview source, xstrview name, int count)
{
    xmailmessageview message;
    if (!xrtMailMessageParse(asText(source), 0, 0, &message)) return false;
    for (int i = 0; i < count; ++i) {
        xmailheaderview header;
        if (xrtMailMessageHeader(&message, name, 1, &header) != XMAIL_NEXT_ITEM) return false;
        xvalue* key = xrtValueBytes((xbytesview){(const unsigned char*)header.Name.Data, header.Name.Size});
        if (!key) return false;
        xvalue* value = xrtValueBytes((xbytesview){(const unsigned char*)header.Value.Data, header.Value.Size});
        xbytesview k, v;
        bool ok = value && xrtValueGetBytes(key, &k) && xrtValueGetBytes(value, &v) && k.Size == 5 && v.Size == 4;
        if (value) xrtValueRelease(value);
        xrtValueRelease(key);
        if (!ok) return false;
    }
    return true;
}

bool xmailBenchPartInto(void* buffer, size_t capacity, xbytesview source, xbytesview boundary, int count)
{
    for (int i = 0; i < count; ++i) {
        xmailmessageview message;
        xmailmultipartcursor cursor;
        xmailmultipartview part;
        if (!xrtMailMessageParse(asText(source), 0, 0, &message) ||
            !xrtMailMultipartCursorInit(&cursor, message.Body, asText(boundary), 2)) return false;
        xmailnext status;
        xstrview body = {0};
        while ((status = xrtMailMultipartNext(&cursor, &part)) == XMAIL_NEXT_ITEM) {
            if (cursor.Parts == 2) body = part.Body;
        }
        if (status != XMAIL_NEXT_END || !buffer || body.Size != 3 || body.Size > capacity) return false;
        memmove(buffer, body.Data, body.Size);
    }
    return true;
}

bool xmailBenchPartInfo(xbytesview source, xbytesview boundary)
{
    xmailmessageview message;
    xmailmultipartcursor cursor;
    xmailmultipartview part;
    if (!xrtMailMessageParse(asText(source), 0, 0, &message) ||
        !xrtMailMultipartCursorInit(&cursor, message.Body, asText(boundary), 2)) return false;
    xmailnext status;
    bool found = false;
    while ((status = xrtMailMultipartNext(&cursor, &part)) == XMAIL_NEXT_ITEM) {
        if (cursor.Parts == 2) {
            found = part.Body.Data - message.Source.Data == 48 && part.Body.Size == 3 &&
                    part.Headers.Size == 0 && part.Source.Size == 5;
        }
    }
    return status == XMAIL_NEXT_END && found;
}

bool xmailBenchMultipartInfo(xbytesview source, xbytesview boundary)
{
    xmailmessageview message;
    xmailmultipartcursor cursor;
    xmailmultipartview part;
    if (!xrtMailMessageParse(asText(source), 0, 0, &message) ||
        !xrtMailMultipartCursorInit(&cursor, message.Body, asText(boundary), 2)) return false;
    xmailnext status;
    size_t total = 0;
    while ((status = xrtMailMultipartNext(&cursor, &part)) == XMAIL_NEXT_ITEM) total += part.Body.Size;
    return status == XMAIL_NEXT_END && cursor.Parts == 2 && total == 6 &&
           cursor.Preamble.Size == 0 && cursor.Epilogue.Size == 0;
}

bool xmailBenchMultipart(xbytesview source, xbytesview boundary)
{
    xmailmessageview message;
    xmailmultipartcursor cursor;
    xmailmultipartview part;
    if (!xrtMailMessageParse(asText(source), 0, 0, &message) ||
        !xrtMailMultipartCursorInit(&cursor, message.Body, asText(boundary), 2)) return false;
    xmailnext status;
    int count = 0;
    while ((status = xrtMailMultipartNext(&cursor, &part)) == XMAIL_NEXT_ITEM) ++count;
    return status == XMAIL_NEXT_END && cursor.Done && count == 2;
}

int xmailRangeReference(xbytesview wire, size_t count, bool copy, MailSample* sample)
{
    xmailmultipartcursor cursor;
    xmailmultipartview part;
    xstrview input = asText(wire);
    if (!xrtMailMultipartCursorInit(&cursor, input, xrtStrView("m"), count)) return 0;
    MailHeap before, after;
    xmailBenchHeap(&before);
    double start = xrtTimer();
    if (copy) {
        for (size_t i = 0; i < count; ++i) {
            if (xrtMailMultipartNext(&cursor, &part) != XMAIL_NEXT_ITEM) return 0;
            xvalue* owner = xrtValueBytes((xbytesview){(const unsigned char*)part.Body.Data, part.Body.Size});
            if (!owner) return 0;
            xbytesview body;
            bool ok = xrtValueGetBytes(owner, &body) && body.Size == 3 && ((const unsigned char*)body.Data)[0] == 111;
            xrtValueRelease(owner);
            if (!ok) return 0;
        }
    } else {
        for (size_t i = 0; i < count; ++i) {
            if (xrtMailMultipartNext(&cursor, &part) != XMAIL_NEXT_ITEM || part.Body.Size != 3 ||
                (size_t)(part.Source.Data - input.Data) != i * 12 + 5 ||
                (size_t)(part.Body.Data - input.Data) != i * 12 + 7 ||
                part.Body.Data[0] != 111) return 0;
        }
    }
    sample->Elapsed = xrtTimer() - start;
    xmailBenchHeap(&after);
    sample->Allocations = after.Allocations - before.Allocations;
    sample->Reallocations = after.Reallocations - before.Reallocations;
    return xrtMailMultipartNext(&cursor, &part) == XMAIL_NEXT_END;
}

int xmailBufferReference(size_t count, bool query, MailSample* sample)
{
    const unsigned char data[] = {65, 0, 66, 255};
    char storage[64];
    char* output = query ? NULL : storage;
    size_t capacity = query ? 0 : sizeof(storage);
    MailHeap before, after;
    xmailBenchHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        size_t length = 0;
        if (!xrtMailBase64Write(data, sizeof(data), 0, output, capacity, &length) || length != 10) return 0;
    }
    sample->Elapsed = xrtTimer() - start;
    xmailBenchHeap(&after);
    sample->Allocations = after.Allocations - before.Allocations;
    sample->Reallocations = after.Reallocations - before.Reallocations;
    return 1;
}

/* Benchmark just the two native operations. The managed and handwritten
 * drivers both create and retire their owners outside the timed region. */
int xmailNetworkReference(size_t count, bool validate, MailSample* sample)
{
    xnetengineconfig settings;
    xrtNetEngineConfigInit(&settings);
    settings.Workers = 1;
    xnetengine* engine = xrtNetEngineCreate(&settings);
    if (!engine) return 0;
    xnetresolver* resolver = NULL;
    bool passed = false;
    if (!xrtNetEngineStart(engine)) goto done;
    resolver = xrtNetResolverCreate(NULL);
    if (!resolver) goto done;
    xmailnetconfig cfg;
    xrtMailNetConfigInit(&cfg);
    cfg.Engine = engine;
    cfg.Resolver = resolver;
    cfg.Host = "localhost";
    cfg.Port = 25;
    MailHeap before, after;
    xmailBenchHeap(&before);
    double start = xrtTimer();
    if (validate) {
        for (size_t i = 0; i < count; ++i)
            if (!xrtMailNetConfigValid(&cfg)) goto done;
    } else {
        for (size_t i = 0; i < count; ++i) {
            xrtMailNetConfigInit(&cfg);
            if (cfg.ReadChunk != 4096 || cfg.WriteChunk != 16384 || cfg.TlsTimeout != cfg.Dial.Timeout)
                goto done;
        }
    }
    sample->Elapsed = xrtTimer() - start;
    xmailBenchHeap(&after);
    sample->Allocations = after.Allocations - before.Allocations;
    sample->Reallocations = after.Reallocations - before.Reallocations;
    passed = true;
done:
    if (resolver && !xrtNetResolverDestroy(resolver)) passed = false;
    if (!xrtNetEngineDestroy(engine)) passed = false;
    return passed;
}
