#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
void *xl_sciter_open(const char *engine, int legacy, int width, int height);
void xl_sciter_close(void *window);
int xl_sciter_html(void *window, const char *html);
int xl_sciter_eval_integer(void *window, const char *source, int *result);
void xl_sciter_show(void *window);
void xl_sciter_run(void *window);

enum {
    XL_SCITER_CLOSED = -1000,
    XL_SCITER_BAD_INPUT = -1001,
    XL_SCITER_NO_MEMORY = -1002,
    XL_SCITER_EVAL_FAILED = -1003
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
void xl_sciter_free(void *data);
#ifdef __cplusplus
}
#endif
