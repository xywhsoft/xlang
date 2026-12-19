static_assert(GRAPHIN_OK == 0 && GRAPHIN_PANIC == -1 && GRAPHIN_BAD_PARAM == 1 &&
              GRAPHIN_FAILURE == 2 && GRAPHIN_NOTSUPPORTED == 3);
static_assert(SCITER_IMAGE_ENCODING_RAW == 0 && SCITER_IMAGE_ENCODING_PNG == 1 &&
              SCITER_IMAGE_ENCODING_JPG == 2 && SCITER_IMAGE_ENCODING_WEBP == 3);

// imageSave may deliver any number of chunks. Never allow an exception to
// cross a callback boundary, or return a partial image on allocation failure.
struct ImageOutput {
    unsigned char *bytes = nullptr;
    size_t length = 0;
    size_t capacity = 0;
    bool failed = false;
    void *(*resize)(void *, size_t) = std::realloc;
    ~ImageOutput() { std::free(bytes); }

    static SBOOL SCAPI receive(void *opaque, const BYTE *data, UINT count)
    {
        auto &sink = *static_cast<ImageOutput *>(opaque);
        if (sink.failed) return false;
        if (!count) return true;
        sink.failed = true;
        if (!data || count > std::numeric_limits<size_t>::max() - sink.length) return false;
        size_t required = sink.length + count;
        if (required > sink.capacity) {
            size_t capacity = required;
            if (sink.capacity <= std::numeric_limits<size_t>::max() / 2 &&
                required < sink.capacity * 2) capacity = sink.capacity * 2;
            void *p = sink.resize(sink.bytes, capacity);
            if (!p) return false;
            sink.bytes = static_cast<unsigned char *>(p);
            sink.capacity = capacity;
        }
        std::memcpy(sink.bytes + sink.length, data, count);
        sink.length += count;
        sink.failed = false;
        return true;
    }
};

static_assert(DRAW_FILL_ONLY == 1 && DRAW_STROKE_ONLY == 2 && DRAW_FILL_AND_STROKE == 3);

struct GraphicPath final : SciterPath {
    LPSciterGraphicsAPI api;
    HPATH handle = nullptr;
    std::thread::id thread = std::this_thread::get_id();

    explicit GraphicPath(LPSciterGraphicsAPI table) : SciterPath(&SCITER_OPERATIONS), api(table) {}
    ~GraphicPath() override { if (handle) api->pathRelease(handle); }

    int copy(void **result) override
    {
        if (thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
        std::unique_ptr<GraphicPath> next(new (std::nothrow) GraphicPath(api));
        if (!next) return XL_SCITER_NO_MEMORY;
        int rc = api->pathAddRef(handle);
        if (rc != GRAPHIN_OK) return rc;
        next->handle = handle;
        *result = next.release();
        return GRAPHIN_OK;
    }

    int edit(int op, unsigned flags, float x, float y, float z, float w, float a, float b) override
    {
        if (thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
        if (flags > (op == 3 ? 7u : 1u) || !std::isfinite(x) || !std::isfinite(y) ||
            !std::isfinite(z) || !std::isfinite(w) || !std::isfinite(a) || !std::isfinite(b))
            return GRAPHIN_BAD_PARAM;
        bool relative = flags & 1;
        switch (op) {
        case 1: return api->pathMoveTo(handle, x, y, relative);
        case 2: return api->pathLineTo(handle, x, y, relative);
        case 3: return api->pathArcTo(handle, x, y, z, w, a, (flags & 2) != 0, (flags & 4) != 0, relative);
        case 4: return api->pathQuadraticCurveTo(handle, x, y, z, w, relative);
        case 5: return api->pathBezierCurveTo(handle, x, y, z, w, a, b, relative);
        case 6: return api->pathClosePath(handle);
        default: return GRAPHIN_BAD_PARAM;
        }
    }
};

struct GraphicText final : SciterText {
    LPSciterGraphicsAPI api;
    HTEXT handle = nullptr;
    // HTEXT depends on the source document. Both engines can report success
    // with a zero-size layout after it is gone. Use the DOM retirement list.
    std::unique_ptr<SciterDomHandle, void (*)(void *)> anchor{nullptr, dom_close};

    int attach(Window *window, HELEMENT element)
    {
        void *ref = nullptr;
        int rc = hold_dom(window, element, &ref);
        if (rc != SCDOM_OK) return rc;
        anchor.reset(static_cast<SciterDomHandle *>(ref));
        return GRAPHIN_OK;
    }

    DomHandle *source() const { return dom_handle(anchor.get()); }
    bool live() const { return window_accepts_values(source()->owner); }
    std::thread::id thread = std::this_thread::get_id();

    explicit GraphicText(LPSciterGraphicsAPI table) : SciterText(&SCITER_OPERATIONS), api(table) {}
    ~GraphicText() override { if (handle) api->textRelease(handle); }

    int copy(void **result) override
    {
        if (thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
        if (!live()) return XL_SCITER_CLOSED;
        DomCall call(source()->owner, source());
        std::unique_ptr<GraphicText> next(new (std::nothrow) GraphicText(api));
        if (!next) return XL_SCITER_NO_MEMORY;
        int rc = next->attach(source()->owner, static_cast<HELEMENT>(source()->native));
        if (rc != GRAPHIN_OK) return rc;
        rc = api->textAddRef(handle);
        if (rc != GRAPHIN_OK) return rc;
        next->handle = handle;
        *result = next.release();
        return GRAPHIN_OK;
    }

    int metrics(float *minimum, float *maximum, float *height,
                float *ascent, float *descent, unsigned *lines) override
    {
        if (thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
        if (!live()) return XL_SCITER_CLOSED;
        DomCall call(source()->owner, source());
        return api->textGetMetrics(handle, minimum, maximum, height, ascent, descent, lines);
    }

    int box(float width, float height) override
    {
        if (thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
        if (!live()) return XL_SCITER_CLOSED;
        DomCall call(source()->owner, source());
        if (!std::isfinite(width) || !std::isfinite(height) || width < 0 || height < 0)
            return GRAPHIN_BAD_PARAM;
        return api->textSetBox(handle, width, height);
    }
};

int text_open(void *element, const char *data, size_t length, const char *style, size_t style_length,
              int explicit_style, void **result)
{
    return with_dom<HELEMENT>(element, [&](Window *window, HELEMENT he) -> int {
        if (window->resource_thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
        auto *api = window->api->GetSciterGraphicsAPI();
        if (!api || !api->textCreateForElement || !api->textCreateForElementAndStyle)
            return GRAPHIN_NOTSUPPORTED;
        std::basic_string<WCHAR> content, css;
        int rc = wide_value_input(data, length, content);
        if (rc != HV_OK) return rc;
        rc = wide_value_input(style, style_length, css);
        if (rc != HV_OK) return rc;
        // A class name is a C string. The explicit style API takes a span.
        if (!explicit_style && css.find(WCHAR(0)) != css.npos) return XL_SCITER_BAD_INPUT;
        std::unique_ptr<GraphicText> layout(new (std::nothrow) GraphicText(api));
        if (!layout) return XL_SCITER_NO_MEMORY;
        rc = layout->attach(window, he);
        if (rc != GRAPHIN_OK) return rc;
        HTEXT created = nullptr;
        UINT count = static_cast<UINT>(content.size());
        if (explicit_style)
            rc = api->textCreateForElementAndStyle(&created, content.c_str(), count, he, css.c_str(),
                                                   static_cast<UINT>(css.size()));
        else
            rc = api->textCreateForElement(&created, content.c_str(), count, he, css.empty() ? nullptr : css.c_str());
        if (rc != GRAPHIN_OK) return rc;
        if (!created) return GRAPHIN_FAILURE;
        layout->handle = created;
        *result = layout.release();
        return GRAPHIN_OK;
    });
}

struct Graphic final : SciterGraphic {
    LPSciterGraphicsAPI api;
    HIMG img = nullptr;
    HGFX gfx = nullptr;
    std::thread::id thread = std::this_thread::get_id();
    std::shared_ptr<std::vector<int>> stack;
    // Values, including copies made in script, can unwrap to the same HIMG
    // without sharing a C++ wrapper. Track native image identity until the
    // outermost paint returns, including nested paints on other images.
    static thread_local Graphic *active;
    Graphic *previous = nullptr;

    static bool in_paint(HIMG handle)
    {
        for (Graphic *p = active; p; p = p->previous)
            if (p->img == handle) return true;
        return false;
    }

    const ISciterAPI *provider;
    Graphic(LPSciterGraphicsAPI table, const ISciterAPI *owner)
        : SciterGraphic(&SCITER_OPERATIONS), api(table), provider(owner) {}

    ~Graphic() override
    {
        if (gfx) api->gRelease(gfx);
        if (img) api->imageRelease(img);
    }

    bool current() const { return thread == std::this_thread::get_id(); }

    int visit(xl_sciter_canvas_visitor callback, void *user) override
    {
        if (!current()) return XL_SCITER_BUSY;
        if (!gfx || !callback) return GRAPHIN_BAD_PARAM;
        if (!api->vWrapGfx) return GRAPHIN_NOTSUPPORTED;
        VALUE data{};
        int rc = static_cast<int>(provider->ValueInit(&data));
        if (rc != HV_OK) return rc;
        rc = api->vWrapGfx(gfx, &data);
        if (rc == GRAPHIN_OK) {
            const xl_sciter_canvas_view view{&data, provider};
            rc = callback(&view, user);
        }
        int cleared = static_cast<int>(provider->ValueClear(&data));
        return rc != GRAPHIN_OK ? rc : cleared;
    }

    int matches(const xl_sciter_canvas_view *view, int *same) override
    {
        if (!current()) return XL_SCITER_BUSY;
        if (!view || !view->value || !gfx) return GRAPHIN_BAD_PARAM;
        if (view->engine != provider) return XL_SCITER_WRONG_ENGINE;
        if (!api->vUnWrapGfx) return GRAPHIN_NOTSUPPORTED;
        HGFX other = nullptr;
        int rc = api->vUnWrapGfx(static_cast<const VALUE *>(view->value), &other);
        if (rc == GRAPHIN_OK) *same = other == gfx;
        return rc;
    }

    int native_dc(unsigned kind, xl_sciter_dc_visitor callback, void *user) override
    {
        if (!current()) return XL_SCITER_BUSY;
        if (!gfx || !callback || (kind != 1 && kind != 2)) return GRAPHIN_BAD_PARAM;
#if defined(SCITER_STANDARD) && defined(_WIN32)
        static_assert(ID2D1_RENDER_TARGET == 1 && ID2D1_DEVICE_CONTEXT == 2);
        if (!api->gGetNativeDC) return GRAPHIN_NOTSUPPORTED;
        xl_sciter_dc_view view{nullptr, kind};
        int rc = api->gGetNativeDC(gfx, kind, &view.dc);
        if (rc != GRAPHIN_OK) return rc;
        if (!view.dc) return GRAPHIN_FAILURE;
        return callback(&view, user);
#else
        (void)user;
        return GRAPHIN_NOTSUPPORTED;
#endif
    }

    struct PaintCall {
        Graphic *object;
        xl_sciter_painter invoke;
        void *user;
        int result;
    };

    static void SCAPI paint_frame(void *opaque, HGFX canvas, UINT width, UINT height)
    {
        auto &call = *static_cast<PaintCall *>(opaque);
        Graphic *target = call.object;
        if (!canvas || !target->current()) return;
        // This handle belongs to the SDK for the duration of this call.
        target->gfx = canvas;
        call.result = call.invoke(width, height, call.user);
        while (!target->stack->empty()) {
            if (target->stack->back() == 17) target->api->gStateRestore(canvas);
            else target->api->gPopClip(canvas);
            target->stack->pop_back();
        }
        target->gfx = nullptr;
    }

    int paint(xl_sciter_painter invoke, void *user) override
    {
        if (!current() || in_paint(img) || gfx) return XL_SCITER_BUSY;
        if (!invoke) return GRAPHIN_BAD_PARAM;
        if (!api->imagePaint) return GRAPHIN_NOTSUPPORTED;
        try { stack = std::make_shared<std::vector<int>>(); }
        catch (...) { return XL_SCITER_NO_MEMORY; }
        PaintCall call{this, invoke, user, GRAPHIN_FAILURE};
        previous = active;
        active = this;
        int rc = api->imagePaint(img, paint_frame, &call);
        active = previous;
        previous = nullptr;
        return rc == GRAPHIN_OK ? call.result : rc;
    }

    int copy(bool drawing, void **result) override
    {
        if (!current()) return XL_SCITER_BUSY;
        if (in_paint(img)) return XL_SCITER_BUSY;
        if (gfx && drawing) return GRAPHIN_BAD_PARAM;
        std::unique_ptr<Graphic> next(new (std::nothrow) Graphic(api, provider));
        if (!next) return XL_SCITER_NO_MEMORY;
        int rc = api->imageAddRef(img);
        if (rc != GRAPHIN_OK) return rc;
        next->img = img;
        if (drawing) {
            try { next->stack = std::make_shared<std::vector<int>>(); }
            catch (...) { return XL_SCITER_NO_MEMORY; }
            HGFX created = nullptr;
            rc = api->gCreate(img, &created);
            if (rc != GRAPHIN_OK) return rc;
            if (!created) return GRAPHIN_FAILURE;
            next->gfx = created;
        } else if (gfx) {
            rc = api->gAddRef(gfx);
            if (rc != GRAPHIN_OK) return rc;
            next->gfx = gfx;
            next->stack = stack;
        }
        *result = next.release();
        return GRAPHIN_OK;
    }

    int info(unsigned *w, unsigned *h, int *alpha) override
    {
        if (!current()) return XL_SCITER_BUSY;
        SBOOL has_alpha = false;
        int rc = api->imageGetInfo(img, w, h, &has_alpha);
        *alpha = has_alpha != 0;
        return rc;
    }

    int color(unsigned r, unsigned g, unsigned b, unsigned a, unsigned *value) override
    {
        if (!current()) return XL_SCITER_BUSY;
        if ((r | g | b | a) > 255) return GRAPHIN_BAD_PARAM;
        *value = api->RGBA(r, g, b, a);
        return GRAPHIN_OK;
    }

    int clear(unsigned value) override
    {
        if (!current()) return XL_SCITER_BUSY;
        if (in_paint(img)) return XL_SCITER_BUSY;
        return api->imageClear(img, value);
    }

    int save(unsigned encoding, unsigned quality, void **data, size_t *size) override
    {
        if (!current()) return XL_SCITER_BUSY;
        if (in_paint(img)) return XL_SCITER_BUSY;
        if (encoding > SCITER_IMAGE_ENCODING_WEBP ||
            (encoding >= SCITER_IMAGE_ENCODING_JPG && (quality < 10 || quality > 100)))
            return GRAPHIN_BAD_PARAM;
        ImageOutput output;
        int rc = api->imageSave(img, ImageOutput::receive, &output, encoding, quality);
        if (output.failed) return XL_SCITER_NO_MEMORY;
        if (rc != GRAPHIN_OK) return rc;
        if (!output.bytes) return GRAPHIN_FAILURE;
        *data = output.bytes;
        *size = output.length;
        output.bytes = nullptr;
        return GRAPHIN_OK;
    }

    int text(SciterText *source, float x, float y, unsigned position) override
    {
        auto *layout = static_cast<GraphicText *>(source);
        if (!current() || thread != layout->thread) return XL_SCITER_BUSY;
        if (!layout->live()) return XL_SCITER_CLOSED;
        if (layout->api != api) return XL_SCITER_WRONG_ENGINE;
        DomCall call(layout->source()->owner, layout->source());
        if (!gfx || !std::isfinite(x) || !std::isfinite(y) || position < 1 || position > 9)
            return GRAPHIN_BAD_PARAM;
        return api->gDrawText(gfx, layout->handle, x, y, position);
    }

    int path(void **result) override
    {
        if (!current()) return XL_SCITER_BUSY;
        if (!api->pathCreate || !api->pathAddRef || !api->pathRelease) return GRAPHIN_NOTSUPPORTED;
        std::unique_ptr<GraphicPath> next(new (std::nothrow) GraphicPath(api));
        if (!next) return XL_SCITER_NO_MEMORY;
        HPATH created = nullptr;
        int rc = api->pathCreate(&created);
        if (rc != GRAPHIN_OK) return rc;
        if (!created) return GRAPHIN_FAILURE;
        next->handle = created;
        *result = next.release();
        return GRAPHIN_OK;
    }

    int apply(SciterPath *source, unsigned mode, float opacity) override
    {
        auto *p = static_cast<GraphicPath *>(source);
        if (!current() || thread != p->thread) return XL_SCITER_BUSY;
        if (p->api != api) return XL_SCITER_WRONG_ENGINE;
        if (!gfx || mode > DRAW_FILL_AND_STROKE || !(opacity >= 0 && opacity <= 1)) return GRAPHIN_BAD_PARAM;
        if (mode) return api->gDrawPath(gfx, p->handle, static_cast<DRAW_PATH_MODE>(mode));
        // The two clip shapes share gPopClip and must respect the same state stack.
        try { stack->push_back(19); }
        catch (...) { return XL_SCITER_NO_MEMORY; }
        int rc = api->gPushClipPath(gfx, p->handle, opacity);
        if (rc != GRAPHIN_OK) stack->pop_back();
        return rc;
    }

    int points(int op, float x, float y, float z, float w, const float *coords, size_t length) override
    {
        if (!current()) return XL_SCITER_BUSY;
        if (!gfx || !coords || length % 2 || length > std::numeric_limits<UINT>::max() ||
            !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !std::isfinite(w))
            return GRAPHIN_BAD_PARAM;
        for (size_t i = 0; i < length; ++i)
            if (!std::isfinite(coords[i]) || (op == 1 && coords[i] < 0)) return GRAPHIN_BAD_PARAM;
        UINT n = static_cast<UINT>(length / 2);
        switch (op) {
        case 1: return n == 4 ? api->gRoundedRectangle(gfx, x, y, z, w, coords) : GRAPHIN_BAD_PARAM;
        case 2: return n >= 3 ? api->gPolygon(gfx, coords, n) : GRAPHIN_BAD_PARAM;
        case 3: return n >= 2 ? api->gPolyline(gfx, coords, n) : GRAPHIN_BAD_PARAM;
        default: return GRAPHIN_BAD_PARAM;
        }
    }

    int gradient(int op, float x, float y, float z, float w,
                 const xl_sciter_stop *input, size_t length) override
    {
        if (!current()) return XL_SCITER_BUSY;
        if (!gfx || !input || length < 2 || length > std::numeric_limits<UINT>::max() ||
            !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !std::isfinite(w) ||
            (op >= 3 && (z <= 0 || w <= 0))) return GRAPHIN_BAD_PARAM;
        std::vector<SC_COLOR_STOP> stops;
        try { stops.resize(length); }
        catch (...) { return XL_SCITER_NO_MEMORY; }
        float previous = 0;
        for (size_t i = 0; i < length; ++i) {
            if (!(input[i].offset >= previous && input[i].offset <= 1)) return GRAPHIN_BAD_PARAM;
            previous = input[i].offset;
            stops[i].color = input[i].color;
            stops[i].offset = previous;
        }
        UINT n = static_cast<UINT>(length);
        switch (op) {
        case 1: return api->gLineGradientLinear(gfx, x, y, z, w, stops.data(), n);
        case 2: return api->gFillGradientLinear(gfx, x, y, z, w, stops.data(), n);
        case 3: return api->gLineGradientRadial(gfx, x, y, z, w, stops.data(), n);
        case 4: return api->gFillGradientRadial(gfx, x, y, z, w, stops.data(), n);
        default: return GRAPHIN_BAD_PARAM;
        }
    }

    int map(bool inverse, float *x, float *y) override
    {
        if (!current()) return XL_SCITER_BUSY;
        if (!gfx || !std::isfinite(*x) || !std::isfinite(*y)) return GRAPHIN_BAD_PARAM;
        return inverse ? api->gScreenToWorld(gfx, x, y) : api->gWorldToScreen(gfx, x, y);
    }

    int image(SciterGraphic *source, float x, float y, float w, float h,
              unsigned left, unsigned top, unsigned sw, unsigned sh, float opacity) override
    {
        auto src = static_cast<Graphic *>(source);
        if (!current() || !src->current() || in_paint(src->img)) return XL_SCITER_BUSY;
        if (!gfx || src->gfx || src->img == img || src->api != api ||
            !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w) || !std::isfinite(h) ||
            !(opacity >= 0 && opacity <= 1) || w < 0 || h < 0 || (!w != !h) || (!sw != !sh))
            return GRAPHIN_BAD_PARAM;
        if (sw) {
            unsigned iw = 0, ih = 0;
            int alpha = 0;
            int rc = src->info(&iw, &ih, &alpha);
            if (rc != GRAPHIN_OK) return rc;
            if (left > iw || top > ih || sw > iw - left || sh > ih - top) return GRAPHIN_BAD_PARAM;
        } else if (left || top) return GRAPHIN_BAD_PARAM;
        return api->gDrawImage(gfx, src->img, x, y, w ? &w : nullptr, h ? &h : nullptr,
                               sw ? &left : nullptr, sw ? &top : nullptr,
                               sw ? &sw : nullptr, sh ? &sh : nullptr, &opacity);
    }

    int draw(int op, unsigned arg, float x, float y, float z, float w, float a, float b) override
    {
        if (!current()) return XL_SCITER_BUSY;
        if (!gfx || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
            !std::isfinite(w) || !std::isfinite(a) || !std::isfinite(b)) return GRAPHIN_BAD_PARAM;
        switch (op) {
        case 1: return api->gLine(gfx, x, y, z, w);
        case 2: return api->gRectangle(gfx, x, y, z, w);
        case 3: return api->gEllipse(gfx, x, y, z, w);
        case 4: return api->gArc(gfx, x, y, z, w, a, b);
        case 5: return arg < 2 ? GRAPHIN_BAD_PARAM : api->gStar(gfx, x, y, z, w, a, arg);
        case 6: return api->gLineColor(gfx, arg);
        case 7: return api->gFillColor(gfx, arg);
        case 8: return x < 0 ? GRAPHIN_BAD_PARAM : api->gLineWidth(gfx, x);
        case 9: return arg > 3 ? GRAPHIN_BAD_PARAM : api->gLineJoin(gfx, static_cast<SCITER_LINE_JOIN_TYPE>(arg));
        case 10: return arg > 2 ? GRAPHIN_BAD_PARAM : api->gLineCap(gfx, static_cast<SCITER_LINE_CAP_TYPE>(arg));
        case 11: return api->gFillMode(gfx, arg != 0);
        case 12: return api->gTranslate(gfx, x, y);
        case 13: return api->gScale(gfx, x, y);
        case 14: return api->gRotate(gfx, x, arg ? &y : nullptr, arg ? &z : nullptr);
        case 15: return api->gSkew(gfx, x, y);
        case 16: return api->gTransform(gfx, x, y, z, w, a, b);
        case 17:
        case 19: {
            if (op == 19 && (a < 0 || a > 1)) return GRAPHIN_BAD_PARAM;
            try { stack->push_back(op); }
            catch (...) { return XL_SCITER_NO_MEMORY; }
            int rc = op == 17 ? api->gStateSave(gfx) : api->gPushClipBox(gfx, x, y, z, w, a);
            if (rc != GRAPHIN_OK) stack->pop_back();
            return rc;
        }
        case 18:
        case 20: {
            if (stack->empty() || stack->back() != op - 1) return GRAPHIN_FAILURE;
            int rc = op == 18 ? api->gStateRestore(gfx) : api->gPopClip(gfx);
            if (rc == GRAPHIN_OK) stack->pop_back();
            return rc;
        }
        case 21: return api->gFlush ? api->gFlush(gfx) : GRAPHIN_NOTSUPPORTED;
        default: return GRAPHIN_BAD_PARAM;
        }
    }
};

thread_local Graphic *Graphic::active = nullptr;

int image_open(void *opaque, int mode, unsigned width, unsigned height, unsigned format,
               const char *data, size_t size, void **result)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (window->resource_thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
    WindowCall guard(window);
    auto *api = window->api->GetSciterGraphicsAPI();
    if (!api) return GRAPHIN_NOTSUPPORTED;
    std::unique_ptr<Graphic> graphic(new (std::nothrow) Graphic(api, window->api));
    if (!graphic) return XL_SCITER_NO_MEMORY;
    if (size > std::numeric_limits<UINT>::max() || (!data && size)) return GRAPHIN_BAD_PARAM;
    auto pixels = reinterpret_cast<const BYTE *>(data);
    int rc;
    HIMG created = nullptr;
    if (mode == 2) {
        if (!size) return GRAPHIN_BAD_PARAM;
        rc = api->imageLoad(pixels, static_cast<UINT>(size), &created);
    } else {
        if (!width || !height || width > std::numeric_limits<int>::max() / 4u / height)
            return GRAPHIN_BAD_PARAM;
        if (!mode && format <= 1) {
            rc = api->imageCreate(&created, width, height, format != 0);
        } else if (mode == 1 && format <= 2 && size == width * height * 4u) {
#ifndef SCITER_STANDARD
            if (format > 1) return GRAPHIN_NOTSUPPORTED;
#endif
            rc = api->imageCreateFromPixmap(&created, width, height, format, pixels);
        } else return GRAPHIN_BAD_PARAM;
    }
    if (rc != GRAPHIN_OK) return rc;
    if (!created) return GRAPHIN_FAILURE;
    graphic->img = created;
    *result = graphic.release();
    return GRAPHIN_OK;
}

int element_image(void *element, void **result)
{
    return with_dom<HELEMENT>(element, [&](Window *window, HELEMENT he) -> int {
        if (window->resource_thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
#ifdef SCITER_STANDARD
        auto *api = window->api->GetSciterGraphicsAPI();
        if (!api || !api->imageCreateFromElement) return GRAPHIN_NOTSUPPORTED;
        std::unique_ptr<Graphic> image(new (std::nothrow) Graphic(api, window->api));
        if (!image) return XL_SCITER_NO_MEMORY;
        HIMG created = nullptr;
        int rc = api->imageCreateFromElement(&created, he);
        if (rc != GRAPHIN_OK) return rc;
        if (!created) return GRAPHIN_FAILURE;
        image->img = created;
        *result = image.release();
        return GRAPHIN_OK;
#else
        (void)he;
        (void)result;
        return GRAPHIN_NOTSUPPORTED;
#endif
    });
}

int graphic_wrap(void *opaque, SciterGraphic *image, SciterPath *path, SciterValue **result)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window) || (!image && !path)) return XL_SCITER_CLOSED;
    if (window->resource_thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
    if ((image ? image->engine : path->engine) != &SCITER_OPERATIONS) return XL_SCITER_WRONG_ENGINE;
    auto *api = window->api->GetSciterGraphicsAPI();
    if (!api) return GRAPHIN_NOTSUPPORTED;
    if (image) {
        auto *source = static_cast<Graphic *>(image);
        if (source->api != api || source->provider != window->api) return XL_SCITER_WRONG_ENGINE;
        if (!source->current() || source->gfx || Graphic::in_paint(source->img)) return XL_SCITER_BUSY;
        if (!api->vWrapImage) return GRAPHIN_NOTSUPPORTED;
        return create_value(window, result, [&](VALUE *data) { return api->vWrapImage(source->img, data); });
    }
    auto *source = static_cast<GraphicPath *>(path);
    if (source->api != api) return XL_SCITER_WRONG_ENGINE;
    if (source->thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
    if (!api->vWrapPath) return GRAPHIN_NOTSUPPORTED;
    return create_value(window, result, [&](VALUE *data) { return api->vWrapPath(source->handle, data); });
}

int graphic_unwrap(SciterValue *opaque, bool path, void **result)
{
    auto *value = static_cast<Value *>(opaque);
    int status = value_status(value);
    if (status != HV_OK) return status;
    if (value->owner->resource_thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
    WindowCall call(value->owner);
    ValuePin pin(value);
    auto *api = value->api->GetSciterGraphicsAPI();
    if (!api) return GRAPHIN_NOTSUPPORTED;
    if (path) {
        if (!api->vUnWrapPath) return GRAPHIN_NOTSUPPORTED;
        HPATH handle = nullptr;
        status = api->vUnWrapPath(&value->data, &handle);
        if (status != GRAPHIN_OK) return status;
        if (!handle) return GRAPHIN_BAD_PARAM;
        std::unique_ptr<GraphicPath> copy(new (std::nothrow) GraphicPath(api));
        if (!copy) return XL_SCITER_NO_MEMORY;
        status = api->pathAddRef(handle);
        if (status != GRAPHIN_OK) return status;
        copy->handle = handle;
        *result = copy.release();
    } else {
        if (!api->vUnWrapImage) return GRAPHIN_NOTSUPPORTED;
        HIMG handle = nullptr;
        status = api->vUnWrapImage(&value->data, &handle);
        if (status != GRAPHIN_OK) return status;
        if (!handle) return GRAPHIN_BAD_PARAM;
        if (Graphic::in_paint(handle)) return XL_SCITER_BUSY;
        std::unique_ptr<Graphic> copy(new (std::nothrow) Graphic(api, value->api));
        if (!copy) return XL_SCITER_NO_MEMORY;
        status = api->imageAddRef(handle);
        if (status != GRAPHIN_OK) return status;
        copy->img = handle;
        *result = copy.release();
    }
    return GRAPHIN_OK;
}

int text_wrap(void *opaque, SciterText *source, SciterValue **result)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window) || !source) return XL_SCITER_CLOSED;
    if (window->resource_thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
    if (source->engine != &SCITER_OPERATIONS) return XL_SCITER_WRONG_ENGINE;
    auto *text = static_cast<GraphicText *>(source);
    if (text->thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
    if (!text->live()) return XL_SCITER_CLOSED;
    if (text->source()->owner != window) return XL_SCITER_BAD_INPUT;
    if (!text->api->vWrapText) return GRAPHIN_NOTSUPPORTED;
    void *layout = nullptr;
    int status = text->copy(&layout);
    if (status != GRAPHIN_OK) return status;
    std::shared_ptr<SciterText> anchor;
    try { anchor.reset(static_cast<SciterText *>(layout)); }
    catch (...) { return XL_SCITER_NO_MEMORY; }
    status = create_value(window, result, [&](VALUE *data) { return text->api->vWrapText(text->handle, data); });
    if (status == HV_OK) static_cast<Value *>(*result)->layout = std::move(anchor);
    return status;
}

int text_unwrap(SciterValue *opaque, void **result)
{
    auto *value = static_cast<Value *>(opaque);
    int status = value_status(value);
    if (status != HV_OK) return status;
    if (value->owner->resource_thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
    WindowCall call(value->owner);
    ValuePin pin(value);
    auto *api = value->api->GetSciterGraphicsAPI();
    if (!api || !api->vUnWrapText) return GRAPHIN_NOTSUPPORTED;
    HTEXT handle = nullptr;
    status = api->vUnWrapText(&value->data, &handle);
    if (status != GRAPHIN_OK) return status;
    if (!handle) return GRAPHIN_BAD_PARAM;
    // Arbitrary script values have no proven document lifetime. Do not
    // attach an old HTEXT to a newly loaded document.
    auto *layout = static_cast<GraphicText *>(value->layout.get());
    if (!layout || layout->handle != handle) return XL_SCITER_BAD_INPUT;
    return layout->copy(result);
}
