#include "source_reference.h"

void sourceSample(SourceSample* result)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *result = (SourceSample){xrtTimer(), heap.AllocCount, heap.ReallocCount};
}

/* Open and adopt the same descriptor directly. The language variants
 * compare two ways of producing this same body against this one baseline. */
static bool makeBody(xtaskpool* pool, xroot root, bool multipart)
{
    xfileoptions options;
    xrtFileOptionsInit(&options);
    options.Flags = XFILE_READ;
    xfile file = xrtRootFileOpen(root, "sample.txt", &options);
    if (!file) return false;
    xfileinfo info;
    if (!xrtFileStat(file, &info) || info.Type != XFILE_TYPE_FILE ||
        !(info.Available & XFILE_INFO_SIZE) || info.Size != 10) {
        xrtClose(file);
        return false;
    }
    xasyncfile* owner = xrtAsyncFileAdopt(pool, file);
    if (!owner) {
        xrtClose(file);
        return false;
    }
    static const xhttpbyterange parts[] = {{0, 1}, {7, 8}};
    xhttpbody* body = multipart ?
        xrtHttpStaticMultipartBodyAdopt(owner, parts, 2, info.Size,
            XRT_STR_LITERAL("text/plain"), XRT_STR_LITERAL("parts")) :
        xrtHttpBodyFileAdopt(owner, 3, 4, NULL);
    if (!body) {
        xrtFutureDestroy(xrtAsyncFileClose(owner));
        return false;
    }
    uint64 length = xrtHttpBodyLength(body);
    xrtHttpBodyDestroy(body);
    return multipart ? length > 10 : length == 4;
}

void sourceRead(const char* path, bool multipart, int n, SourceSample* cold, SourceSample* warm)
{
    cold->Seconds = warm->Seconds = -1;
    xtaskpoolconfig config = {.Threads = 1, .QueueLimit = 32};
    xroot root = xrtRootOpen(path);
    if (!root) return;
    xtaskpool* pool = xrtTaskPoolCreate(&config);
    if (pool) {
        for (int pass = 0; pass < 2; ++pass) {
            SourceSample before, after;
            sourceSample(&before);
            for (int i = 0; i < (pass ? n : 1); ++i)
                if (!makeBody(pool, root, multipart)) goto cleanup;
            sourceSample(&after);
            *(pass ? warm : cold) = (SourceSample){after.Seconds - before.Seconds,
                after.Allocations - before.Allocations, after.Reallocations - before.Reallocations};
        }
cleanup:
        if (!xrtTaskPoolClose(pool) || xrtTaskPoolWait(pool) != XWAIT_OK || !xrtTaskPoolDestroy(pool))
            warm->Seconds = -1;
    }
    if (!xrtRootClose(root)) warm->Seconds = -1;
}
