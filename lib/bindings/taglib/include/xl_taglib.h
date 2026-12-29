#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

void *xl_tag_open(const char *path);
void *xl_tag_open_bytes(const char *data, size_t length);
int xl_tag_encode(void *handle);
xbytesview xl_tag_encoded(void *handle);
void xl_tag_close(void *handle);
int xl_tag_info(void *handle, int field);
int xl_tag_list(void *handle, const char *key);
xstrview xl_tag_item(void *handle, int index);
int xl_tag_push(void *handle, const char *value, int first);
int xl_tag_apply(void *handle, const char *key, int remove);
int xl_tag_picture(void *handle, int index);
xbytesview xl_tag_data(void *handle);
int xl_tag_append(void *handle, const char *data, size_t length, const char *mime,
                  const char *description, const char *kind);
int xl_tag_erase(void *handle, int index);
int xl_tag_stage(void *handle, const char *path);
xstrview xl_tag_error(void *handle);

#ifdef __cplusplus
}
#endif
