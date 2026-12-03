#ifndef XLANG_KV_BINDING_H
#define XLANG_KV_BINDING_H

#include <stddef.h>

#if defined(_WIN32) && defined(XL_KV_BUILD_DLL)
#define XL_KV_API __declspec(dllexport)
#elif defined(__GNUC__)
#define XL_KV_API __attribute__((visibility("default")))
#else
#define XL_KV_API
#endif

#define XL_KV_JOIN_INNER(prefix, name) prefix##name
#define XL_KV_JOIN(prefix, name) XL_KV_JOIN_INNER(prefix, name)
#if defined(XL_KV_ROCKSDB)
#define XL_KV(name) XL_KV_JOIN(xl_rocksdb_, name)
#else
#define XL_KV(name) XL_KV_JOIN(xl_leveldb_, name)
#endif

XL_KV_API void *XL_KV(open)(const char *path, int create, int exclusive, int sync);
XL_KV_API int XL_KV(valid)(void *database);
XL_KV_API const char *XL_KV(open_error)(void *database);
XL_KV_API void XL_KV(close)(void *database);
XL_KV_API void *XL_KV(put)(void *database, const char *key, size_t key_size,
                          const char *value, size_t value_size);
XL_KV_API void *XL_KV(remove)(void *database, const char *key, size_t key_size);
XL_KV_API void *XL_KV(get)(void *database, const char *key, size_t key_size);
XL_KV_API int XL_KV(found)(void *result);
XL_KV_API size_t XL_KV(length)(void *result);
XL_KV_API void *XL_KV(take)(void *result);
XL_KV_API const char *XL_KV(read_error)(void *result);
XL_KV_API void XL_KV(dispose)(void *result);
XL_KV_API const char *XL_KV(error_text)(void *error);
XL_KV_API void XL_KV(free_text)(void *data);

#ifndef XL_KV_ROCKSDB
struct leveldb_writebatch_t;
struct leveldb_iterator_t;
XL_KV_API void *XL_KV(write_batch)(void *database, struct leveldb_writebatch_t *batch);
XL_KV_API void *XL_KV(snapshot_create)(void *database, int verify_checksums, int fill_cache);
XL_KV_API void XL_KV(snapshot_destroy)(void *snapshot);
XL_KV_API void *XL_KV(snapshot_get)(void *snapshot, const char *key, size_t key_size);
XL_KV_API struct leveldb_iterator_t *XL_KV(snapshot_iterator)(void *snapshot);
XL_KV_API struct leveldb_iterator_t *XL_KV(iterator_create)(void *database, int verify_checksums, int fill_cache);
XL_KV_API void XL_KV(iterator_key)(const struct leveldb_iterator_t *iterator, void **data, size_t *length);
XL_KV_API void XL_KV(iterator_value)(const struct leveldb_iterator_t *iterator, void **data, size_t *length);
XL_KV_API void *XL_KV(iterator_error)(const struct leveldb_iterator_t *iterator);
XL_KV_API void XL_KV(free_copy)(void *data);
#endif

#endif
