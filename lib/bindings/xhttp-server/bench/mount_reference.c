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

bool mountBenchDefaults(int count)
{
    for (int i = 0; i < count; ++i) {
        xhttpstaticserveconfig config;
        xrtHttpStaticServeConfigInit(&config);
        if (!xrtStrEqual(config.Path.Mount, XRT_STR_LITERAL("/")) ||
            config.Path.Flags != XHTTP_STATIC_PATH_PORTABLE ||
            config.Reply.Plan.MaxRanges != 16 || config.Reply.Plan.MergeGap ||
            config.Reply.ContentType.Size || config.Reply.CacheControl.Size || config.Reply.Boundary.Size ||
            config.IndexCount != 1 || !xrtStrEqual(config.Indexes[0], XRT_STR_LITERAL("index.html")))
            return false;
    }
    return true;
}
