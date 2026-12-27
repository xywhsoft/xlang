/* Compile this translation unit in place of libtcc.c for the PE I/O test DLL.
 * No test hook or environment lookup is linked into production TCC. */
#define ONE_SOURCE 1
#include "tcc.h"

static FILE *image;
static unsigned flushes;
static int seeking;

static int fail_at(const char *point)
{
    char selected[32];
    DWORD n = GetEnvironmentVariableA("XL_TEST_PE_IO", selected, sizeof selected);
    return n && n < sizeof selected && !strcmp(selected, point);
}

static size_t test_write(const void *data, size_t size, size_t count, FILE *stream)
{
    int interrupt = 0;
    if (!image && size == 1 && count >= 2 && !memcmp(data, "MZ", 2)) {
        image = stream;
        flushes = 0;
        seeking = 0;
        interrupt = fail_at("header");
    } else if (image && image == stream && size == 1 && count) {
        if (seeking)
            interrupt = fail_at("checksum");
        else if (count >= 4096)
            interrupt = fail_at("section");
        else if (count <= 256 && !memcmp(data, (unsigned char[256]){0}, count))
            interrupt = fail_at("padding");
    }
    if (interrupt) {
        size_t done = fwrite(data, size, count - 1, stream);
        errno = ENOSPC;
        return done;
    }
    return fwrite(data, size, count, stream);
}

static int test_seek(FILE *stream, long offset, int origin)
{
    if (image && stream == image) {
        seeking = 1;
        if (fail_at("seek")) {
            errno = EIO;
            return -1;
        }
    }
    return fseek(stream, offset, origin);
}

static int test_flush(FILE *stream)
{
    if (image && stream == image && fail_at(++flushes == 1 ? "flush" : "final-flush")) {
        errno = ENOSPC;
        return EOF;
    }
    return fflush(stream);
}

static int test_close(FILE *stream)
{
    int is_image = image && stream == image;
    int rc = fclose(stream);
    if (is_image) {
        image = NULL;
        /* A second error must not mask the initial short write. */
        if (fail_at("close") || fail_at("section")) {
            errno = EACCES;
            return EOF;
        }
    }
    return rc;
}

#define fwrite test_write
#define fseek test_seek
#define fflush test_flush
#undef fclose
#define fclose test_close
#include "libtcc.c"
