#pragma once
#include "../include/sciter_graphics_abi.h"

struct SciterText {
    const void *engine;
    explicit SciterText(const void *api) : engine(api) {}
    virtual ~SciterText() = default;
    virtual int copy(void **result) = 0;
    virtual int metrics(float *minimum, float *maximum, float *height,
                        float *ascent, float *descent, unsigned *lines) = 0;
    virtual int box(float width, float height) = 0;
};

struct SciterPath {
    const void *engine;
    explicit SciterPath(const void *api) : engine(api) {}
    virtual ~SciterPath() = default;
    virtual int copy(void **result) = 0;
    virtual int edit(int op, unsigned flags, float x, float y, float z, float w, float a, float b) = 0;
};

// Graphics handles retain the SDK vtable that created them. A drawing
// context has an additional reference to the backing image.
struct SciterGraphic {
    const void *engine;
    explicit SciterGraphic(const void *api) : engine(api) {}
    virtual ~SciterGraphic() = default;
    virtual int text(SciterText *layout, float x, float y, unsigned position) = 0;
    virtual int path(void **result) = 0;
    virtual int apply(SciterPath *path, unsigned mode, float opacity) = 0;
    virtual int points(int op, float x, float y, float z, float w, const float *coords, size_t length) = 0;
    virtual int gradient(int op, float x, float y, float z, float w,
                         const xl_sciter_stop *stops, size_t length) = 0;
    virtual int visit(xl_sciter_canvas_visitor callback, void *user) = 0;
    virtual int matches(const xl_sciter_canvas_view *view, int *same) = 0;
    virtual int native_dc(unsigned kind, xl_sciter_dc_visitor callback, void *user) = 0;
    virtual int paint(xl_sciter_painter callback, void *user) = 0;
    virtual int copy(bool draw, void **result) = 0;
    virtual int info(unsigned *width, unsigned *height, int *alpha) = 0;
    virtual int save(unsigned encoding, unsigned quality, void **data, size_t *size) = 0;
    virtual int color(unsigned r, unsigned g, unsigned b, unsigned a, unsigned *value) = 0;
    virtual int clear(unsigned value) = 0;
    virtual int draw(int op, unsigned arg, float x, float y, float z, float w, float a, float b) = 0;
    virtual int map(bool inverse, float *px, float *py) = 0;
    virtual int image(SciterGraphic *src, float x, float y, float width, float height,
                      unsigned left, unsigned top, unsigned sw, unsigned sh, float opacity) = 0;
};
