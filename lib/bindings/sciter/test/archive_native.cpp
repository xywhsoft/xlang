#ifdef XL_SCITER_TEST_STANDARD
#include "../native/sciter_standard.cpp"
#else
#include "../native/sciter_legacy.cpp"
#endif

#include <cassert>
#include <cstdio>

thread_local size_t sciter_active_callbacks = 0;

namespace {
const BYTE *backing;
int closes;
bool refuse_open;
bool refuse_close;

HSARCHIVE SCAPI retain_archive(LPCBYTE data, UINT length)
{
    assert(!backing && length == 4 && std::memcmp(data, "A\0BC", 4) == 0);
    if (refuse_open) return nullptr;
    backing = data;
    return reinterpret_cast<HSARCHIVE>(&closes);
}

SBOOL SCAPI fetch_item(HSARCHIVE archive, LPCWSTR name, LPCBYTE *data, UINT *length)
{
    assert(archive == reinterpret_cast<HSARCHIVE>(&closes));
    assert(backing && !std::memcmp(backing, "A\0BC", 4));
    *data = nullptr;
    *length = 0;
    if (name[0] == 'e') return true;
    if (name[0] == 'm') return false;
    *length = 4;
    if (name[0] == 'b') return true;
    assert(name[0] == 0x5e93 && !name[1]);
    *data = backing;
    return true;
}

SBOOL SCAPI release_archive(HSARCHIVE archive)
{
    assert(archive == reinterpret_cast<HSARCHIVE>(&closes));
    assert(backing && !std::memcmp(backing, "A\0BC", 4));
    backing = nullptr;
    ++closes;
    return !refuse_close;
}
}

int main()
{
    ISciterAPI api{};
    Window window{};
    window.api = &api;
    window.handle = reinterpret_cast<HWINDOW>(&window);
    SciterArchive *archive = nullptr;
    char input[] = "A\0BC";
    assert(open_archive(&window, input, 4, &archive) == XL_SCITER_UNSUPPORTED && !archive);
    api.SciterOpenArchive = retain_archive;
    api.SciterGetArchiveItem = fetch_item;
    api.SciterCloseArchive = release_archive;
    assert(open_archive(&window, input, SIZE_MAX, &archive) == XL_SCITER_BAD_INPUT && !archive);
    refuse_open = true;
    assert(open_archive(&window, input, 4, &archive) == XL_SCITER_REJECTED && !archive && !closes);
    refuse_open = false;
    assert(!open_archive(&window, input, 4, &archive) && archive);
    assert(backing != reinterpret_cast<const BYTE *>(input));
    window.handle = nullptr;
    input[0] = 'X';

    void *copy = &window;
    size_t size = 42;
    assert(archive_item(archive, "m", 1, &copy, &size) == XL_SCITER_REJECTED && !copy && !size);
    assert(archive_item(archive, "b", 1, &copy, &size) == XL_SCITER_REJECTED && !copy && !size);
    assert(!archive_item(archive, "e", 1, &copy, &size) && !copy && !size);
    assert(archive_item(archive, "e", SIZE_MAX, &copy, &size) == XL_SCITER_BAD_INPUT);
    assert(!archive_item(archive, "\xe5\xba\x93", 3, &copy, &size));
    assert(size == 4 && copy && copy != backing);
    refuse_close = true;
    assert(close_archive(archive) == XL_SCITER_REJECTED && closes == 1 && !backing);
    assert(!std::memcmp(copy, "A\0BC", 4));
    std::free(copy);
    std::puts("Sciter archive ownership ok");
}
