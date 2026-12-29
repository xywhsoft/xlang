#ifndef XL_GLAD_BINDING_ABI_H
#define XL_GLAD_BINDING_ABI_H

#include <stddef.h>
#include <stdint.h>

typedef void *(*xl_gl_resolver)(void *user, const char *name);
const char *xl_gl_proc_name(const char *name);
int xl_gl_load(void *handle, xl_gl_resolver resolver, void *user);
void xl_gl_shader_source(void *table, unsigned int shader, const char *text, size_t length);
void xl_gl_write(void *destination, const char *bytes, size_t length);

int xl_gl_map_read(void *table, unsigned int buffer, int64_t offset, size_t count, void **out);
int xl_gl_map_write(void *table, unsigned int buffer, int64_t offset, const uint8_t *data, size_t count);

int xl_gl_target_begin(void *context, unsigned int texture, int level, void **target, int *width, int *height);
int xl_gl_target_end(void *target);
void xl_gl_framebuffer_size(void *handle, int *width, int *height);
int xl_gl_texture_rgba(void *handle, int width, int height, int stride, int top_down,
                       const uint8_t *data, size_t length, unsigned int *texture);
int xl_gl_update_texture_rgba(void *handle, unsigned int texture, int level, int x, int y,
                              int width, int height, int stride, int top_down,
                              const uint8_t *data, size_t length);
int xl_gl_read_texture_rgba(void *handle, unsigned int texture, int level, int budget, int top_down,
                            int *width, int *height, void **pixels);
int xl_gl_read_region_rgba(void *handle, unsigned int texture, int level, int x, int y,
                            int width, int height, int budget, int top_down, void **pixels);
int xl_gl_back_rgba(void *handle, int x, int y, int width, int height, int top_down, void **pixels);

int xl_gl_debug_start(void *handle, int capacity, int width, int synchronous);
int xl_gl_debug_note(void *handle, unsigned int id, const uint8_t *data, size_t length);
void xl_gl_debug_stop(void *handle);
uint64_t xl_gl_debug_count(void *handle, int dropped);
void xl_gl_debug_pop(void *handle, void **data, unsigned int *source, unsigned int *type,
                     unsigned int *id, unsigned int *severity, int *size, int *length);

#endif
