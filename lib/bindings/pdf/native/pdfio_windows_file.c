#include "pdfio_windows_file.h"
#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <windows.h>

static wchar_t *wide_filename(const char *path)
{
    int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (size == 0) {
        errno = EINVAL;
        return NULL;
    }
    wchar_t *filename = malloc((size_t)size * sizeof(*filename));
    if (!filename) {
        errno = ENOMEM;
        return NULL;
    }
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, filename, size) == 0) {
        free(filename);
        errno = EINVAL;
        return NULL;
    }
    return filename;
}

int xl_pdfio_open_utf8(const char *path, int flags, ...)
{
    wchar_t *filename = wide_filename(path);
    if (!filename) return -1;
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

int xl_pdfio_unlink_utf8(const char *path)
{
    wchar_t *filename = wide_filename(path);
    if (!filename) return -1;
    int status = _wunlink(filename);
    int saved_error = errno;
    free(filename);
    errno = saved_error;
    return status;
}

const char *xl_pdfio_temp_directory(char *path, size_t capacity)
{
    wchar_t directory[4096];
    DWORD count = sizeof(directory) / sizeof(directory[0]);
    DWORD length = GetEnvironmentVariableW(L"TEMP", directory, count);
    if (!length) length = GetTempPathW(count, directory);
    if (!length || length >= count || capacity > INT_MAX ||
        !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, directory, -1, path, (int)capacity, NULL, NULL)) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    return path;
}
