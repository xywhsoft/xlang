#ifndef XLANG_YAML_BINDING_H
#define XLANG_YAML_BINDING_H

#include <stddef.h>

#if defined(_WIN32) && defined(XL_YAML_BUILD_DLL)
#define XL_YAML_API __declspec(dllexport)
#elif defined(__GNUC__)
#define XL_YAML_API __attribute__((visibility("default")))
#else
#define XL_YAML_API
#endif

/* An invalid document retains its diagnostic and still requires close. */
XL_YAML_API void *xl_yaml_open(const char *input, size_t length);
XL_YAML_API void xl_yaml_close(void *handle);
XL_YAML_API int xl_yaml_valid(void *handle);
XL_YAML_API const char *xl_yaml_error(void *handle);
XL_YAML_API int xl_yaml_error_line(void *handle);
XL_YAML_API int xl_yaml_error_column(void *handle);
XL_YAML_API void *xl_yaml_node(void *handle, const char *path, size_t length);
XL_YAML_API int xl_yaml_kind(void *node);
XL_YAML_API int xl_yaml_count(void *node);
XL_YAML_API size_t xl_yaml_scalar_length(void *node);
XL_YAML_API void *xl_yaml_copy_scalar(void *node);
XL_YAML_API void *xl_yaml_emit(void *handle);
XL_YAML_API void xl_yaml_free(void *output);

#endif
