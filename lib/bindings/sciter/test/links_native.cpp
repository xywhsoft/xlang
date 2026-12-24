#ifdef XL_SCITER_TEST_STANDARD
#include "../native/sciter_standard.cpp"
#else
#include "../native/sciter_legacy.cpp"
#endif

#include <cassert>
#include <cstdio>

thread_local size_t sciter_active_callbacks = 0;

namespace {
int writes;
char type_buffer[] = "link";

SCDOM_RESULT SCAPI borrowed_type(HELEMENT, LPCSTR *out)
{
    *out = type_buffer;
    return SCDOM_OK;
}

SCDOM_RESULT SCAPI combine(HELEMENT, LPWSTR buffer, UINT capacity)
{
#ifdef _WIN32
    assert(capacity == 12 && std::basic_string<WCHAR>(buffer) == L"8d271");
#else
    assert(capacity == 8 && buffer[0] == 0x8d27 && buffer[1] == '1' && !buffer[2]);
#endif
    for (UINT i = 0; i < capacity; ++i) buffer[i] = 'a';
    return ++writes == 1 ? SCDOM_OPERATION_FAILED : SCDOM_OK;
}

#ifdef _WIN32
int path_mode, passes;

SCDOM_RESULT SCAPI resolve_unicode(HELEMENT, LPWSTR buffer, UINT capacity)
{
    ++passes;
    assert(capacity == 12);
    if (passes == 1) {
        assert(std::basic_string<WCHAR>(buffer) == L"8d271");
    } else {
        assert(passes == 2 && std::basic_string<WCHAR>(buffer) == L"____1");
        if (path_mode == 1) return SCDOM_OPERATION_FAILED;
        if (path_mode == 2) buffer[4] = '2';
        if (path_mode == 3) buffer[3] = 0;
    }
    return SCDOM_OK;
}
#endif

SBOOL SCAPI unavailable(UINT *caps)
{
    *caps = 42;
    return false;
}

SCDOM_RESULT SCAPI release(HELEMENT)
{
    return SCDOM_OK;
}

void boundaries()
{
    ISciterAPI api{};
    Window window{};
    window.api = &api;
    window.handle = reinterpret_cast<HWINDOW>(&window);
    api.Sciter_UnuseElement = release;
    DomHandle field(&window, &window, true);
    void *text = nullptr;
    size_t size = 0;
    unsigned flags = 0;
    assert(engine_class_name(&window, &text, &size) == XL_SCITER_UNSUPPORTED);
    assert(graphics_caps(&window, &flags) == XL_SCITER_UNSUPPORTED);
    assert(update_window(&window) == XL_SCITER_UNSUPPORTED);
    assert(dom_type_name(&field, &text, &size) == XL_SCITER_UNSUPPORTED);
    assert(dom_combine_url(&field, "a", 1, 8, &text, &size) == XL_SCITER_UNSUPPORTED);
    api.SciterGraphicsCaps = unavailable;
    api.SciterGetElementType = borrowed_type;
    api.SciterCombineURL = combine;
    assert(graphics_caps(&window, &flags) == XL_SCITER_REJECTED && !flags);
    assert(!dom_type_name(&field, &text, &size));
    type_buffer[0] = 'x';
    assert(size == 4 && std::memcmp(text, "link", 4) == 0);
    std::free(text);
    text = nullptr;
    size = 0;
    assert(dom_combine_url(&field, u8"货1", 4, 2, &text, &size) == XL_SCITER_BAD_INPUT);
    assert(dom_combine_url(&field, u8"货1", 4, 8, &text, &size) == SCDOM_OPERATION_FAILED);
    assert(dom_combine_url(&field, u8"货1", 4, 8, &text, &size) == XL_SCITER_REJECTED);
    assert(!text && !size && writes == 2);
#ifdef _WIN32
    api.SciterCombineURL = resolve_unicode;
    for (path_mode = 0; path_mode < 4; ++path_mode) {
        passes = 0;
        int status = dom_combine_url(&field, u8"货1", 4, 8, &text, &size);
        assert(passes == 2);
        if (path_mode == 0) {
            assert(status == SCDOM_OK && size == 4 && std::memcmp(text, u8"货1", size) == 0);
            std::free(text);
            text = nullptr;
            size = 0;
        } else {
            assert(status == (path_mode == 1 ? SCDOM_OPERATION_FAILED : XL_SCITER_REJECTED));
            assert(!text && !size);
        }
    }
#endif
}
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    boundaries();
    auto *window = static_cast<Window *>(open_window(argv[1], 360, 160));
    assert(window && set_html(window, "<html><body>Parts</body></html>"));
    const auto *api = window->api;
    LPCWSTR name = api->SciterClassName();
    std::basic_string<WCHAR> expected;
    if (name) expected = name;
    void *text = nullptr;
    size_t size = 0;
    int status = engine_class_name(window, &text, &size);
    if (name) {
        assert(!status && wide(static_cast<const char *>(text), size) == expected);
    } else {
        assert(status == XL_SCITER_REJECTED && !text && !size);
    }
    std::free(text);
    UINT native = 0;
    unsigned caps = 0;
    bool supported = api->SciterGraphicsCaps(&native);
    status = graphics_caps(window, &caps);
    if (supported) assert(!status && native == caps);
    else assert(status == XL_SCITER_REJECTED && !caps);
    assert(!update_window(window));
    close_window(window);

    auto *file = std::fopen(argv[2], "w");
    assert(file);
    std::fprintf(file, "Sciter link checks ok class=%d supported=%d caps=%u\n", name != nullptr, supported, caps);
    assert(!std::fclose(file));
}
