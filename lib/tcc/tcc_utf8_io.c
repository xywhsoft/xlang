#define TCC_UTF8_IO_NO_REMAP

#include "tcc_utf8_io.h"

#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <string.h>
#include <sys/stat.h>
#include <stdarg.h>
#include <stdlib.h>
#include <wchar.h>
#include <windows.h>

static wchar_t *tcc_utf8_to_wide(const char *text)
{
    int count;
    wchar_t *wide;

    if (text == NULL) {
        text = "";
    }

    count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, NULL, 0);
    if (count <= 0) {
        errno = EINVAL;
        return NULL;
    }

    wide = (wchar_t *)malloc((size_t)count * sizeof(wchar_t));
    if (wide == NULL) {
        errno = ENOMEM;
        return NULL;
    }

    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide, count) <= 0) {
        free(wide);
        errno = EINVAL;
        return NULL;
    }
    return wide;
}

void *tcc_utf8_load_dll(const char *path)
{
    wchar_t *wide = tcc_utf8_to_wide(path);
    HMODULE module = NULL;
    if (wide == NULL)
        return NULL;

    if (wcspbrk(wide, L"/\\") == NULL && (!wide[0] || wide[1] != L':')) {
        module = LoadLibraryW(wide);
    } else {
        /* An explicit image path supplies a private directory for imports.
         * Keep that search local to this load and its dependencies. */
        DWORD capacity = GetFullPathNameW(wide, 0, NULL, NULL);
        if (capacity) {
            wchar_t *full = malloc((size_t)capacity * sizeof(*full));
            if (full != NULL) {
                DWORD size = GetFullPathNameW(wide, capacity, full, NULL);
                if (size && size < capacity) {
                    module = LoadLibraryExW(full, NULL,
                        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
                    if (module == NULL && GetLastError() == ERROR_MOD_NOT_FOUND)
                        module = LoadLibraryW(full);
                }
                free(full);
            }
        }
    }
    free(wide);
    return module;
}

int tcc_utf8_open(const char *path, int flags, ...)
{
    wchar_t *wide;
    int mode;
    int fd;

    mode = 0;
    if ((flags & O_CREAT) != 0) {
        va_list ap;
        va_start(ap, flags);
        mode = va_arg(ap, int);
        va_end(ap);
    }

    wide = tcc_utf8_to_wide(path);
    if (wide == NULL) {
        return -1;
    }

    fd = _wopen(wide, flags, mode);
    free(wide);
    return fd;
}

FILE *tcc_utf8_fopen(const char *path, const char *mode)
{
    wchar_t *widePath;
    wchar_t *wideMode;
    FILE *file;

    widePath = tcc_utf8_to_wide(path);
    wideMode = tcc_utf8_to_wide(mode);
    if (widePath == NULL || wideMode == NULL) {
        free(widePath);
        free(wideMode);
        return NULL;
    }

    file = _wfopen(widePath, wideMode);
    free(widePath);
    free(wideMode);
    return file;
}

int tcc_utf8_unlink(const char *path)
{
    wchar_t *wide;
    int rc;

    wide = tcc_utf8_to_wide(path);
    if (wide == NULL) {
        return -1;
    }

    rc = _wunlink(wide);
    free(wide);
    return rc;
}

// Open a local pipe directly. Stage regular files beside the destination so
// a failed write or close never truncates a previously usable executable.
FILE *tcc_utf8_pe_open(TCCPeOutput *out, const char *path)
{
    wchar_t *name = tcc_utf8_to_wide(path);
    wchar_t *leaf = NULL;
    DWORD capacity, length;
    int fd, saved;
    FILE *file;

    if (!name)
        return NULL;
    if (!_wcsnicmp(name, L"\\\\.\\pipe\\", 9) || !_wcsnicmp(name, L"\\\\?\\pipe\\", 9)) {
        file = _wfopen(name, L"wb");
        free(name);
        return file;
    }
    capacity = GetFullPathNameW(name, 0, NULL, NULL);
    if (!capacity) {
        free(name);
        errno = EINVAL;
        return NULL;
    }
    out->target = malloc((size_t)capacity * sizeof(wchar_t));
    if (!out->target) {
        free(name);
        errno = ENOMEM;
        return NULL;
    }
    length = GetFullPathNameW(name, capacity, out->target, &leaf);
    free(name);
    if (!length || length >= capacity || !leaf || !*leaf ||
        !_wcsnicmp(out->target, L"\\\\.\\", 4)) {
        errno = EINVAL;
        goto fail;
    }
    // Do not replace symbolic links, directories, or read-only destinations.
    DWORD attr = GetFileAttributesW(out->target);
    if (attr != INVALID_FILE_ATTRIBUTES &&
        (attr & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY))) {
        errno = EACCES;
        goto fail;
    }
    size_t prefix = (size_t)(leaf - out->target);
    out->temp = malloc((prefix + 40) * sizeof(wchar_t));
    if (!out->temp) {
        errno = ENOMEM;
        goto fail;
    }
    memcpy(out->temp, out->target, prefix * sizeof(wchar_t));
    for (unsigned i = 0; i < 128; i++) {
        if (_snwprintf(out->temp + prefix, 40, L".tcc-%lu-%u.tmp", GetCurrentProcessId(), i) < 0) {
            errno = EINVAL;
            goto fail;
        }
        if (!_wcsicmp(out->target, out->temp))
            continue;
        fd = _wopen(out->temp, _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY | _O_NOINHERIT,
                    _S_IREAD | _S_IWRITE);
        if (fd == -1) {
            if (errno == EEXIST)
                continue;
            goto fail;
        }
        file = _fdopen(fd, "wb");
        if (file)
            return file;
        saved = errno;
        _close(fd);
        _wunlink(out->temp);
        errno = saved;
        goto fail;
    }
    errno = EEXIST;
fail:
    saved = errno;
    free(out->temp);
    free(out->target);
    errno = saved;
    return NULL;
}

// Called exactly once after closing a stream returned by tcc_utf8_pe_open.
int tcc_utf8_pe_finish(TCCPeOutput *out, int error)
{
    if (out->temp) {
        if (!error && !MoveFileExW(out->temp, out->target, MOVEFILE_REPLACE_EXISTING)) {
            DWORD code = GetLastError();
            error = (code == ERROR_ACCESS_DENIED || code == ERROR_SHARING_VIOLATION)
                ? EACCES : EIO;
        }
        if (error)
            _wunlink(out->temp);
        free(out->temp);
        free(out->target);
    }
    return error;
}
