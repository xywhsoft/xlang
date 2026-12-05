#include "range_reference.h"
#include <string.h>

static void record(const xmemdebugsnapshot* before, double start, uint64 checksum, XhttpHeadersBenchResult* result)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpHeadersBenchResult){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
}

int xhttpBenchRangeParse(xbytesview wire, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xstrview unit, set;
        if (!xrtHttpRangeParse((xstrview){(const char*)wire.Data, wire.Size}, &unit, &set)) return 0;
        char* ownedUnit = xrtMalloc(unit.Size);
        if (!ownedUnit) return 0;
        char* ownedSet = xrtMalloc(set.Size);
        if (!ownedSet) {
            xrtFree(ownedUnit);
            return 0;
        }
        memcpy(ownedUnit, unit.Data, unit.Size);
        memcpy(ownedSet, set.Data, set.Size);
        checksum += (unsigned char)ownedUnit[0] + (unsigned char)ownedSet[0] + unit.Size + set.Size;
        xrtFree(ownedSet);
        xrtFree(ownedUnit);
    }
    record(&before, start, checksum, result);
    return 1;
}

int xhttpBenchRangeBuild(const xhttprangespec* specs, size_t count, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t size;
        char* wire = xrtHttpRangeBuild(specs, count, &size);
        if (!wire) return 0;
        checksum += (unsigned char)wire[0] + size;
        xrtFree(wire);
    }
    record(&before, start, checksum, result);
    return 1;
}

int xhttpBenchRangesResolve(xbytesview set, uint64 length, void* output, size_t capacity, uint64 iterations,
    XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t count;
        uint64 selected;
        if (xrtHttpByteRangesResolve((xstrview){(const char*)set.Data, set.Size}, length, output,
                capacity / sizeof(xhttpbyterange), 0, &count, &selected) != XHTTP_RANGE_SATISFIED) return 0;
        xhttpbyterange first;
        memcpy(&first, output, sizeof(first));
        checksum += count + selected + first.First + first.Last;
    }
    record(&before, start, checksum, result);
    return 1;
}

int xhttpBenchMultipartLength(const xhttpbyterange* ranges, size_t count, uint64 length, xbytesview type,
    xbytesview boundary, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        uint64 total;
        if (!xrtHttpRangeMultipartLength(ranges, count, length, (xstrview){(const char*)type.Data, type.Size},
                (xstrview){(const char*)boundary.Data, boundary.Size}, &total)) return 0;
        checksum += total;
    }
    record(&before, start, checksum, result);
    return 1;
}

int xhttpBenchMultipartHead(const xhttpbyterange* range, uint64 length, xbytesview type, xbytesview boundary,
    void* output, size_t capacity, uint64 iterations, XhttpHeadersBenchResult* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        size_t size;
        if (!xrtHttpRangeMultipartHeadWrite(range, length, (xstrview){(const char*)type.Data, type.Size},
                (xstrview){(const char*)boundary.Data, boundary.Size}, output, capacity, &size)) return 0;
        checksum += size;
    }
    record(&before, start, checksum, result);
    return 1;
}
