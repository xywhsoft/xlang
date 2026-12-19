#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

int xl_sciter_element_image(void *element, void **result);
int xl_sciter_text_open(void *element, const char *text, size_t length, const char *style,
                        size_t style_length, int explicit_style, void **result);
int xl_sciter_image_value(void *window, void *image, void **value);
int xl_sciter_text_value(void *window, void *text, void **value);
int xl_sciter_value_text_layout(void *value, void **text);
int xl_sciter_path_value(void *window, void *path, void **value);
int xl_sciter_value_image(void *value, void **image);
int xl_sciter_value_path(void *value, void **path);
int xl_sciter_text_copy(void *text, void **copy);
void xl_sciter_text_close(void *text);
int xl_sciter_text_metrics(void *text, float *minimum, float *maximum, float *height,
                           float *ascent, float *descent, unsigned *lines);
int xl_sciter_text_box(void *text, float width, float height);
int xl_sciter_graphic_text(void *gfx, void *text, float x, float y, unsigned position);

typedef struct xl_sciter_stop {
    unsigned color;
    float offset;
} xl_sciter_stop;
int xl_sciter_path_open(void *graphic, void **path);
int xl_sciter_path_copy(void *path, void **copy);
void xl_sciter_path_close(void *path);
int xl_sciter_path_edit(void *path, int op, unsigned flags, float x, float y,
                         float z, float w, float a, float b);
int xl_sciter_graphic_path(void *gfx, void *path, unsigned mode, float opacity);
int xl_sciter_graphic_points(void *gfx, int op, float x, float y, float z, float w,
                             const float *coords, size_t length);
int xl_sciter_graphic_gradient(void *gfx, int op, float x, float y, float z, float w,
                               const xl_sciter_stop *stops, size_t length);

/* Valid only inside the callback. A native consumer may cast value to
 * const VALUE* or dc to the requested borrowed Direct2D interface. */
typedef struct xl_sciter_canvas_view {
    const void *value;
    const void *engine;
} xl_sciter_canvas_view;
typedef struct xl_sciter_dc_view {
    void *dc;
    unsigned kind;
} xl_sciter_dc_view;
typedef int (*xl_sciter_canvas_visitor)(const xl_sciter_canvas_view *, void *);
typedef int (*xl_sciter_dc_visitor)(const xl_sciter_dc_view *, void *);
int xl_sciter_canvas_visit(void *graphic, xl_sciter_canvas_visitor visitor, void *user);
int xl_sciter_canvas_matches(void *graphic, const xl_sciter_canvas_view *view, int *matches);
int xl_sciter_canvas_dc(void *graphic, unsigned kind, xl_sciter_dc_visitor visitor, void *user);

typedef int (*xl_sciter_painter)(unsigned width, unsigned height, void *user);
int xl_sciter_image_paint(void *image, xl_sciter_painter callback, void *user);
int xl_sciter_image_open(void *window, int mode, unsigned width, unsigned height, unsigned format,
                         const char *bytes, size_t size, void **result);
void xl_sciter_graphic_close(void *object);
int xl_sciter_graphic_copy(void *object, int draw, void **result);
int xl_sciter_image_info(void *image, unsigned *width, unsigned *height, int *alpha);
int xl_sciter_image_save(void *image, unsigned encoding, unsigned quality, void **data, size_t *size);
int xl_sciter_image_color(void *image, unsigned r, unsigned g, unsigned b, unsigned a, unsigned *color);
int xl_sciter_image_clear(void *image, unsigned color);
int xl_sciter_graphic_draw(void *gfx, int op, unsigned arg, float x, float y,
                           float z, float w, float a, float b);
int xl_sciter_graphic_map(void *gfx, int inverse, float x, float y, float *px, float *py);
int xl_sciter_graphic_image(void *gfx, void *image, float x, float y, float width, float height,
                            unsigned left, unsigned top, unsigned sw, unsigned sh, float opacity);

#ifdef __cplusplus
}
#endif
