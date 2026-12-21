#ifndef XLANG_ROCKSDB_CONFIGURATION_ABI_H
#define XLANG_ROCKSDB_CONFIGURATION_ABI_H

#include "rocksdb_reads_abi.h"

XL_ROCKS_API void xl_rocksdb_latest_options(const char *path, rocksdb_env_t *env, rocksdb_cache_t *cache,
                                              int ignore_unknown, void **output, void **error);
XL_ROCKS_API void xl_rocksdb_latest_destroy(void *handle);
XL_ROCKS_API size_t xl_rocksdb_latest_count(void *handle);
XL_ROCKS_API const char *xl_rocksdb_latest_name(void *handle, size_t index);
XL_ROCKS_API rocksdb_options_t *xl_rocksdb_latest_database(void *handle);
XL_ROCKS_API rocksdb_options_t *xl_rocksdb_latest_family(void *handle, size_t index);
XL_ROCKS_API void *xl_rocksdb_option_parse(rocksdb_options_t *base, const char *text, rocksdb_options_t *target);
XL_ROCKS_API void *xl_rocksdb_option_stats(rocksdb_options_t *options);
XL_ROCKS_API int xl_rocksdb_log_dir(rocksdb_options_t *options, const char *path);
XL_ROCKS_API int xl_rocksdb_wal_dir(rocksdb_options_t *options, const char *path);
XL_ROCKS_API void xl_rocksdb_option_multipliers(rocksdb_options_t *options, const int *values, size_t count);
XL_ROCKS_API void *xl_rocksdb_delimited_new(const char *separator, size_t size);
XL_ROCKS_API size_t xl_rocksdb_delimited_length(void *handle, const char *key, size_t size);
XL_ROCKS_API void xl_rocksdb_delimited_destroy(void *handle);
XL_ROCKS_API void xl_rocksdb_delimited_take(rocksdb_options_t *options, void *handle);
XL_ROCKS_API int xl_rocksdb_option_prefix(rocksdb_options_t *options, int identity, size_t length);
XL_ROCKS_API void *xl_rocksdb_with_options(const char *path, rocksdb_options_t *options, int sync,
                              int read_only, int reject_wal, int with_ttl, int ttl);
XL_ROCKS_API void *xl_rocksdb_trim_columns(const char *path, rocksdb_options_t *config, void *handle, int sync,
                              const char *const *names, int count, const char *timestamp, size_t length);
XL_ROCKS_API void *xl_rocksdb_ttl_columns(const char *path, rocksdb_options_t *config, void *list, int sync,
                                    const char *const *names, const int *ttls, int count);
XL_ROCKS_API int xl_rocksdb_uses_ttl(void *handle);
XL_ROCKS_API void xl_rocksdb_family_create_ttl(void *handle, const char *name, rocksdb_options_t *config,
                                    int ttl, void **out_family, void **out_error);
XL_ROCKS_API void *xl_rocksdb_secondary(const char *path, const char *secondary_path, rocksdb_options_t *config);
XL_ROCKS_API void *xl_rocksdb_secondary_columns(const char *path, const char *secondary_path,
                                    rocksdb_options_t *config, void *list, const char *const *names, int count);
XL_ROCKS_API int xl_rocksdb_is_secondary(void *handle);
XL_ROCKS_API void *xl_rocksdb_catch_up(void *handle);
XL_ROCKS_API void *xl_rocksdb_descriptors_create(int count);
XL_ROCKS_API void xl_rocksdb_descriptors_set(void *handle, int index, rocksdb_options_t *config);
XL_ROCKS_API void xl_rocksdb_descriptors_close(void *handle);
XL_ROCKS_API void *xl_rocksdb_descriptors_open(const char *path, rocksdb_options_t *config, void *handle,
                                  int sync, int read_only, int reject_wal, const char *const *names, int count);
XL_ROCKS_API void *xl_rocksdb_property(void *handle, void *column, const char *name);
XL_ROCKS_API int xl_rocksdb_property_int(void *handle, void *column, const char *name, uint64_t *value);
XL_ROCKS_API void *xl_rocksdb_set_options(void *handle, void *column, const char *const *keys, const char *const *values, int count);
XL_ROCKS_API void xl_rocksdb_manual_compaction(void *database, int enable);
XL_ROCKS_API void *xl_rocksdb_delete_files_in_range(void *database, void *column, int has_first,
    const char *first, size_t n, int has_limit, const char *limit, size_t m);
XL_ROCKS_API void *xl_rocksdb_suggest_compact(void *handle, void *column, int has_first, const char *first, size_t n,
                                 int has_limit, const char *limit, size_t m);
XL_ROCKS_API void xl_rocksdb_compact(void *handle, void *column, rocksdb_compactoptions_t *settings,
                        int has_first, const char *first, size_t n, int has_limit, const char *limit, size_t m,
                        int has_history, const char *history, size_t size);
XL_ROCKS_API int xl_rocksdb_cancel_background(void *handle, int wait);
XL_ROCKS_API int xl_rocksdb_wait_compact(void *handle, rocksdb_wait_for_compact_options_t *settings, void **failure);
XL_ROCKS_API void xl_rocksdb_history_low(void *column, void **data, size_t *size, void **failure);
XL_ROCKS_API void *xl_rocksdb_history_increase(void *column, const char *timestamp, size_t size);
XL_ROCKS_API void xl_rocksdb_family_create_many(void *handle, rocksdb_options_t *config, const char *const *names,
                                               int count, void **out_group, void **out_error);
XL_ROCKS_API void xl_rocksdb_family_create_with(void *handle, const char *name, rocksdb_options_t *config,
                                               void **out_family, void **out_error);

#endif
