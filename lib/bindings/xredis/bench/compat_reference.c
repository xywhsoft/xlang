#include "compat_reference.h"

void redisCompatHeap(CompatHeap* out)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *out = (CompatHeap){heap.AllocCount, heap.ReallocCount};
}

/* The hand-written caller already holds the three argument views. Charge both
   sides for measuring, allocating, writing and dropping their own result. */
static bool encode(bool binary)
{
    const xbytesview args[] = {
        {(cbytes)"SET", 3}, {(cbytes)"k", 1}, {(cbytes)"A\0\r\nB", 5}
    };
    size_t size;
    if (!xredisCommandSize(args, 3, &size) || size != 31) return false;
    if (binary) {
        xbuffer* result = xrtBufferCreate();
        if (!result) return false;
        bool ok = xrtBufferResize(result, size) && xredisCommandWrite(result->Data, size, args, 3, NULL);
        xrtBufferDestroy(result);
        return ok;
    }
    str text = xrtMalloc(size + 1u);
    xvalue* result = NULL;
    if (!text) return false;
    if (xredisCommandWrite(text, size, args, 3, NULL)) {
        text[size] = 0;
        result = xrtValueStringTake(&text, size);
    }
    bool ok = result != NULL;
    xrtFree(text);
    xrtValueRelease(result);
    return ok;
}

static xredisreadaction proceed(const xredisreadevent* event, void* user)
{
    (void)event;
    (void)user;
    return XREDIS_READ_NEXT;
}

/* Match isCompleteBytes: a new single-frame reader, no retained reply. */
static bool complete(void)
{
    static const uint8_t wire[] = "*2\r\n:42\r\n$3\r\nA\0B\r\n";
    xredisreader* reader = NULL;
    xredisreaderconfig config;
    size_t used = 0;
    if (!xredisReaderConfigInit(&config)) return false;
    config.Protocol = XREDIS_RESP2;
    config.MaxDepth = 64;
    config.MaxLineBytes = config.MaxBulkBytes = config.MaxFeedBytes = config.MaxFrameBytes = 67108864u;
    config.MaxValues = config.MaxContainerItems = 100000;
    if (!xredisReaderCreate(&config, proceed, NULL, &reader)) return false;
    bool ok = xredisReaderFeed(reader, (xbytesview){wire, sizeof(wire) - 1u}, &used) == XREDIS_READER_READY;
    return xredisReaderDestroy(reader) && ok && used == sizeof(wire) - 1u;
}

double redisCompatRun(int scenario, size_t count)
{
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i)
        if (!(scenario == 2 ? complete() : encode(scenario == 1))) return -1;
    return xrtTimer() - start;
}
