#ifndef XORT_MEMORY_H
#define XORT_MEMORY_H
#include <stddef.h>
#include <stdint.h>
typedef struct XOrtSession XOrtSession;
/* Windows only. Each session is owned by caller; do not run or close it
 * concurrently. A fresh UTF-8 error buffer belongs to the caller. */
XOrtSession *xort_open_ex(const char *dll_path, const char *model_path, char *error, size_t error_capacity);
XOrtSession *xort_open(const char *dll_path, const char *model_path);
void xort_close(XOrtSession *session);
/* out_count is the required number of floats if output capacity is too small.
 * out_rank/dims are published only on success, or on insufficient output
 * capacity; rank may exceed dims_capacity. Input is copied before ORT sees it. */
int xort_run_ex(XOrtSession *session, const char *input, const void *bytes, size_t length,
                int64_t n, int64_t c, int64_t h, int64_t w, const char *output,
                void *dest, size_t capacity, size_t *out_count,
                int64_t *dims, size_t dims_capacity, size_t *out_rank,
                char *error, size_t error_capacity);
int xort_run(XOrtSession *session, const char *input, const void *bytes, size_t length,
             int64_t n, int64_t c, int64_t h, int64_t w, const char *output,
             void *dest, size_t capacity, size_t *out_count);
#endif
