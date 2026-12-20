#ifndef XLANG_XHTTP_STAGING_H
#define XLANG_XHTTP_STAGING_H

#include "xlang_xhttp_headers.h"
#include <string.h>

/* Writers keep lengths, never interior pointers, between appends.
 * A failed growth leaves the original storage and capacity intact. */
static inline void* xl6XhttpGrow(void* data, void* embedded, size_t used, size_t needed,
                                 size_t stride, size_t* capacity)
{
    if (needed <= *capacity) return data;
    if (needed > SIZE_MAX / stride) {
        xrtSetErrorKind(XERR_RANGE);
        return NULL;
    }
    size_t next = *capacity <= SIZE_MAX / stride / 2 ? *capacity * 2 : needed;
    if (next < needed) next = needed;
    void* block = xrtMalloc(next * stride);
    if (!block) return NULL;
    if (used) memcpy(block, data, used * stride);
    if (data != embedded) xrtFree(data);
    *capacity = next;
    return block;
}

/* Large native arrays reuse one aligned heap block. Small ones use
 * typed stack arrays in the caller. The block never escapes a write. */
static inline void* xl6XhttpScratch(void** scratch, size_t* capacity, size_t needed)
{
    if (needed > *capacity) {
        void* block = xrtMalloc(needed);
        if (!block) return NULL;
        if (*scratch) xrtFree(*scratch);
        *scratch = block;
        *capacity = needed;
    }
    memset(*scratch, 0, needed);
    return *scratch;
}

#endif
