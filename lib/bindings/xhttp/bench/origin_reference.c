#include "origin_reference.h"
#include <string.h>

static void finish(double start, const xmemdebugsnapshot* before, uint64 checksum, XhttpHeadersBenchResult* result)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpHeadersBenchResult){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
}

int xhttpBenchOriginParse(xbytesview wire, uint64 iterations, XhttpHeadersBenchResult* result)
{
    typedef struct OwnedOrigin {
        xhttporigin origin;
        char text[];
    } OwnedOrigin;
    if (wire.Size > SIZE_MAX - sizeof(OwnedOrigin)) return 0;
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        OwnedOrigin* value = xrtMalloc(sizeof(*value) + wire.Size);
        if (!value) return 0;
        memcpy(value->text, wire.Data, wire.Size);
        if (!xrtHttpOriginParse((xstrview){value->text, wire.Size}, &value->origin)) {
            xrtFree(value);
            return 0;
        }
        checksum += value->origin.Url.Port;
        xrtFree(value);
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchOriginSame(const xhttporigin* left, const xhttporigin* right, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        if (xrtHttpOriginSame(left, right)) ++checksum;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchOriginWrite(const xhttporigin* origin, void* output, size_t capacity, uint64 iterations,
    XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        size_t size;
        if (!xrtHttpOriginWrite(origin, output, capacity, &size)) return 0;
        checksum += size;
    }
    finish(start, &before, checksum, result);
    return 1;
}

int xhttpBenchOriginList(const xhttporigin* left, const xhttporigin* right, void* output, size_t capacity,
    uint64 iterations, XhttpHeadersBenchResult* result)
{
    const xhttporigin origins[] = {*left, *right};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        size_t size;
        if (!xrtHttpOriginListWrite(origins, 2, output, capacity, &size)) return 0;
        checksum += size;
    }
    finish(start, &before, checksum, result);
    return 1;
}

static xstrview rebase(xstrview value, const char* old, const char* replacement)
{
    return (xstrview){value.Data ? replacement + (value.Data - old) : NULL, value.Size};
}

int xhttpBenchOriginCursor(xbytesview input, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttporigincursor cursor;
        xhttporigin member;
        char* wire = xrtMalloc(input.Size);
        if (!wire) return 0;
        memcpy(wire, input.Data, input.Size);
        xrtHttpOriginCursorInit(&cursor);
        if (xrtHttpOriginNext((xstrview){wire, input.Size}, &cursor, &member) != XHTTP_NEXT_ITEM) {
            xrtFree(wire);
            return 0;
        }
        char* selected = xrtMalloc(member.Text.Size);
        if (!selected) {
            xrtFree(wire);
            return 0;
        }
        memcpy(selected, member.Text.Data, member.Text.Size);
        member.Url.Scheme = rebase(member.Url.Scheme, member.Text.Data, selected);
        member.Url.Authority = rebase(member.Url.Authority, member.Text.Data, selected);
        member.Url.Host = rebase(member.Url.Host, member.Text.Data, selected);
        member.Url.PortText = rebase(member.Url.PortText, member.Text.Data, selected);
        member.Url.Path = (xstrview){0};
        member.Text.Data = selected;
        xrtFree(wire);
        checksum += member.Url.Port;
        xrtFree(selected);
    }
    finish(start, &before, checksum, result);
    return 1;
}
