#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

size_t xl_pk_begin(const char *data, size_t length);
int xl_pk_finish(size_t handle, const char *data, size_t length);
const char *xl_pk_field(size_t handle, int which);
long long xl_pk_count(size_t handle);
void xl_pk_close(size_t handle);

#ifdef __cplusplus
}
#endif
