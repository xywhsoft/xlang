#ifdef XL_SCITER_TEST_STANDARD
#include "../native/sciter_standard.cpp"
#else
#include "../native/sciter_legacy.cpp"
#endif

#include <cassert>
#include <cstdio>

thread_local size_t sciter_active_callbacks = 0;

namespace {
void *refuse(void *, size_t) { return nullptr; }

SBOOL SCAPI collect(void *opaque, const BYTE *chunk, UINT count)
{
    auto *bytes = static_cast<std::vector<BYTE> *>(opaque);
    if (count) bytes->insert(bytes->end(), chunk, chunk + count);
    return true;
}

// The direct SDK calls and the binding must produce the same 64x64 BGRA buffer.
int paint_vectors(unsigned width, unsigned height, void *opaque)
{
    auto *image = static_cast<Graphic *>(opaque);
    assert(width == 64 && height == 64);
    void *result = nullptr;
    assert(image->path(&result) == GRAPHIN_OK);
    std::unique_ptr<GraphicPath> p(static_cast<GraphicPath *>(result));
    assert(!p->edit(1, 0, 6, 6, 0, 0, 0, 0));
    assert(!p->edit(2, 1, 26, 2, 0, 0, 0, 0));
    assert(!p->edit(3, 4, 50, 26, 0, 18, 18, 0));
    assert(!p->edit(4, 0, 56, 44, 42, 48, 0, 0));
    assert(!p->edit(5, 0, 28, 53, 6, 40, 6, 6));
    assert(!p->edit(6, 0, 0, 0, 0, 0, 0, 0));
    xl_sciter_stop stops[] = {{0xff1572a0, 0}, {0xff70ec90, 0.4f}, {0xff733009, 1}};
    assert(!image->gradient(2, 6, 6, 40, 46, stops, 3));
    assert(!image->apply(p.get(), DRAW_FILL_ONLY, 1));
    assert(!image->apply(p.get(), 0, 0.75f));
    assert(!image->gradient(4, 25, 25, 18, 15, stops, 3));
    float xy[] = {5, 14, 49, 10, 38, 52, 8, 39};
    assert(!image->points(2, 0, 0, 0, 0, xy, 8));
    assert(!image->draw(20, 0, 0, 0, 0, 0, 0, 0));
    assert(!image->gradient(1, 0, 0, 30, 45, stops, 3));
    assert(!image->points(3, 0, 0, 0, 0, xy, 8));
    assert(!image->gradient(3, 15, 28, 12, 18, stops, 3));
    float radii[] = {3, 2, 4, 2, 6, 1, 1, 2};
    assert(!image->points(1, 3, 51, 60, 61, radii, 8));
    float invalid[] = {0, 2, 3, std::numeric_limits<float>::infinity()};
    assert(image->points(3, 0, 0, 0, 0, invalid, 4) == GRAPHIN_BAD_PARAM);
    stops[0].offset = std::numeric_limits<float>::quiet_NaN();
    assert(image->gradient(1, 0, 0, 1, 1, stops, 3) == GRAPHIN_BAD_PARAM);
    return GRAPHIN_OK;
}

void SCAPI sdk_vectors(void *opaque, HGFX g, UINT, UINT)
{
    auto *api = static_cast<Graphic *>(opaque)->api;
    HPATH p = nullptr;
    assert(!api->pathCreate(&p));
    assert(!api->pathMoveTo(p, 6, 6, false));
    assert(!api->pathLineTo(p, 26, 2, true));
    assert(!api->pathArcTo(p, 50, 26, 0, 18, 18, false, true, false));
    assert(!api->pathQuadraticCurveTo(p, 56, 44, 42, 48, false));
    assert(!api->pathBezierCurveTo(p, 28, 53, 6, 40, 6, 6, false));
    assert(!api->pathClosePath(p));
    SC_COLOR_STOP stops[] = {{0xff1572a0, 0}, {0xff70ec90, 0.4f}, {0xff733009, 1}};
    assert(!api->gFillGradientLinear(g, 6, 6, 40, 46, stops, 3));
    assert(!api->gDrawPath(g, p, DRAW_FILL_ONLY));
    assert(!api->gPushClipPath(g, p, 0.75f));
    assert(!api->gFillGradientRadial(g, 25, 25, 18, 15, stops, 3));
    float xy[] = {5, 14, 49, 10, 38, 52, 8, 39};
    assert(!api->gPolygon(g, xy, 4));
    assert(!api->gPopClip(g));
    assert(!api->gLineGradientLinear(g, 0, 0, 30, 45, stops, 3));
    assert(!api->gPolyline(g, xy, 4));
    assert(!api->gLineGradientRadial(g, 15, 28, 12, 18, stops, 3));
    float radii[] = {3, 2, 4, 2, 6, 1, 1, 2};
    assert(!api->gRoundedRectangle(g, 3, 51, 60, 61, radii));
    assert(!api->pathRelease(p));
}

void compare_vectors(Window *host)
{
    void *object = nullptr;
    assert(!image_open(host, 0, 64, 64, 1, nullptr, 0, &object));
    std::unique_ptr<Graphic> image(static_cast<Graphic *>(object));
    auto *api = image->api;
    assert(!image->clear(0xfff3f2f1));
    assert(!image->paint(paint_vectors, image.get()));
    HIMG direct = nullptr;
    assert(!api->imageCreate(&direct, 64, 64, true));
    assert(!api->imageClear(direct, 0xfff3f2f1));
    assert(!api->imagePaint(direct, sdk_vectors, image.get()));
    std::vector<BYTE> expected, actual;
    assert(!api->imageSave(direct, collect, &expected, 0, 90));
    assert(!api->imageSave(image->img, collect, &actual, 0, 90));
    assert(!api->imageRelease(direct));
    assert(expected.size() == 64 * 64 * 4 && actual == expected);
    assert(std::memcmp(actual.data(), actual.data() + (20 * 64 + 20) * 4, 4) != 0);
}

unsigned compare_text(Window *host, int *snapshot_status)
{
    auto *api = host->api->GetSciterGraphicsAPI();
    const char html[] = "<html><head><style>.label { font-size:22px; color:#336699; }</style></head>"
                        "<body>Sample</body></html>";
    assert(!window_load_html(host, html, sizeof(html) - 1, nullptr, 0, false));
    void *element = nullptr;
    assert(!dom_operations.root(host, &element) && element);
    HELEMENT he = static_cast<HELEMENT>(dom_handle(element)->native);
    unsigned last = 0;
    for (int styled = 0; styled <= 1; ++styled) {
        const char data[] = "Runtime text layout";
        const char *style = styled ? "font-size:22px; color:#004840;" : "label";
        std::basic_string<WCHAR> content, css;
        for (char c : data) if (c) content.push_back(static_cast<WCHAR>(c));
        for (const char *c = style; *c; ++c) css.push_back(static_cast<WCHAR>(*c));
        HTEXT raw = nullptr;
        int rc = styled ? api->textCreateForElementAndStyle(&raw, content.c_str(), content.size(),
                                                           he, css.c_str(), css.size())
                        : api->textCreateForElement(&raw, content.c_str(), content.size(), he, css.c_str());
        void *result = nullptr;
        assert(text_open(element, data, sizeof(data) - 1, style, std::strlen(style), styled, &result) == rc);
        assert(rc == GRAPHIN_OK && result && raw);
        std::unique_ptr<GraphicText> layout(static_cast<GraphicText *>(result));
        SciterValue *wrapped = nullptr;
        assert(text_wrap(host, layout.get(), &wrapped) == GRAPHIN_OK && wrapped);
        HTEXT linked = nullptr;
        assert(!api->vUnWrapText(&static_cast<Value *>(wrapped)->data, &linked) && linked == layout->handle);
        void *copy = nullptr;
        assert(!text_unwrap(wrapped, &copy) && copy);
        close_value(wrapped);
        layout.reset(static_cast<GraphicText *>(copy));
        for (int constrained = 0; constrained <= 1; ++constrained) {
            if (constrained) assert(layout->box(96, 64) == api->textSetBox(raw, 96, 64));
            float e[5]{}, a[5]{};
            unsigned lines = 0, observed = 0;
            int got = layout->metrics(a, a + 1, a + 2, a + 3, a + 4, &observed);
            assert(got == api->textGetMetrics(raw, e, e + 1, e + 2, e + 3, e + 4, &lines));
            assert(got == GRAPHIN_OK && observed == lines && lines > 0);
            for (int i = 0; i < 5; ++i) assert(e[i] == a[i]);
            if (!styled && constrained) last = lines;
        }
        assert(!api->textRelease(raw));
    }
    void *img = nullptr;
    *snapshot_status = element_image(element, &img);
#ifdef SCITER_STANDARD
    HIMG direct = nullptr;
    assert(*snapshot_status == api->imageCreateFromElement(&direct, he));
    if (*snapshot_status == GRAPHIN_OK) {
        unsigned w = 0, h = 0, dw = 0, dh = 0;
        int alpha = 0;
        SBOOL da = false;
        assert(direct && img && !api->imageGetInfo(direct, &dw, &dh, &da));
        assert(!static_cast<Graphic *>(img)->info(&w, &h, &alpha));
        assert(w && h && w == dw && h == dh && alpha == !!da);
        assert(!api->imageRelease(direct));
        delete static_cast<Graphic *>(img);
    }
#else
    assert(*snapshot_status == GRAPHIN_NOTSUPPORTED && !img);
#endif
    dom_close(element);
    return last;
}

static int read_canvas(const xl_sciter_canvas_view *view, void *opaque)
{
    auto *image = static_cast<Graphic *>(opaque);
    HGFX direct = nullptr;
    assert(view->value && view->engine == image->provider);
    assert(!image->api->vUnWrapGfx(static_cast<const VALUE *>(view->value), &direct) && direct == image->gfx);
    int matches = 0;
    assert(!image->matches(view, &matches) && matches);
    return 57;
}

static int read_dc(const xl_sciter_dc_view *view, void *opaque)
{
    assert(view && view->dc && view->kind == *static_cast<unsigned *>(opaque));
    return 61;
}

int dc_status[2]{};

int paint_quarter(unsigned width, unsigned height, void *opaque)
{
    auto *image = static_cast<Graphic *>(opaque);
    assert(width == 8 && height == 8 && image->gfx);
    assert(image->visit(read_canvas, image) == 57);
    for (unsigned kind = 1; kind <= 2; ++kind) {
        int expected = GRAPHIN_NOTSUPPORTED;
#if defined(SCITER_STANDARD) && defined(_WIN32)
        if (image->api->gGetNativeDC) {
            void *dc = nullptr;
            expected = image->api->gGetNativeDC(image->gfx, kind, &dc);
            if (expected == GRAPHIN_OK) expected = dc ? 61 : static_cast<int>(GRAPHIN_FAILURE);
        }
#endif
        dc_status[kind - 1] = image->native_dc(kind, read_dc, &kind);
        assert(dc_status[kind - 1] == expected);
    }
    assert(image->clear(0) == XL_SCITER_BUSY);
    assert(image->paint(paint_quarter, opaque) == XL_SCITER_BUSY);
    assert(image->draw(7, image->api->RGBA(0, 0, 255, 255), 0, 0, 0, 0, 0, 0) == GRAPHIN_OK);
    assert(image->draw(8, 0, 0, 0, 0, 0, 0, 0) == GRAPHIN_OK);
    assert(image->draw(2, 0, 0, 0, 4, 4, 0, 0) == GRAPHIN_OK);
    assert(image->draw(17, 0, 0, 0, 0, 0, 0, 0) == GRAPHIN_OK);
    assert(image->draw(12, 0, 2, 3, 0, 0, 0, 0) == GRAPHIN_OK);
    float x = 1, y = 1, sx = 1, sy = 1;
    int rc = image->api->gWorldToScreen(image->gfx, &sx, &sy);
    assert(image->map(false, &x, &y) == rc && x == sx && y == sy);
    assert(image->draw(18, 0, 0, 0, 0, 0, 0, 0) == GRAPHIN_OK);
    int flushed = image->draw(21, 0, 0, 0, 0, 0, 0, 0);
    assert(flushed == GRAPHIN_OK || flushed == GRAPHIN_NOTSUPPORTED);
    return GRAPHIN_OK;
}
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    BYTE prefix[] = {0, 1, 2, 3};
    for (int at = 0; at < 2; ++at) {
        ImageOutput sink;
        if (at) assert(ImageOutput::receive(&sink, prefix, 1));
        sink.resize = refuse;
        assert(!ImageOutput::receive(&sink, prefix, 4));
        assert(sink.failed && sink.length == size_t(at));
        assert(!ImageOutput::receive(&sink, prefix, 1));
    }

    auto *host = static_cast<Window *>(open_window(argv[1], 480, 320));
    assert(host);
    auto *api = host->api->GetSciterGraphicsAPI();
    assert(api);
    void *object = nullptr;
    assert(image_open(host, 0, 8, 8, 1, nullptr, 0, &object) == GRAPHIN_OK);
    std::unique_ptr<Graphic> image(static_cast<Graphic *>(object));
    assert(image->clear(api->RGBA(255, 0, 0, 255)) == GRAPHIN_OK);
    for (bool path : {false, true}) {
        void *original = nullptr;
        if (path) assert(!image->path(&original) && original);
        auto *p = static_cast<GraphicPath *>(original);
        SciterValue *v = nullptr;
        assert(!graphic_wrap(host, path ? nullptr : image.get(), p, &v) && v);
        auto *data = &static_cast<Value *>(v)->data;
        if (path) {
            HPATH linked = nullptr;
            assert(!api->vUnWrapPath(data, &linked) && linked == p->handle);
        } else {
            HIMG linked = nullptr;
            assert(!api->vUnWrapImage(data, &linked) && linked == image->img);
        }
        void *held = nullptr;
        assert(!graphic_unwrap(v, path, &held) && held);
        delete p;
        close_value(v);
        if (path) {
            std::unique_ptr<GraphicPath> copy(static_cast<GraphicPath *>(held));
            assert(!api->pathMoveTo(copy->handle, 0, 1, false));
        } else {
            std::unique_ptr<Graphic> copy(static_cast<Graphic *>(held));
            assert(copy->img == image->img);
        }
    }
    HGFX context = nullptr;
    int context_result = api->gCreate(image->img, &context);
    if (context_result == GRAPHIN_OK) api->gRelease(context);
    object = nullptr;
    assert(image->copy(true, &object) == context_result);
    delete static_cast<Graphic *>(object);
    assert(image->paint(paint_quarter, image.get()) == GRAPHIN_OK);
    assert(!image->gfx && !Graphic::in_paint(image->img));

    int decoded[4]{};
    for (unsigned encoding = 0; encoding <= 3; ++encoding) {
        std::vector<BYTE> bytes;
        int direct = api->imageSave(image->img, collect, &bytes, encoding, 90);
        void *data = nullptr;
        size_t n = 0;
        int rc = image->save(encoding, 90, &data, &n);
        assert(rc == direct);
        if (direct != GRAPHIN_OK) {
            decoded[encoding] = direct;
            assert(!data && !n);
            continue;
        }
        assert(n == bytes.size() && n && !std::memcmp(data, bytes.data(), n));
        if (encoding) {
            HIMG raw = nullptr;
            decoded[encoding] = api->imageLoad(bytes.data(), static_cast<UINT>(n), &raw);
            object = nullptr;
            assert(image_open(host, 2, 0, 0, 0, static_cast<const char *>(data), n, &object) == decoded[encoding]);
            if (raw) api->imageRelease(raw);
            delete static_cast<Graphic *>(object);
        } else {
            assert(n == 8 * 8 * 4);
            assert(std::memcmp(bytes.data(), bytes.data() + n - 4, 4) != 0);
        }
        std::free(data);
    }
    compare_vectors(host);
    int snapshot_status = 0;
    unsigned text_lines = compare_text(host, &snapshot_status);
    close_window(host);
    unsigned w = 0, h = 0;
    int alpha = 0;
    assert(!image->info(&w, &h, &alpha) && w == 8 && h == 8 && alpha);
    image.reset();
    FILE *report = std::fopen(argv[2], "wb");
    assert(report);
    std::fprintf(report, "Sciter graphics SDK comparison ok (16384 vector bytes, %u lines, snapshot %d, DC %d/%d, gCreate %d, PNG %d, JPEG %d, WebP %d)\n",
                 text_lines, snapshot_status, dc_status[0], dc_status[1], context_result, decoded[1], decoded[2], decoded[3]);
    assert(!std::fclose(report));
}
