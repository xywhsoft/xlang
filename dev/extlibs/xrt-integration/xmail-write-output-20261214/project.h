#include "xlang_xmail.h"

/* Diagnostic only. Give the original bool its own physical output slot. */
static inline void projectWrite(const void* data, size_t length, size_t width,
    char* output, size_t capacity, bool* ok, size_t* size)
{
    *ok = xrtMailBase64Write(data, length, width, output, capacity, size);
}

/* The compiler must understand ownership before accepting the third slot. */
static inline void projectWriteError(const void* data, size_t length, size_t width,
    char* output, size_t capacity, bool* ok, size_t* size, xerror** diagnostic)
{
    *ok = xrtMailBase64Write(data, length, width, output, capacity, size);
    *diagnostic = xrtTakeError();
}
