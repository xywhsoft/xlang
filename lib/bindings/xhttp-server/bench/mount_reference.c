#include "mount_reference.h"

void mountBenchHeap(MountHeap* result)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *result = (MountHeap){snapshot.AllocCount, snapshot.ReallocCount};
}

bool mountBenchRead(xfuture* future, int task, int count)
{
    for (int i = 0; i < count; ++i) {
        if (task == 0) {
            if (xrtFutureState(future) != XFUTURE_RESOLVED) return false;
        } else if (task == 1) {
            if (xrtFutureWaitFor(future, 0) != XWAIT_OK) return false;
        } else {
            xfutureresult result = {0};
            if (!xrtFutureResult(future, &result) || result.State != XFUTURE_RESOLVED || !result.Value) return false;
            xhttpstaticfile* file = xrtHttpStaticFileRef(result.Value);
            if (!file) return false;
            xrtHttpStaticFileDestroy(file);
        }
    }
    return true;
}
