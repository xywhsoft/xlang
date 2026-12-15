#ifndef XL_GLAD_BINDING_ABI_H
#define XL_GLAD_BINDING_ABI_H

#include <stddef.h>

typedef void *(*xl_gl_resolver)(void *user, const char *name);
const char *xl_gl_proc_name(const char *name);
int xl_gl_load(void *handle, xl_gl_resolver resolver, void *user);
void xl_gl_shader_source(void *table, unsigned int shader, const char *text, size_t length);
void xl_gl_write(void *destination, const char *bytes, size_t length);

#endif
