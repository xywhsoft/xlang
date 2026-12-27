#include "form_index_reference.h"
#include <string.h>

void formIndexHeap(FormIndexHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (FormIndexHeap){heap.AllocCount, heap.ReallocCount};
}

bool formIndexReset(void* data, size_t size)
{
    static const char input[] = "name=hot+tea&sample=%00%FF";
    if (size != sizeof(input) - 1) return false;
    memcpy(data, input, size);
    return true;
}

bool formIndexReference(void* data, size_t size, size_t count, bool measure)
{
    xformfield fields[2];
    for (size_t i = 0; i < count; ++i) {
        size_t used;
        if (measure) {
            if (!xrtFormParse(data, size, NULL, 0, &used, NULL) || used != 2) return false;
        } else {
            if (!formIndexReset(data, size) ||
                !xrtFormParse(data, size, fields, 2, &used, NULL) || used != 2) return false;
            const xbytesview value = fields[1].Value;
            if (value.Size != 2 || value.Data[0] != 0 || value.Data[1] != 255) return false;
        }
    }
    return true;
}
