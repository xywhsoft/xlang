#include "client_reference.h"
#include <string.h>

int xhttpClientBenchUpgrade(const xfuture* completed, XhttpClientMeasurement* output)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    xfutureresult futureResult;
    if (!xrtFutureResult(completed, &futureResult) || futureResult.State != XFUTURE_RESOLVED) return 0;
    xhttpresult* result = xrtHttpResultRef(futureResult.Value);
    if (!result) return 0;
    bool upgraded = xrtHttpResultUpgraded(result) && xrtHttpResultBuffered(result) == 3;
    xnetstream* stream = xrtHttpResultTakeTcp(result);
    xrtHttpResultDestroy(result);
    if (!stream) return 0;

    xfuture* read = xrtNetStreamRecvAsync(stream, 3);
    uint64 checksum = 0;
    if (upgraded && read && xrtFutureWaitFor(read, 5000) == XWAIT_OK &&
        xrtFutureResult(read, &futureResult) && futureResult.State == XFUTURE_RESOLVED) {
        xnetbytes* bytes = xrtNetBytesRef(futureResult.Value);
        if (bytes) {
            xbytesview view = xrtNetBytesView(bytes);
            if (view.Size == 3) {
                uint8* copy = xrtMalloc(view.Size);
                if (copy) {
                    memcpy(copy, view.Data, view.Size);
                    if (!memcmp(copy, "RAW", 3)) checksum = view.Size + copy[0];
                    xrtFree(copy);
                }
            }
            xrtNetBytesDestroy(bytes);
        }
    }
    if (read) xrtFutureDestroy(read);
    bool aborted = xrtNetStreamAbort(stream);
    xrtNetStreamDestroy(stream);
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *output = (XhttpClientMeasurement){elapsed, after.AllocCount - before.AllocCount,
        after.ReallocCount - before.ReallocCount, checksum};
    return before.Enabled && after.Enabled && aborted && checksum == 85;
}
