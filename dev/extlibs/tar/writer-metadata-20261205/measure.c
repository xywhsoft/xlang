#define XRT_MODULE_FILE_WHOLE
#define XRT_MODULE_IO_BUFFER
#include "include/xrt_tar.h"
#include <stdio.h>
#include <string.h>

static bool add_files(xrttarwriter* writer, bool extended)
{
    xrttarentry entry;
    char name[180];
    xrtTarEntryInit(&entry);
    entry.sName = name;
    entry.iMode = 0644u;
    if (!extended) {
        for (unsigned i = 0; i < 4096; ++i) {
            snprintf(name, sizeof(name), "file-%04u.txt", i);
            if (!xrtTarWriterAdd(writer, &entry, "x", 1u)) return false;
        }
        return true;
    }

    memset(name, 'p', 155u);
    memcpy(name + 155u, "/base.txt", sizeof("/base.txt"));
    if (!xrtTarWriterAdd(writer, &entry, "prefix", 6u)) return false;
    memset(name, 'n', 120u);
    name[120] = 0;
    entry.iUID = UINT64_MAX;
    entry.iGID = (uint64)INT64_MAX + 1u;
    entry.iMTime = -1;
    entry.sUserName = "a-long-user-name-over-32-test-byte";
    entry.sGroupName = "a-long-group-name-over-32-test-byte";
    if (!xrtTarWriterAdd(writer, &entry, "pax", 3u)) return false;
    char link[121];
    memcpy(link, name, sizeof(link));
    memcpy(name, "link.txt", sizeof("link.txt"));
    entry.iType = XRT_TAR_ENTRY_HARDLINK;
    entry.sLinkName = link;
    return xrtTarWriterAdd(writer, &entry, NULL, 0u);
}

int main(int argc, char** argv)
{
    xbuffer storage;
    xrttaroptions options;
    xmemdebugsnapshot before, after;
    xwriter* stream;
    xrttarwriter* writer;
    bool extended, ok;
    if (argc != 3 || !xrtMemDebugEnabled()) return 2;
    extended = strcmp(argv[1], "extended") == 0;
    if (!xrtBufferInit(&storage) || !xrtBufferReserve(&storage,
        extended ? 8192u : 4097u * 1024u)) return 2;
    xrtTarOptionsInit(&options);
    options.bAllowHardlinks = true;
    stream = xrtWriterFromBuffer(&storage);
    writer = stream != NULL ? xrtTarWriterCreate(stream, false, &options) : NULL;
    if (writer == NULL) return 2;

    xrtMemDebugSnapshot(&before);
    ok = add_files(writer, extended);
    xrtMemDebugSnapshot(&after);
    if (ok) ok = xrtTarWriterClose(writer) && xrtFileWriteAll(argv[2], xrtBufferView(&storage));
    if (ok) printf("%s: bytes=%zu alloc=%llu realloc=%llu\n", argv[1], storage.Size,
        (unsigned long long)(after.AllocCount - before.AllocCount),
        (unsigned long long)(after.ReallocCount - before.ReallocCount));
    xrtTarWriterDestroy(writer);
    (void)xrtWriterDestroy(stream);
    xrtBufferUnit(&storage);
    return ok ? 0 : 1;
}
