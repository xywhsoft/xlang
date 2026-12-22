#pragma once

#include "sciter_binding_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    unsigned abiVersion;
    unsigned major;
    unsigned minor;
    unsigned revision;
    unsigned build;
} xl_sciter_engine_version;

typedef struct {
    int x;
    int y;
    int width;
    int height;
    intptr_t nativeResult;
} xl_sciter_placement;

enum {
    XL_SCITER_CSS_BASE_URL = 1,
    XL_SCITER_CSS_MEDIA = 2,
    XL_SCITER_PLACEMENT_POSITION = 1,
    XL_SCITER_PLACEMENT_SIZE = 2
};

int xl_sciter_window_load_file(void *window, const char *path, size_t length);
int xl_sciter_window_load_html(void *window, const char *data, size_t length,
                                const char *base_url, size_t base_length, int has_base);
int xl_sciter_window_set_home_url(void *window, const char *url, size_t length);
int xl_sciter_master_css(const char *engine, int legacy, const char *css, size_t length, int append);
int xl_sciter_window_set_css(void *window, const char *css, size_t length,
                             const char *base_url, size_t base_length,
                             const char *media, size_t media_length, unsigned selectors);
int xl_sciter_window_set_media_type(void *window, const char *media, size_t length);
int xl_sciter_window_set_media_vars(void *window, void *vars);
int xl_sciter_window_set_option(void *window, unsigned option, uintptr_t value, int engine_wide);
int xl_sciter_window_get_ppi(void *window, unsigned *x, unsigned *y);
int xl_sciter_window_min_width(void *window, unsigned *width);
int xl_sciter_window_min_height(void *window, unsigned width, unsigned *height);
int xl_sciter_window_engine_version(void *window, xl_sciter_engine_version *version);
/* Zero stops capture without discarding queued messages. Only HV_OK_TRUE
 * returns one record. Release its UTF-8 string with xl_sciter_free. */
int xl_sciter_window_debug(void *window, unsigned capacity);
int xl_sciter_window_debug_status(void *window, unsigned *queued, uint64_t *dropped, int *active);
int xl_sciter_window_next_debug(void *window, unsigned *source, unsigned *severity, void **data, size_t *length);
int xl_sciter_window_host_attached(void *window, int *attached);
int xl_sciter_window_atom(void *window, const char *name, size_t length, uint64_t *atom);
int xl_sciter_set_global_integers(void *window, const int *items, int count,
                                  const char *name, size_t length);
int xl_sciter_release_global_asset(void *window, const char *name, size_t length);
int xl_sciter_window_atom_name(void *window, uint64_t atom, void **data, size_t *length);
int xl_sciter_window_set_variable(void *window, const char *name, size_t length, void *value);
/* mode 0 calls a window function. Element modes 1/2 call a function/method
 * and 3 evaluates a script. Arguments belong to the same document window. */
int xl_sciter_script(void *window, void *element, int mode, const char *text, size_t length,
                     void *arguments, void **result);
int xl_sciter_window_get_variable(void *window, const char *name, size_t length, void **result);
int xl_sciter_window_get_state(void *window, intptr_t *state);
int xl_sciter_window_set_state(void *window, unsigned state, intptr_t *result);
int xl_sciter_window_activate(void *window, int bring_to_front, intptr_t *result);
int xl_sciter_window_get_placement(void *window, xl_sciter_placement *placement);
int xl_sciter_window_set_placement(void *window, int x, int y, int width, int height,
                                   unsigned fields, intptr_t *result);

#ifdef __cplusplus
}
#endif
