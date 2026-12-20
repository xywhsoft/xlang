#include "compress_reference.h"

void compressBenchHeap(CompressHeap* result)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *result = (CompressHeap){snapshot.AllocCount, snapshot.ReallocCount};
}

bool compressBenchRead(const xhttpacceptencoding* accept, const xhttpreply* input,
    const xhttpreplycompressconfig* config, int expected, int count)
{
    for (int i = 0; i < count; ++i) {
        xhttpreply* output = NULL;
        xhttpreplycompressstatus result = xrtHttpReplyCompress(accept, XRT_STR_LITERAL("GET"), input, config, &output);
        bool ok = (int)result == expected && (output != NULL) == (expected != XHTTP_REPLY_COMPRESS_SKIP);
        if (output) xrtHttpReplyDestroy(output);
        if (!ok) return false;
    }
    return true;
}
