#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
void *xl_sciter_open_gtk_widget(const char *engine, int width, int height);
/* Borrowed until the GTK child or its Sciter window is destroyed. */
void *xl_sciter_gtk_handle(void *window);
int xl_sciter_attach_gtk_preview(void *window);
void *xl_sciter_open_directx(const char *engine, int width, int height, int driver);
int xl_sciter_paint_directx(void *window, void *element, int mode, void **data, size_t *length);
void *xl_sciter_open_child(const char *engine, int legacy, void *parent, int width, int height, int default_proc);
void *xl_sciter_open(const char *engine, int legacy, int width, int height);
void xl_sciter_close(void *window);
int xl_sciter_html(void *window, const char *html);
int xl_sciter_eval_integer(void *window, const char *source, int *result);
void xl_sciter_show(void *window);
void xl_sciter_run(void *window);
int xl_sciter_pump_messages(void *window, unsigned limit, unsigned *dispatched, int *quit);
typedef struct xl_sciter_factory_view xl_sciter_factory_view;
typedef int (*xl_sciter_factory_visitor)(const xl_sciter_factory_view *view, void *user);
int xl_sciter_window_factory(void *window, int writing, xl_sciter_factory_visitor visit, void *user);
void *xl_sciter_factory_handle(const xl_sciter_factory_view *view);
int xl_sciter_factory_dpi(const xl_sciter_factory_view *view, double *x, double *y);
int xl_sciter_factory_fonts(const xl_sciter_factory_view *view, unsigned *count);
int xl_sciter_factory_has_font(const xl_sciter_factory_view *view, const char *name, size_t size, int *found);
int xl_sciter_render_d2d(void *window, void *target);
int xl_sciter_run_checked(void *window);

enum {
    XL_SCITER_CLOSED = -1000,
    XL_SCITER_BAD_INPUT = -1001,
    XL_SCITER_NO_MEMORY = -1002,
    XL_SCITER_EVAL_FAILED = -1003,
    XL_SCITER_WRONG_ENGINE = -1004,
    XL_SCITER_BUSY = -1005,
    XL_SCITER_REJECTED = -1007,
    XL_SCITER_UNSUPPORTED = -1008
};

int xl_sciter_eval_value(void *window, const char *source, size_t length, void **result);
int xl_sciter_new_value(void *window, void **result);
void xl_sciter_value_close(void *value);
int xl_sciter_value_type(void *value, unsigned *type, unsigned *units);
int xl_sciter_value_int(void *value, int *result);
int xl_sciter_value_int64(void *value, int64_t *result);
int xl_sciter_value_float(void *value, double *result);
int xl_sciter_value_text(void *value, void **data, size_t *length);
int xl_sciter_value_bytes(void *value, void **data, size_t *length);
int xl_sciter_value_set_bytes(void *value, const char *data, size_t length, unsigned units);
int xl_sciter_value_count(void *value, int *result);
int xl_sciter_value_item(void *value, int index, void **result);
int xl_sciter_value_key(void *value, int index, void **result);
int xl_sciter_value_isolate(void *value);
int xl_sciter_value_reset(void *value);
int xl_sciter_value_clone(void *value, void **result);
int xl_sciter_value_compare(void *value, void *other);
int xl_sciter_value_set_int(void *value, int number, unsigned type, unsigned units);
int xl_sciter_value_set_int64(void *value, int64_t number, unsigned type, unsigned units);
int xl_sciter_value_set_float(void *value, double number, unsigned type, unsigned units);
int xl_sciter_value_set_text(void *value, const char *data, size_t length, unsigned units);
int xl_sciter_value_set_item(void *value, int index, void *item);
int xl_sciter_value_lookup(void *value, void *key, void **result);
int xl_sciter_value_set_key(void *value, void *key, void *item);
int xl_sciter_value_to_string(void *value, unsigned mode);
int64_t xl_sciter_value_from_string(void *value, const char *data, size_t length, unsigned mode);
int xl_sciter_value_is_native_functor(void *value, int *result);
int xl_sciter_value_invoke(void *value, void *arguments, void *receiver,
                           const char *url, size_t url_length, int has_url, void **result);

typedef struct xl_sciter_value_view xl_sciter_value_view;
typedef int (*xl_sciter_value_visitor)(const xl_sciter_value_view *key,
                                       const xl_sciter_value_view *item, void *user);
int xl_sciter_value_enumerate(void *value, xl_sciter_value_visitor visit, void *user);
int xl_sciter_view_type(const xl_sciter_value_view *view, unsigned *type, unsigned *units);
int xl_sciter_view_int(const xl_sciter_value_view *view, int *result);
int xl_sciter_view_int64(const xl_sciter_value_view *view, int64_t *result);
int xl_sciter_view_float(const xl_sciter_value_view *view, double *result);
int xl_sciter_view_text(const xl_sciter_value_view *view, void **data, size_t *length);
int xl_sciter_view_bytes(const xl_sciter_value_view *view, void **data, size_t *length);
int xl_sciter_view_count(const xl_sciter_value_view *view, int *result);
int xl_sciter_view_copy(const xl_sciter_value_view *view, void **result);

void xl_sciter_free(void *data);
#ifdef __cplusplus
}
#endif
