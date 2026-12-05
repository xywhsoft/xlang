#include "auth_schemes_reference.h"
#include <string.h>

static int finish(const xmemdebugsnapshot* before, double start, uint64 checksum, XhttpAuthSchemesMeasurement* result)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpAuthSchemesMeasurement){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
    return 1;
}

int xhttpBenchBasicRead(xbytesview wire, void* decoded, size_t capacity, uint64 iterations,
    XhttpAuthSchemesMeasurement* result)
{
    xstrview field = {(const char*)wire.Data, wire.Size};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t used;
        xhttpbasicauth value;
        if (!xrtHttpBasicRead(field, decoded, capacity, &used, &value)) return 0;
        checksum += used + value.User.Size + value.Password.Size;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchBearerRead(xbytesview wire, uint64 iterations, XhttpAuthSchemesMeasurement* result)
{
    xstrview field = {(const char*)wire.Data, wire.Size};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xstrview value;
        if (!xrtHttpBearerRead(field, &value)) return 0;
        checksum += (size_t)(value.Data - field.Data) + value.Size;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchBearerChallengeRead(xbytesview wire, void* decoded, size_t capacity,
    uint64 iterations, XhttpAuthSchemesMeasurement* result)
{
    xstrview field = {(const char*)wire.Data, wire.Size};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t used;
        xhttpbearerchallenge value;
        if (!xrtHttpBearerChallengeRead(field, decoded, capacity, &used, &value)) return 0;
        checksum += used + value.Flags + value.Scope.Size;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchBearerChallengeWrite(xbytesview wire, void* decoded, size_t decodedCapacity,
    void* output, size_t outputCapacity, uint64 iterations, XhttpAuthSchemesMeasurement* result)
{
    xhttpbearerchallenge value;
    size_t decodedSize;
    if (!xrtHttpBearerChallengeRead((xstrview){(const char*)wire.Data, wire.Size}, decoded,
        decodedCapacity, &decodedSize, &value)) return 0;
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t written;
        if (!xrtHttpBearerChallengeWrite(&value, output, outputCapacity, &written)) return 0;
        checksum += written;
    }
    return finish(&before, start, checksum, result);
}

int xhttpBenchBearerOwned(xbytesview wire, const XL6XhttpAuthSlice* field, uint64 iterations,
    XhttpAuthSchemesMeasurement* result)
{
    if (!wire.Data || !field->Present || field->Offset > wire.Size ||
        !field->Length || field->Length > wire.Size - field->Offset) return 0;
    const uint8* data = (const uint8*)wire.Data + field->Offset;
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
