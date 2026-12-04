#ifndef XL6_IO_PATH_H
#define XL6_IO_PATH_H
#include <string.h>

static inline const char* xl6IoPath(xstrview path)
{
    if (!path.Data) { xrtSetErrorKind(XERR_ARGUMENT); return NULL; }
    if (memchr(path.Data, 0, path.Size)) { xrtSetErrorKind(XERR_VALUE); return NULL; }
    return path.Data;
}

static inline void xl6IoRestoreFailure(xerror* error)
{
    xrtClearError();
    xrtSetErrorTake(error);
}
#endif
