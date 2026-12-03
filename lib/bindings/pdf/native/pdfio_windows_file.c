#include "pdfio_windows_file.h"
#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <windows.h>

int xl_pdfio_open_utf8(const char *path, int flags, ...)
{
    int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (size == 0) {
        errno = EINVAL;
        return -1;
    }
    wchar_t *filename = malloc((size_t)size * sizeof(*filename));
    if (!filename) {
        errno = ENOMEM;
        return -1;
    }
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, filename, size) == 0) {
        free(filename);
        errno = EINVAL;
        return -1;
    }
    int mode = 0;
    if (flags & O_CREAT) {
        va_list args;
        va_start(args, flags);
        mode = va_arg(args, int);
        va_end(args);
    }
    int fd = _wopen(filename, flags, mode);
    int saved_error = errno;
    free(filename);
    errno = saved_error;
    return fd;
}
