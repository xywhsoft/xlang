#include "reference.h"

void xwsGroupBenchHeap(GroupBenchHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (GroupBenchHeap){heap.AllocCount, heap.ReallocCount};
}

bool xwsGroupBenchBatch(xwsgroup* group, xstrview text, int repetitions)
{
    for (int message = 0; message < repetitions; ++message) {
        xwsgroupop* operation = xrtWsGroupTextAsync(group, text);
        if (!operation) return false;
        bool ok = xrtWsGroupOpWaitFor(operation, 5000) == XWAIT_OK;
        for (size_t index = 0; index < 2 && ok; ++index) {
            xwsgroupopresult result;
            ok = xrtWsGroupOpResult(operation, index, &result) && result.State == XWS_GROUP_OP_RESOLVED && !result.Error;
        }
        xrtWsGroupOpDestroy(operation);
        if (!ok) return false;
    }
    return true;
}

bool xwsGroupBenchRead(const xwsgroupop* operation, int repetitions)
{
    for (int i = 0; i < repetitions; ++i) {
        for (size_t index = 0; index < 2; ++index) {
            xwsgroupopresult result;
            if (!xrtWsGroupOpResult(operation, index, &result) ||
                result.State != XWS_GROUP_OP_RESOLVED || result.Error) return false;
        }
    }
    return true;
}
