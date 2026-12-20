#ifndef XLANG_ROCKSDB_COLUMNS_ABI_H
#define XLANG_ROCKSDB_COLUMNS_ABI_H

#include <stddef.h>
#include <stdint.h>
#include <__xl_runtime/xrt_decl.h>

#if defined(_WIN32) && defined(XL_KV_BUILD_DLL)
#define XL_ROCKS_API __declspec(dllexport)
#else
#define XL_ROCKS_API
#endif

XL_ROCKS_API void *xl_rocksdb_columns_open(const char *path, int create, int create_columns,
                                         int read_only, int reject_wal, int sync,
                                         const char *const *names, int count);
XL_ROCKS_API void *xl_rocksdb_columns_open_configured(const char *path, int create, int create_columns,
                                                    int read_only, int reject_wal, int sync, int uint64_add,
                                                    const char *const *names, int count);
XL_ROCKS_API void *xl_rocksdb_columns_open_options(const char *path, int create, int create_columns,
                                                 int read_only, int reject_wal, int sync, int uint64_add,
                                                 const char *settings, void *manager, const char *const *names, int count);
XL_ROCKS_API const char *xl_rocksdb_columns_error(void *operation);
XL_ROCKS_API void *xl_rocksdb_columns_database(void *operation);
XL_ROCKS_API void *xl_rocksdb_columns_take(void *operation, int index);
XL_ROCKS_API void xl_rocksdb_columns_dispose(void *operation);
XL_ROCKS_API void *xl_rocksdb_columns_list(const char *path);
XL_ROCKS_API const char *xl_rocksdb_columns_list_error(void *operation);
XL_ROCKS_API size_t xl_rocksdb_columns_list_count(void *operation);
XL_ROCKS_API void xl_rocksdb_columns_list_name(void *operation, size_t index, xstrview *out);
XL_ROCKS_API void xl_rocksdb_columns_list_dispose(void *operation);
XL_ROCKS_API void xl_rocksdb_family_create(void *database, const char *name, void **family, void **error);
XL_ROCKS_API void *xl_rocksdb_family_default(void *database);
XL_ROCKS_API void xl_rocksdb_family_close(void *family);
XL_ROCKS_API void xl_rocksdb_family_create_defaults(void *handle, const char *const *names, int count, void **out_group, void **out_error);
XL_ROCKS_API int xl_rocksdb_created_count(void *handle);
XL_ROCKS_API void xl_rocksdb_family_name(void *handle, void **data, size_t *length);
XL_ROCKS_API void xl_rocksdb_family_name_view(void *data, size_t length, xstrview *out);
XL_ROCKS_API uint32_t xl_rocksdb_family_id(void *family);
XL_ROCKS_API void *xl_rocksdb_family_database(void *family);
XL_ROCKS_API void *xl_rocksdb_family_drop(void *family);
XL_ROCKS_API void *xl_rocksdb_family_put(void *family, const char *key, size_t key_length,
                                       const char *value, size_t value_length);
XL_ROCKS_API void *xl_rocksdb_family_remove(void *family, const char *key, size_t key_length);
XL_ROCKS_API void *xl_rocksdb_family_get(void *family, void *snapshot, const char *key, size_t key_length);
XL_ROCKS_API void *xl_rocksdb_family_remove_range(void *family, const char *start, size_t start_length,
                                                const char *limit, size_t limit_length);

XL_ROCKS_API void *xl_rocksdb_snapshot_create(void *database);
XL_ROCKS_API void xl_rocksdb_snapshot_close(void *snapshot);
XL_ROCKS_API uint64_t xl_rocksdb_snapshot_sequence(void *snapshot);
struct rocksdb_perfcontext_t;
XL_ROCKS_API void *xl_rocksdb_perf_report(struct rocksdb_perfcontext_t *context, unsigned char exclude_zero);
XL_ROCKS_API int xl_rocksdb_perf_level(int level);
XL_ROCKS_API int xl_rocksdb_perf_active(void);
XL_ROCKS_API int xl_rocksdb_perf_begin(int level);
XL_ROCKS_API void xl_rocksdb_perf_end(void);
XL_ROCKS_API void *xl_rocksdb_snapshot_database(void *snapshot);
XL_ROCKS_API void *xl_rocksdb_snapshot_get(void *snapshot, const char *key, size_t key_length);
XL_ROCKS_API void *xl_rocksdb_iterator_create(void *database, void *family, void *snapshot);
XL_ROCKS_API void xl_rocksdb_iterator_close(void *iterator);
XL_ROCKS_API int xl_rocksdb_iterator_valid(void *iterator);
XL_ROCKS_API void xl_rocksdb_iterator_first(void *iterator);
XL_ROCKS_API void xl_rocksdb_iterator_last(void *iterator);
XL_ROCKS_API void xl_rocksdb_iterator_next(void *iterator);
XL_ROCKS_API void xl_rocksdb_iterator_previous(void *iterator);
XL_ROCKS_API void xl_rocksdb_iterator_seek(void *iterator, const char *key, size_t key_length, int backward);
XL_ROCKS_API void xl_rocksdb_iterator_value(void *iterator, int key, xbytesview *out);
XL_ROCKS_API void *xl_rocksdb_iterator_error(void *iterator);

XL_ROCKS_API void *xl_rocksdb_batch_create(void);
XL_ROCKS_API void xl_rocksdb_batch_close(void *batch);
XL_ROCKS_API void xl_rocksdb_batch_clear(void *batch);
XL_ROCKS_API int xl_rocksdb_batch_count(void *batch);
XL_ROCKS_API int xl_rocksdb_batch_put(void *batch, void *family, const char *key, size_t key_length,
                                     const char *value, size_t value_length);
XL_ROCKS_API int xl_rocksdb_batch_remove(void *batch, void *family, const char *key, size_t key_length);
XL_ROCKS_API int xl_rocksdb_batch_remove_range(void *batch, void *family, const char *start, size_t start_length,
                                              const char *limit, size_t limit_length);
XL_ROCKS_API int xl_rocksdb_batch_write(void *database, void *batch, void **error);

#endif
