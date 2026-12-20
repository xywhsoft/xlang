#include "file_reference.h"

void fileBenchHeap(FileHeap* result)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *result = (FileHeap){snapshot.AllocCount, snapshot.ReallocCount};
}

bool fileBenchRead(xhttpstaticfile* file, int task, int count)
{
    for (int i = 0; i < count; ++i) {
        if (task == 0) {
            if (xrtHttpStaticFileSize(file) != 6) return false;
        } else if (task == 1) {
            const xfileinfo* info = xrtHttpStaticFileInfo(file);
            if (!info || info->Size != 6) return false;
        } else if (task == 2) {
            const xhttprepresentation* facts = xrtHttpStaticFileRepresentation(file);
            if (!facts || !facts->Exists || !facts->HasETag || !facts->ETag.Weak || !facts->ETag.Opaque.Size) return false;
        } else {
            xhttpstaticfile* copy = xrtHttpStaticFileRef(file);
            if (!copy) return false;
            xrtHttpStaticFileDestroy(copy);
        }
    }
    return true;
}
