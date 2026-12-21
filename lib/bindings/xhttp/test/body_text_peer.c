#include "body_text_peer.h"
#include <stdlib.h>
#include <string.h>

static int64_t xhttpTextReleaseCount;

void* xhttpTestOwnedText(xstrview value)
{
    char* result = malloc(value.Size + 1);
    if (!result) return NULL;
    if (value.Size) memcpy(result, value.Data, value.Size);
    result[value.Size] = 0;
    return result;
}

void xhttpTestFreeText(void* data)
{
    if (!data) abort();
    ++xhttpTextReleaseCount;
    free(data);
}

int64_t xhttpTestReleasedText(void)
{
    return xhttpTextReleaseCount;
}
