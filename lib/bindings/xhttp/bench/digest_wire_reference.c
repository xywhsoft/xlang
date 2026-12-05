#include "digest_wire_reference.h"
#include <string.h>

static xstrview wireView(xbytesview view) { return (xstrview){(const char*)view.Data, view.Size}; }

static int finish(const xmemdebugsnapshot* before, double start, uint64 checksum, XhttpHeadersBenchResult* result)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpHeadersBenchResult){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
    return 1;
}

int xhttpBenchDigestQuery(xbytesview wire, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t size;
        xhttpdigestchallenge challenge;
        if (!xrtHttpDigestChallengeRead(wireView(wire), NULL, 0, &size, &challenge)) return 0;
        checksum += size + challenge.Flags + challenge.Algorithm;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchDigestRead(xbytesview wire, void* decoded, size_t capacity, uint64 iterations,
    XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t size;
        xhttpdigestauth auth;
        if (!xrtHttpDigestAuthRead(wireView(wire), decoded, capacity, &size, &auth)) return 0;
        checksum += size + auth.Flags + auth.Username.Size + auth.NonceCount;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchDigestInfoRead(xbytesview wire, uint32 algorithm, void* decoded, size_t capacity, uint64 iterations,
    XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t size;
        xhttpdigestinfo info;
        if (!xrtHttpDigestInfoRead(wireView(wire), algorithm, decoded, capacity, &size, &info)) return 0;
        checksum += size + info.Flags + info.NextNonce.Size + info.NonceCount;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchDigestRewrite(xbytesview wire, void* decoded, size_t decodeCapacity, void* output, size_t outputCapacity,
    uint64 iterations, XhttpHeadersBenchResult* result)
{
    xhttpdigestauth auth;
    size_t decodedSize;
    if (!xrtHttpDigestAuthRead(wireView(wire), decoded, decodeCapacity, &decodedSize, &auth)) return 0;
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t length;
        if (!xrtHttpDigestAuthWrite(&auth, output, outputCapacity, &length)) return 0;
        checksum += length;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchDigestOwnedField(const void* decoded, size_t capacity, const XL6XhttpDigestSlice* field,
    uint64 iterations, XhttpHeadersBenchResult* result)
{
    if (!decoded || !field->Present || field->Offset > capacity ||
        !field->Length || field->Length > capacity - field->Offset) return 0;
    const uint8* data = (const uint8*)decoded + field->Offset;
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        uint8* copy = xrtMalloc(field->Length);
        if (!copy) return 0;
        memcpy(copy, data, field->Length);
        checksum += field->Length + copy[0];
        xrtFree(copy);
    }
    return finish(&before, start, checksum, result);
}
