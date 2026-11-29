#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "platform/file_rename.h"
#include "platform/path.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SNAPSHOT_LIMIT (512u * 1024u * 1024u)

static int fail(xide_model_error* error, int code, const char* message)
{
    if(error) {
        error->code = code;
        snprintf(error->message, sizeof(error->message), "%s", message);
    }
    return 0;
}

static uint64_t nanoseconds(struct timespec value)
{
    return (uint64_t)value.tv_sec * UINT64_C(1000000000) + (uint64_t)value.tv_nsec;
}

static xide_file_snapshot metadata(const struct stat* value)
{
    return (xide_file_snapshot){
        .length = (uint64_t)value->st_size,
        .index = (uint64_t)value->st_ino,
        .lastWrite = nanoseconds(value->st_mtim),
        .volume = (uint64_t)value->st_dev,
        .lastChange = nanoseconds(value->st_ctim),
        .attributes = (uint32_t)value->st_mode,
    };
}

static int sameMetadata(const xide_file_snapshot* a, const xide_file_snapshot* b)
{
    return a->length == b->length && a->index == b->index && a->lastWrite == b->lastWrite &&
           a->volume == b->volume && a->lastChange == b->lastChange && a->attributes == b->attributes;
}

int xideFileSnapshotEqual(const xide_file_snapshot* a, const xide_file_snapshot* b)
{
    return a && b && sameMetadata(a, b) && !memcmp(a->sha256, b->sha256, sizeof(a->sha256));
}

static int readSnapshot(int fd, const char* path, xide_file_snapshot* out, xide_model_error* error)
{
    struct stat before, after, current;
    if(fstat(fd, &before) != 0) return fail(error, XIDE_MODEL_IO, "Cannot stat the open snapshot file.");
    if(!S_ISREG(before.st_mode)) return fail(error, XIDE_MODEL_INVALID, "File snapshot requires a regular file.");
    if(before.st_size < 0 || (uint64_t)before.st_size > SNAPSHOT_LIMIT)
        return fail(error, XIDE_MODEL_INVALID, "File snapshot exceeds the 512 MiB inspection limit.");
    xide_file_snapshot snapshot = metadata(&before);

    xsha256 hash;
    unsigned char block[65536];
    xrtSha256Init(&hash);
    int okay = 1;
    uint64_t remaining = snapshot.length;
    while(okay && remaining) {
        size_t want = remaining < sizeof(block) ? (size_t)remaining : sizeof(block);
        ssize_t n = read(fd, block, want);
        if(n < 0 && errno == EINTR) continue;
        if(n <= 0) return fail(error, XIDE_MODEL_IO, "Cannot read the complete file snapshot.");
        okay = xrtSha256Update(&hash, block, (size_t)n);
        remaining -= (uint64_t)n;
    }
    if(!okay || !xrtSha256Final(&hash, snapshot.sha256))
        return fail(error, XIDE_MODEL_IO, "Cannot compute the file snapshot SHA-256.");

    if(fstat(fd, &after) != 0) return fail(error, XIDE_MODEL_IO, "Cannot recheck the open snapshot file.");
    if(stat(path, &current) != 0) return fail(error, XIDE_MODEL_CONFLICT, "Snapshot path changed during inspection.");
    xide_file_snapshot afterRead = metadata(&after), atPath = metadata(&current);
    if(!sameMetadata(&snapshot, &afterRead) || !sameMetadata(&snapshot, &atPath))
        return fail(error, XIDE_MODEL_CONFLICT, "Snapshot file content or identity changed during inspection.");
    *out = snapshot;
    return 1;
}

int xideFileSnapshotInspect(const char* source, xide_file_snapshot* out, xide_model_error* error)
{
    if(error) memset(error, 0, sizeof(*error));
    if(!out) return fail(error, XIDE_MODEL_INVALID, "File snapshot output is required.");
    char* path = xidePathNativeUtf8(source);
    if(!path) return fail(error, XIDE_MODEL_INVALID, "File snapshot path is missing or invalid UTF-8.");
    /* Opening a FIFO during inspection must not block the analysis worker.
       Symlinked shared libraries are allowed and the opened target is pinned. */
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    int result = fd < 0 ? fail(error, XIDE_MODEL_IO, "Cannot open the file for snapshot inspection.")
                        : readSnapshot(fd, path, out, error);
    if(fd >= 0) close(fd);
    free(path);
    return result;
}
