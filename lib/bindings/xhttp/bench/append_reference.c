#include "append_reference.h"

void appendHeap(AppendHeap* output)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *output = (AppendHeap){snapshot.AllocCount, snapshot.ReallocCount};
}

bool appendReference(xqueryparams* params, bool malformed, size_t count)
{
    xstrview text = malformed ? (xstrview){"a=1&b=%GG", 9} : (xstrview){"", 0};
    for (size_t i = 0; i < count; ++i) {
        size_t offset = 0;
        bool ok = xrtQueryParamsParseAppend(params, text, &offset);
        if (malformed) {
            if (ok || offset != 6 || xrtErrorKind(xrtGetError()) != XERR_VALUE) return false;
            xrtClearError();
        } else if (!ok || offset != 0 || xrtGetError()) {
            return false;
        }
    }
    return true;
}
