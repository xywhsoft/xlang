#include "form_info_reference.h"

void partHeap(PartHeap* output)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *output = (PartHeap){snapshot.AllocCount, snapshot.ReallocCount};
}

bool uploadReference(const xformdata* form, size_t count)
{
    const xstrview name = {.Data = "upload", .Size = 6};
    for (size_t i = 0; i < count; ++i) {
        size_t cursor = 0;
        uint64 total = 0;
        int files = 0;
        for (;;) {
            xformdatapart part;
            xhttpnext status = xrtFormDataFind(form, name, &cursor, &part);
            if (status == XHTTP_NEXT_END) break;
            if (status != XHTTP_NEXT_ITEM) return false;
            if (part.Flags & XFORM_DATA_PART_FILENAME) {
                ++files;
                total += part.Length;
            }
        }
        if (files != 2 || total != 5) return false;
    }
    return true;
}
