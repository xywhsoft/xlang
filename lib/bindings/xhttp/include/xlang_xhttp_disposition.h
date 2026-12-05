#ifndef XLANG_XHTTP_DISPOSITION_H
#define XLANG_XHTTP_DISPOSITION_H

#include "xlang_xhttp_multipart.h"

static inline int xl6XhttpContentDispositionParse(xbytesview input, XL6XhttpDisposition* output)
{
    xcontentdisposition native;
    if (!xrtHttpContentDispositionParse(xl6XhttpBytesAsTextView(input), &native)) return 0;
    *output = xl6XhttpDispositionView(&native, input);
    return 1;
}

static inline int xl6XhttpContentDispositionParam(xbytesview input, const XL6XhttpDisposition* view,
    xbytesview name, int* status, XL6XhttpMultipartParam* output)
{
    xcontentdisposition native;
    xhttpparam parameter = {0};
    if (!xl6XhttpRestoreDisposition(view, input, &native)) return -1;
    *status = xrtHttpContentDispositionParam(&native, xl6XhttpBytesAsTextView(name), &parameter);
    *output = xl6XhttpMultipartParamView(&parameter, input);
    return *status == XHTTP_NEXT_ERROR ? -1 : 0;
}

#define XL6_XHTTP_DISPOSITION_OUTPUT(Name) \
static inline int xl6XhttpContentDisposition##Name##Write(xbytesview input, const XL6XhttpDisposition* view, \
    void* output, size_t capacity, size_t* size) \
{ \
    *size = 0; \
    xcontentdisposition native; \
    if (!xl6XhttpRestoreDisposition(view, input, &native)) return -1; \
    bool written = xrtHttpContentDisposition##Name##Write(&native, output, capacity, size); \
    return xl6XhttpMultipartWriteStatus(written, capacity, size); \
} \
static inline int xl6XhttpContentDisposition##Name##Build(xbytesview input, const XL6XhttpDisposition* view, \
    char** output, size_t* size) \
{ \
    *output = NULL; \
    xcontentdisposition native; \
    if (!xl6XhttpRestoreDisposition(view, input, &native)) return -1; \
    *output = xrtHttpContentDisposition##Name##Build(&native, size); \
    return *output ? 0 : -1; \
}
XL6_XHTTP_DISPOSITION_OUTPUT()
XL6_XHTTP_DISPOSITION_OUTPUT(FileName)
#undef XL6_XHTTP_DISPOSITION_OUTPUT

#endif
