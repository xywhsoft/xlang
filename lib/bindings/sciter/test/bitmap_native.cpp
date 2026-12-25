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
    surface_lifetime();
    assert(!xl_sciter_bitmap_open(argv[1], 0xffffffffu, 0xffffffffu));
    auto *view = xl_sciter_bitmap_open(argv[1], 48, 24);
    assert(view);
    std::thread worker([&] {
        void *frame = view;
        size_t bytes = 1;
        assert(xl_sciter_bitmap_paint(view, &frame, &bytes) == XL_SCITER_BUSY && !frame && !bytes);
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
