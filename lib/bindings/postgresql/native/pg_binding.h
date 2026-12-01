#ifndef XLANG_PG_BINDING_H
#define XLANG_PG_BINDING_H

#if defined(_WIN32) && defined(XL_PG_BUILD_DLL)
#define XL_PG_API __declspec(dllexport)
#elif defined(__GNUC__)
#define XL_PG_API __attribute__((visibility("default")))
#else
#define XL_PG_API
#endif

XL_PG_API void *xl_pg_exec_text(void *connection, const char *sql,
                               const char *const *parameters, int count);
XL_PG_API const char *xl_pg_error_field(void *result, int field);

#endif
