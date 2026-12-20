#include "future_reference.h"

void futureBenchHeap(FutureHeap* result)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *result = (FutureHeap){snapshot.AllocCount, snapshot.ReallocCount};
}

bool futureBenchRead(xfuture* future, int task, int count)
{
    for (int i = 0; i < count; ++i) {
        if (task == 0) {
            if (xrtFutureState(future) != XFUTURE_RESOLVED) return false;
        } else if (task == 1) {
            if (xrtFutureWaitFor(future, 0) != XWAIT_OK) return false;
        } else {
            xfutureresult result = {0};
            if (!xrtFutureResult(future, &result) || result.State != XFUTURE_RESOLVED || !result.Value) return false;
            xhttpbody* body = xrtHttpBodyRef(result.Value);
            if (!body) return false;
            xrtHttpBodyDestroy(body);
        }
    }
    return true;
}
