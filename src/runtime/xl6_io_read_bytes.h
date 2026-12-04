#ifndef XL6_IO_READ_BYTES_H
#define XL6_IO_READ_BYTES_H
#include "xl6_io_private.inc"

/* Compile the same reader with either the language bytes result or a private
 * owned span. Keep the old bytes boundary free of any extra call or carrier. */
#ifdef XL6_IO_READ_AS_SPAN
#define XL6_IO_READ_OUT , xbytesview* output
#define XL6_IO_READ_INIT() (*output = (xbytesview){0})
#define XL6_IO_READ_FAILURE false
#define XL6_IO_READ_RETURN(Data, Size) do { *output = (xbytesview){(Data), (Size)}; return true; } while (0)
#else
#define XL6_IO_READ_OUT
#define XL6_IO_READ_INIT() ((void)0)
#define XL6_IO_READ_FAILURE NULL
#define XL6_IO_READ_RETURN(Data, Size) do { \
    xvalue* result = xrtValueBytesTake(&(Data), (Size)); \
    xrtFree(Data); \
    return result; \
} while (0)
#endif

#endif
