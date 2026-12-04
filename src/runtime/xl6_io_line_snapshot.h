#ifndef XL6_IO_LINE_SNAPSHOT_H
#define XL6_IO_LINE_SNAPSHOT_H
#include <string.h>

typedef struct xlir_io_lines {
    xlinereader* stream;
    xlineview view;
    bool hasLine;
    unsigned origin;
    xrtownershipref contextOwner;
} xlir_io_lines;

/* The line buffer may be reused on advance or freed on close. */
static inline bool xl6IoLinesSnapshot(void* handle, xbytesview* output)
{
    const xlir_io_lines* lines = handle;
    if (!lines || !lines->hasLine) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    const xstrview text = lines->view.Text;
    unsigned char* data = xrtMalloc(text.Size ? text.Size : 1);
    if (!data) return false;
    if (text.Size) memcpy(data, text.Data, text.Size);
    *output = (xbytesview){data, text.Size};
    return true;
}
#endif
