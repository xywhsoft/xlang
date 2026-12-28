#include "../native/sciter_standard.cpp"
#include <cassert>
#include <cstdio>

thread_local size_t sciter_active_callbacks = 0;

namespace {

unsigned char *borrowed;
unsigned paints;
bool reject = false;
bool disposed = false;

SBOOL SCAPI fake_message(HWINDOW id, SCITER_X_MSG *msg)
{
    auto *host = reinterpret_cast<BitmapHost *>(id);
    if (msg->msg == SXM_SIZE) {
        auto *size = reinterpret_cast<SCITER_X_MSG_SIZE *>(msg);
        assert(size->surface.bitmap.stride == size->width * 4);
        if (borrowed) assert(borrowed == host->pixels.data() && borrowed[0] == paints);
        if (reject) return FALSE;
        borrowed = static_cast<unsigned char *>(size->surface.bitmap.pixels);
        return TRUE;
    }
    assert(borrowed && borrowed == host->pixels.data());
    if (msg->msg == SXM_PAINT && host->width == 5) {
        const auto &area = reinterpret_cast<SCITER_X_MSG_PAINT *>(msg)->rcPaint;
        assert(area.left == 2 && area.top == 1 && area.right == 5 && area.bottom == 3);
        if (reject) return FALSE;
        for (unsigned i = 0; i < 60; ++i) borrowed[i] = static_cast<unsigned char>(i);
        return TRUE;
    }
    if (msg->msg == SXM_PAINT) {
        borrowed[0] = static_cast<unsigned char>(++paints);
        return TRUE;
    }
    assert(msg->msg == SXM_DESTROY);
    if (reject) return FALSE;
    assert(borrowed[0] == paints);
    disposed = true;
    return TRUE;
}

EngineCache test_cache;
ISciterAPI fake_api{};
std::atomic<unsigned> loads{0};

const ISciterAPI *test_init(const char *path)
{
    ++loads;
    if (!std::strcmp(path, "retry")) return nullptr;
    if (!std::strcmp(path, "throw")) throw std::bad_alloc();
    assert(!test_cache.get(path, test_init));
    std::thread peer([path] { assert(!test_cache.get(path, test_init)); });
    peer.join();
    return &fake_api;
}

void loader_lifetime()
{
    assert(!test_cache.get("retry", test_init));
    assert(!test_cache.get("retry", test_init));
    try {
        test_cache.get("throw", test_init);
        assert(false);
    } catch (const std::bad_alloc &) {
        assert(!test_cache.loaded.count("throw"));
    }
    assert(test_cache.get("ok", test_init) == &fake_api);
    std::thread peers[6];
    for (auto &peer : peers) peer = std::thread([] {
        for (unsigned i = 0; i < 128; ++i) assert(test_cache.get("ok", test_init) == &fake_api);
    });
    for (auto &peer : peers) peer.join();
    assert(loads == 4 && test_cache.loaded.size() == 1);
}

BitmapHost *active;
unsigned creates, destroys;
SBOOL SCAPI test_load(HWINDOW, LPCBYTE, UINT, LPCWSTR) { return TRUE; }

SBOOL SCAPI failed_message(HWINDOW id, SCITER_X_MSG *msg)
{
    auto *host = reinterpret_cast<BitmapHost *>(id);
    if (msg->msg == SXM_CREATE) {
        assert(!active);
        active = host;
        ++creates;
        return TRUE;
    }
    assert(active == host);
    if (msg->msg == SXM_SIZE) return !reject;
    assert(msg->msg == SXM_DESTROY);
    ++destroys;
    if (reject) return FALSE;
    active = nullptr;
    return TRUE;
}

void destroy_retry()
{
    fake_api.SciterProcX = failed_message;
    fake_api.SciterLoadHtml = test_load;
    reject = true;
    assert(!create_bitmap(&fake_api, 6, 4));
    assert(active && active == pending_bitmaps && active->pixels.empty());
    assert(!create_bitmap(&fake_api, 6, 4));
    assert(creates == 1 && destroys == 2);
    std::thread other([] { assert(!pending_bitmaps && retry_bitmaps()); });
    other.join();
    reject = false;
    auto *view = create_bitmap(&fake_api, 6, 4);
    assert(active == view && view && !pending_bitmaps && destroys == 3);
    view->pixels.back() = 37;
    reject = true;
    xl_sciter_bitmap_discard(view);
    assert(active == pending_bitmaps && active->pixels.back() == 37);
    assert(!retry_bitmaps() && active == view);
    reject = false;
    assert(retry_bitmaps() && !pending_bitmaps && !active && destroys == 6);
    xl_sciter_bitmap_discard(nullptr);
}

void region_lifetime()
{
    ISciterAPI api{};
    api.SciterProcX = fake_message;
    auto *host = new BitmapHost();
    host->api = &api;
    assert(xl_sciter_bitmap_resize(host, 5, 3) == 1);
    size_t length = 1;
    void *data = host;
    assert(xl_sciter_bitmap_region(host, 2, 1, ~0u, 2, &data, &length) == XL_SCITER_BAD_INPUT);
    assert(!data && !length);
    reject = true;
    assert(!xl_sciter_bitmap_region(host, 2, 1, 3, 2, &data, &length));
    assert(!data && !length);
    reject = false;
    assert(xl_sciter_bitmap_region(host, 2, 1, 3, 2, &data, &length) == 1);
    assert(length == 24 && xl_sciter_bitmap_close(host) == 1);
    const auto *bytes = static_cast<const unsigned char *>(data);
    for (unsigned i = 0; i < 12; ++i) assert(bytes[i] == 28 + i && bytes[12 + i] == 48 + i);
    std::free(data);
    borrowed = nullptr;
    disposed = false;
}

void texture_lifetime(const char *engine)
{
    assert(!xl_sciter_bitmap_open_d3d11(engine, 10, 10, 3));
#ifdef _WIN32
    fake_api.SciterProcX = failed_message;
    fake_api.SciterLoadHtml = test_load;
    auto *trial = create_bitmap(&fake_api, 19, 7, 1);
    assert(trial && trial->texture.p && trial->pixels.empty());
    auto *original = trial->texture.p;
    assert(!create_bitmap(&fake_api, 12, 7, 2));
    std::thread rival([] { assert(!create_bitmap(&fake_api, 12, 7, 1)); });
    rival.join();
    reject = true;
    assert(xl_sciter_bitmap_resize(trial, 8, 4) == 0);
    assert(trial->texture.p == original && trial->width == 19 && trial->height == 7);
    assert(xl_sciter_bitmap_close(trial) == 0 && trial->texture.p == original);
    reject = false;
    assert(xl_sciter_bitmap_close(trial) == 1 && !active);

    for (unsigned cycle = 0; cycle < 3; ++cycle) {
        auto *view = xl_sciter_bitmap_open_d3d11(engine, 73, 37, 1);
        assert(view);
        std::thread worker([&] {
            void *frame = view;
            size_t size = 1;
            assert(xl_sciter_bitmap_paint(view, &frame, &size) == XL_SCITER_BUSY && !frame && !size);
            assert(xl_sciter_bitmap_close(view) == XL_SCITER_BUSY);
        });
        worker.join();
        const char html[] = "<html style='background:#333333'><body style='margin:0;padding:0'>"
                            "<div style='height:22px;background:#1042a0'></div></body></html>";
        assert(xl_sciter_bitmap_load(view, html, sizeof(html) - 1, nullptr, 0) == 1);
        void *frame = nullptr;
        size_t length = 0;
        assert(xl_sciter_bitmap_region(view, 9, 3, 17, 19, &frame, &length) == 1);
        assert(length == 17 * 19 * 4);
        assert(xl_sciter_bitmap_resize(view, 32, 16) == 1);
        void *next = nullptr;
        size_t bytes = 0;
        assert(xl_sciter_bitmap_paint(view, &next, &bytes) == 1 && bytes == 32 * 16 * 4);
        std::free(next);
        assert(xl_sciter_bitmap_close(view) == 1);
        const auto *p = static_cast<const unsigned char *>(frame);
        for (size_t i = 0; i < length; i += 4)
            assert(p[i] == 0xa0 && p[i + 1] == 0x42 && p[i + 2] == 0x10 && p[i + 3] == 0xff);
        std::free(frame);
    }
#else
    assert(!xl_sciter_bitmap_open_d3d11(engine, 10, 10, 1));
#endif
}

void surface_lifetime()
{
    ISciterAPI api{};
    api.SciterProcX = fake_message;
    auto *host = new BitmapHost();
    host->api = &api;
    assert(xl_sciter_bitmap_resize(host, 8, 4) == 1);
    size_t bytes = 0;
    void *first = nullptr;
    assert(xl_sciter_bitmap_paint(host, &first, &bytes) == 1 && bytes == 128);
    assert(*static_cast<unsigned char *>(first) == 1);
    reject = true;
    assert(xl_sciter_bitmap_resize(host, 4, 4) == 0);
    assert(host->width == 8 && borrowed == host->pixels.data());
    assert(xl_sciter_bitmap_close(host) == 0 && !disposed);
    reject = false;
    assert(xl_sciter_bitmap_resize(host, 4, 4) == 1);
    void *second = nullptr;
    assert(xl_sciter_bitmap_paint(host, &second, &bytes) == 1 && bytes == 64);
    assert(xl_sciter_bitmap_close(host) == 1 && disposed);
    assert(*static_cast<unsigned char *>(first) == 1 && *static_cast<unsigned char *>(second) == 2);
    std::free(first);
    std::free(second);
}

} // namespace

int main(int argc, char **argv)
{
    assert(argc == 3);
    loader_lifetime();
    destroy_retry();
    region_lifetime();
    texture_lifetime(argv[1]);
    surface_lifetime();
    assert(!xl_sciter_bitmap_open(argv[1], 0xffffffffu, 0xffffffffu));
    auto *view = xl_sciter_bitmap_open(argv[1], 48, 24);
    assert(view);
    std::thread worker([&] {
        void *frame = view;
        size_t bytes = 1;
        assert(xl_sciter_bitmap_paint(view, &frame, &bytes) == XL_SCITER_BUSY && !frame && !bytes);
        assert(xl_sciter_bitmap_region(view, 0, 0, 1, 1, &frame, &bytes) == XL_SCITER_BUSY && !frame && !bytes);
        assert(xl_sciter_bitmap_resize(view, 1, 1) == XL_SCITER_BUSY);
        assert(xl_sciter_bitmap_close(view) == XL_SCITER_BUSY);
    });
    worker.join();
    const char html[] = "<html style='background:#1042a0'><body></body></html>";
    assert(xl_sciter_bitmap_load(view, html, sizeof(html) - 1, nullptr, 0) == 1);
    void *frame = nullptr;
    size_t bytes = 0;
    assert(xl_sciter_bitmap_paint(view, &frame, &bytes) == 1 && bytes == 48 * 24 * 4);
    assert(xl_sciter_bitmap_close(view) == 1);
    const auto *p = static_cast<unsigned char *>(frame);
    for (size_t i = 0; i < bytes; i += 4) {
        assert(p[i] == p[0] && p[i + 1] == 0x42 && p[i + 2] == p[2] && p[i + 3] == 0xff);
    }
    const bool bgra = p[0] == 0xa0 && p[2] == 0x10;
    assert(bgra || (p[0] == 0x10 && p[2] == 0xa0));
    auto *file = std::fopen(argv[2], "w");
    assert(file);
    std::fprintf(file, "Sciter bitmap lifetime and pixels ok %s\n", bgra ? "BGRA" : "RGBA");
    assert(!std::fclose(file));
    std::free(frame);
}
