#ifndef XLANG_LEVELDB_SST_ABI_H
#define XLANG_LEVELDB_SST_ABI_H

#include <stddef.h>
#include <stdint.h>
#include <leveldb/c.h>
#include <__xl_runtime/xrt_decl.h>

#if defined(_WIN32) && defined(XL_LEVELDB_SST_BUILD)
#define XL_LEVELDB_SST_API __declspec(dllexport)
#elif !defined(_WIN32)
#define XL_LEVELDB_SST_API __attribute__((visibility("default")))
#else
#define XL_LEVELDB_SST_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

XL_LEVELDB_SST_API void *xl_leveldb_cpp_open(const char *path, leveldb_options_t *options, void *target);
struct XlLevelCppDatabase;
XL_LEVELDB_SST_API void *xl_leveldb_cpp_open_with(const char *path, leveldb_options_t *options,
                                                  void *target, const struct XlLevelCppDatabase *provider);
XL_LEVELDB_SST_API const struct XlLevelCppDatabase *xl_leveldb_write_guard(void);
XL_LEVELDB_SST_API void *xl_leveldb_cpp_repair(const char *path, leveldb_options_t *options);
XL_LEVELDB_SST_API void *xl_leveldb_cpp_destroy(const char *path, leveldb_options_t *options);
XL_LEVELDB_SST_API void xl_leveldb_cpp_get(void *handle, void *settings,
                        const char *key, size_t size, void **data, size_t *length, void **error);
XL_LEVELDB_SST_API void *xl_leveldb_cpp_put(void *handle, void *settings,
                         const char *key, size_t key_size, const char *value, size_t value_size);
XL_LEVELDB_SST_API void *xl_leveldb_cpp_remove(void *handle, void *settings,
                            const char *key, size_t size);
XL_LEVELDB_SST_API void xl_leveldb_cpp_get_view(void *handle, void *settings,
    const char *key, size_t size, size_t start, size_t count, void **data, size_t *length, void **error);
XL_LEVELDB_SST_API void *xl_leveldb_cpp_put_views(void *handle, void *settings,
    const char *key, size_t size, size_t start, size_t count,
    const char *value, size_t length, size_t offset, size_t n);
XL_LEVELDB_SST_API void *xl_leveldb_cpp_remove_view(void *handle, void *settings,
    const char *key, size_t size, size_t start, size_t count);
XL_LEVELDB_SST_API void *xl_leveldb_cpp_write(void *handle, void *settings, leveldb_writebatch_t *batch);

XL_LEVELDB_SST_API void xl_leveldb_slice_data(const char *data, size_t size, size_t start, size_t count,
                                             xbytesview *out);
XL_LEVELDB_SST_API int xl_leveldb_slice_at(const char *data, size_t size, size_t start, size_t count, size_t index);
XL_LEVELDB_SST_API int xl_leveldb_slice_test(const char *data, size_t size, size_t start, size_t count,
                                           const char *other, size_t length, size_t offset, size_t n, int op);

typedef struct XlLevelTableOptions {
    size_t block_size;
    size_t cache_bytes;
    int restart_interval;
    int compression;
    int paranoid_checks;
    int bloom_bits;
} XlLevelTableOptions;

typedef struct XlLevelCleanupOwner {
    xrtownershipref reference;
    bool (*Hold)(const void *);
    bool (*Drop)(const void *);
} XlLevelCleanupOwner;

typedef void (*XlLevelIteratorCleanup)(void *first, void *second, void *context);
typedef void (*XlLevelBackgroundWork)(void *argument, void *context);

typedef struct XlLevelKey {
    const char *data;
    size_t size;
} XlLevelKey;

typedef struct XlLevelSettings {
    size_t write_buffer_size;
    size_t block_size;
    size_t max_file_size;
    int max_open_files;
    int block_restart_interval;
    int compression;
    int create_if_missing;
    int error_if_exists;
    int paranoid_checks;
    int reuse_logs;
} XlLevelSettings;

XL_LEVELDB_SST_API XlLevelSettings xl_leveldb_settings(const leveldb_options_t *options);
XL_LEVELDB_SST_API void xl_leveldb_reuse_logs(leveldb_options_t *options, int enabled);
XL_LEVELDB_SST_API void xl_leveldb_install_cpp_comparator(leveldb_options_t *options, void *implementation);
XL_LEVELDB_SST_API void xl_leveldb_install_cpp_filter(leveldb_options_t *options, void *implementation);
XL_LEVELDB_SST_API void xl_leveldb_restore_bytewise(leveldb_options_t *options);
XL_LEVELDB_SST_API const char *xl_leveldb_comparator_name(void *raw);
XL_LEVELDB_SST_API int xl_leveldb_compare(void *raw, const char *a, size_t alen, const char *b, size_t blen);
XL_LEVELDB_SST_API void xl_leveldb_shorten(void *raw, const char *key, size_t size, const char *limit,
                                          size_t length, int separator, void **data, size_t *result_size, void **error);
XL_LEVELDB_SST_API const char *xl_leveldb_filter_name(void *raw);
XL_LEVELDB_SST_API int xl_leveldb_filter_match(void *raw, const char *key, size_t size, const char *filter, size_t length);
XL_LEVELDB_SST_API void xl_leveldb_filter_build(void *raw, const XlLevelKey *keys, int count,
                                               const char *prefix, size_t prefix_length,
                                               void **data, size_t *size, void **error);

typedef void (*XlLevelCacheDelete)(const char *key, size_t key_size,
                                   const char *value, size_t value_size, void *context);
XL_LEVELDB_SST_API void *xl_leveldb_lru_create(size_t capacity);
XL_LEVELDB_SST_API void xl_leveldb_lru_close(void *cache);
XL_LEVELDB_SST_API void *xl_leveldb_lru_pin(void);
XL_LEVELDB_SST_API void xl_leveldb_lru_release(void *pin);
XL_LEVELDB_SST_API void *xl_leveldb_lru_insert(void *cache, void *pin, const char *key, size_t key_size,
                                              const char *value, size_t value_size, size_t charge,
                                              XlLevelCacheDelete callback, void *context,
                                              const XlLevelCleanupOwner *owner);
XL_LEVELDB_SST_API int xl_leveldb_lru_lookup(void *cache, void *pin, const char *key, size_t size);
XL_LEVELDB_SST_API void xl_leveldb_lru_value(void *pin, void **data, size_t *length);
XL_LEVELDB_SST_API void xl_leveldb_lru_erase(void *cache, const char *key, size_t size);
XL_LEVELDB_SST_API void *xl_leveldb_lru_insert_views(void *cache, void *pin,
    const char *key, size_t size, size_t start, size_t count,
    const char *value, size_t length, size_t offset, size_t n, size_t charge,
    XlLevelCacheDelete callback, void *context, const XlLevelCleanupOwner *owner);
XL_LEVELDB_SST_API int xl_leveldb_lru_lookup_view(void *cache, void *pin,
    const char *key, size_t size, size_t start, size_t count);
XL_LEVELDB_SST_API int xl_leveldb_lru_erase_view(void *cache,
    const char *key, size_t size, size_t start, size_t count);
XL_LEVELDB_SST_API void xl_leveldb_lru_prune(void *cache);
XL_LEVELDB_SST_API uint64_t xl_leveldb_lru_new_id(void *cache);
XL_LEVELDB_SST_API size_t xl_leveldb_lru_charge(void *cache);

XL_LEVELDB_SST_API int xl_leveldb_status_code(void *status);
XL_LEVELDB_SST_API const char *xl_leveldb_status_text(void *status);
XL_LEVELDB_SST_API void xl_leveldb_status_bytes(void *status, void **data, size_t *size);
XL_LEVELDB_SST_API void xl_leveldb_status_dispose(void *status);
XL_LEVELDB_SST_API void *xl_leveldb_status_make(int code, const char *first, size_t first_size,
                                                const char *second, size_t second_size);
XL_LEVELDB_SST_API void xl_leveldb_sst_free(void *data);
XL_LEVELDB_SST_API void *xl_leveldb_batch_put_views(leveldb_writebatch_t *batch,
    const char *key, size_t size, size_t start, size_t count,
    const char *value, size_t length, size_t offset, size_t n);
XL_LEVELDB_SST_API void *xl_leveldb_batch_delete_view(leveldb_writebatch_t *batch,
    const char *key, size_t size, size_t start, size_t count);
XL_LEVELDB_SST_API void xl_leveldb_batch_copy(const leveldb_writebatch_t *source,
                                               leveldb_writebatch_t **result, void **status);

typedef int (*XlLevelStatusVisitor)(void *context, const char *key, size_t key_size,
                                     const char *value, size_t value_size, int is_put);
XL_LEVELDB_SST_API size_t xl_leveldb_batch_size(const leveldb_writebatch_t *batch);
XL_LEVELDB_SST_API void *xl_leveldb_batch_assign(leveldb_writebatch_t *destination,
                                                  const leveldb_writebatch_t *source);
XL_LEVELDB_SST_API void xl_leveldb_batch_iterate(const leveldb_writebatch_t *batch,
                                                   XlLevelStatusVisitor visitor, void *context, void **error, int *callback_result);
XL_LEVELDB_SST_API void *xl_leveldb_iterator_status(const leveldb_iterator_t *iterator);

struct XlLevelCppCache;
typedef struct XlLevelBlockCacheActivity {
    uint64_t hits, misses, insertions, releases, erases, prunes, ids;
    size_t charge;
} XlLevelBlockCacheActivity;

XL_LEVELDB_SST_API void *xl_leveldb_block_cache_install(void *view, const struct XlLevelCppCache *provider);
XL_LEVELDB_SST_API void *xl_leveldb_block_cache_observe(void *view);
XL_LEVELDB_SST_API int xl_leveldb_block_cache_activity(void *view, XlLevelBlockCacheActivity *result);
XL_LEVELDB_SST_API void *xl_leveldb_block_cache_prune(void *view);

typedef struct XlLevelEnvActivity {
    uint64_t sequentialFiles;
    uint64_t randomAccessFiles;
    uint64_t writableFiles;
    uint64_t appendableFiles;
    uint64_t existenceChecks;
    uint64_t listings;
    uint64_t removedFiles;
    uint64_t createdDirectories;
    uint64_t removedDirectories;
    uint64_t sizeQueries;
    uint64_t renames;
    uint64_t locks;
    uint64_t unlocks;
    uint64_t scheduled;
    uint64_t threads;
    uint64_t testDirectories;
    uint64_t loggers;
    uint64_t clockReads;
    uint64_t sleeps;
} XlLevelEnvActivity;

struct XlLevelCppEnvironment;
XL_LEVELDB_SST_API void *xl_leveldb_env_install(void *wrapper, const struct XlLevelCppEnvironment *provider);
XL_LEVELDB_SST_API const struct XlLevelCppEnvironment *xl_leveldb_env_read_only(void);
XL_LEVELDB_SST_API const struct XlLevelCppEnvironment *xl_leveldb_env_buffered_reads(void);
XL_LEVELDB_SST_API void *xl_leveldb_env_observe(void *wrapper);
XL_LEVELDB_SST_API int xl_leveldb_env_activity(void *wrapper, XlLevelEnvActivity *result);
XL_LEVELDB_SST_API void *xl_leveldb_env_memory(void *environment);
XL_LEVELDB_SST_API int xl_leveldb_env_exists_in(void *environment, const char *path);
XL_LEVELDB_SST_API void *xl_leveldb_env_create_dir_in(void *environment, const char *path);
XL_LEVELDB_SST_API void *xl_leveldb_env_remove_dir_in(void *environment, const char *path);
XL_LEVELDB_SST_API void *xl_leveldb_env_remove_file_in(void *environment, const char *path);
XL_LEVELDB_SST_API void *xl_leveldb_env_rename_with_base(void *environment, void *wrapper,
    const char *source, const char *target);
XL_LEVELDB_SST_API void *xl_leveldb_env_rename_in(void *environment, const char *source, const char *target);
XL_LEVELDB_SST_API void xl_leveldb_env_children_in(void *environment, const char *path, void **result, size_t *count, void **error);
XL_LEVELDB_SST_API void *xl_leveldb_env_write_file_in(void *environment, const char *path, const char *data, size_t size);
XL_LEVELDB_SST_API void xl_leveldb_env_read_file_in(void *environment, const char *path, void **data, size_t *size, void **error);
XL_LEVELDB_SST_API void xl_leveldb_env_lock_in(void *environment, const char *path, void **result, void **error);
typedef struct XlLevelLogActivity {
    uint64_t received;
    uint64_t evicted;
    uint64_t truncated;
    uint64_t rejected;
    size_t pending;
} XlLevelLogActivity;

XL_LEVELDB_SST_API void xl_leveldb_memory_logger(size_t records, size_t limit, void **provider, void **error);
XL_LEVELDB_SST_API void xl_leveldb_log_activity(void *logger, XlLevelLogActivity *result, void **error);
XL_LEVELDB_SST_API void xl_leveldb_log_take(void *logger, void **data, size_t *length, uint64_t *sequence,
                                           int *truncated, void **error);

XL_LEVELDB_SST_API void xl_leveldb_env_file_logger(void *environment, void *lease, const char *path, void **provider, void **error);
XL_LEVELDB_SST_API void *xl_leveldb_logger_write(void *logger, const char *message);
XL_LEVELDB_SST_API void xl_leveldb_env_logger_in(void *environment, const char *path, void **result, void **error);
XL_LEVELDB_SST_API void xl_leveldb_env_test_directory_in(void *environment, void **data, size_t *size, void **error);
XL_LEVELDB_SST_API void xl_leveldb_sst_sequential_in(void *environment, const char *path, void **result, void **error);
XL_LEVELDB_SST_API void xl_leveldb_sst_random_owned(void *lease, const char *path, void **result, void **error);
XL_LEVELDB_SST_API void xl_leveldb_sst_random_in(void *environment, const char *path, void **result, void **error);
XL_LEVELDB_SST_API void xl_leveldb_sst_writable_owned(void *lease, const char *path, int append, void **result, void **error);
XL_LEVELDB_SST_API void xl_leveldb_sst_writable_in(void *environment, const char *path, int append, void **result, void **error);
XL_LEVELDB_SST_API void xl_leveldb_sst_file_size_in(void *environment, const char *path, uint64_t *size, void **error);
XL_LEVELDB_SST_API void *xl_leveldb_sst_dump_in(void *environment, const char *path, void *handle);

XL_LEVELDB_SST_API int xl_leveldb_env_exists(const char *path);
XL_LEVELDB_SST_API void *xl_leveldb_env_create_dir(const char *path);
XL_LEVELDB_SST_API void *xl_leveldb_env_remove_dir(const char *path);
XL_LEVELDB_SST_API void *xl_leveldb_env_remove_file(const char *path);
XL_LEVELDB_SST_API void *xl_leveldb_env_rename(const char *source, const char *target);
XL_LEVELDB_SST_API void xl_leveldb_env_children(const char *path, void **children,
                                                 size_t *count, void **status);
XL_LEVELDB_SST_API void xl_leveldb_env_child(void *children, size_t index, void **data, size_t *size);
XL_LEVELDB_SST_API void xl_leveldb_env_children_drop(void *children);
XL_LEVELDB_SST_API void *xl_leveldb_env_write_file(const char *path, const char *data, size_t size);
XL_LEVELDB_SST_API void xl_leveldb_env_read_file(const char *path, void **data, size_t *size, void **status);
XL_LEVELDB_SST_API void xl_leveldb_env_lock(const char *path, void **lock, void **status);
XL_LEVELDB_SST_API void *xl_leveldb_env_unlock(void *lock);
XL_LEVELDB_SST_API void xl_leveldb_env_lock_drop(void *lock);
XL_LEVELDB_SST_API void xl_leveldb_env_logger(const char *path, void **logger, void **status);
XL_LEVELDB_SST_API void *xl_leveldb_env_log_line(void *logger, const char *message);
XL_LEVELDB_SST_API void xl_leveldb_env_logger_drop(void *logger);
XL_LEVELDB_SST_API uint64_t xl_leveldb_env_now_in(void *environment);
XL_LEVELDB_SST_API void xl_leveldb_env_sleep_in(void *environment, int microseconds);
XL_LEVELDB_SST_API void *xl_leveldb_env_submit_tracked(void *lease, int dedicated, void *argument,
    XlLevelBackgroundWork function, void *context, const XlLevelCleanupOwner *owner);
XL_LEVELDB_SST_API int xl_leveldb_work_wait(void *handle, int timeout_ms);
XL_LEVELDB_SST_API void xl_leveldb_work_close(void *handle);
XL_LEVELDB_SST_API int xl_leveldb_env_schedule_owned(void *lease, void *argument,
    XlLevelBackgroundWork function, void *context, const XlLevelCleanupOwner *owner);
XL_LEVELDB_SST_API int xl_leveldb_env_schedule_in(void *environment, void *argument,
    XlLevelBackgroundWork function, void *context, const XlLevelCleanupOwner *owner);
XL_LEVELDB_SST_API int xl_leveldb_env_start_thread_owned(void *lease, void *argument,
    XlLevelBackgroundWork function, void *context, const XlLevelCleanupOwner *owner);
XL_LEVELDB_SST_API int xl_leveldb_env_start_thread_in(void *environment, void *argument,
    XlLevelBackgroundWork function, void *context, const XlLevelCleanupOwner *owner);
XL_LEVELDB_SST_API uint64_t xl_leveldb_env_now(void);
XL_LEVELDB_SST_API void xl_leveldb_env_sleep(int microseconds);
XL_LEVELDB_SST_API void xl_leveldb_env_test_directory(void **data, size_t *size, void **status);
XL_LEVELDB_SST_API int xl_leveldb_env_schedule(void *argument, XlLevelBackgroundWork function,
                                               void *context, const XlLevelCleanupOwner *owner);
XL_LEVELDB_SST_API int xl_leveldb_env_start_thread(void *argument, XlLevelBackgroundWork function,
                                                   void *context, const XlLevelCleanupOwner *owner);

XL_LEVELDB_SST_API void xl_leveldb_sst_sequential(const char *path, void **file, void **status);
XL_LEVELDB_SST_API void xl_leveldb_sst_random(const char *path, void **file, void **status);
XL_LEVELDB_SST_API void xl_leveldb_sst_writable(const char *path, int append, void **file, void **status);
XL_LEVELDB_SST_API void xl_leveldb_sst_sequential_drop(void *file);
XL_LEVELDB_SST_API void xl_leveldb_sst_random_drop(void *file);
XL_LEVELDB_SST_API void xl_leveldb_sst_writable_drop(void *file);
XL_LEVELDB_SST_API void xl_leveldb_sst_sequential_read(void *file, size_t wanted,
                                                       void **data, size_t *length, void **status);
XL_LEVELDB_SST_API void xl_leveldb_sst_random_read(void *file, uint64_t offset, size_t wanted,
                                                   void **data, size_t *length, void **status);
XL_LEVELDB_SST_API void xl_leveldb_sst_sequential_read_into(void *file, char *buffer, size_t size,
                                                            int64_t start, int64_t count, size_t *length, void **status);
XL_LEVELDB_SST_API void xl_leveldb_sst_random_read_into(void *file, uint64_t offset, char *buffer, size_t size,
                                                        int64_t start, int64_t count, size_t *length, void **status);
// With keep_partial, a nonempty result can accompany a non-OK status.
// Release both outputs independently. Empty failures return null data.
XL_LEVELDB_SST_API void xl_leveldb_sst_sequential_read_ex(void *handle, size_t wanted, int keep_partial,
                                                          void **data, size_t *length, void **error);
XL_LEVELDB_SST_API void xl_leveldb_sst_random_read_ex(void *handle, uint64_t offset, size_t wanted, int keep_partial,
                                                      void **data, size_t *length, void **error);
XL_LEVELDB_SST_API void xl_leveldb_sst_sequential_read_into_ex(void *handle, char *buffer, size_t size,
                                                               int64_t start, int64_t count, int keep_partial,
                                                               size_t *length, void **error);
XL_LEVELDB_SST_API void xl_leveldb_sst_random_read_into_ex(void *handle, uint64_t offset, char *buffer, size_t size,
                                                           int64_t start, int64_t count, int keep_partial,
                                                           size_t *length, void **error);
XL_LEVELDB_SST_API void *xl_leveldb_sst_sequential_skip(void *file, uint64_t wanted);
XL_LEVELDB_SST_API void *xl_leveldb_sst_writable_append(void *file, const char *data, size_t length);
XL_LEVELDB_SST_API void *xl_leveldb_sst_writable_append_range(void *file, const char *data, size_t length,
                                                          int64_t start, int64_t count);
XL_LEVELDB_SST_API void *xl_leveldb_sst_writable_flush(void *file);
XL_LEVELDB_SST_API void *xl_leveldb_sst_writable_sync(void *file);
XL_LEVELDB_SST_API void *xl_leveldb_sst_writable_close(void *file);
XL_LEVELDB_SST_API void xl_leveldb_sst_file_size(const char *path, uint64_t *size, void **status);
XL_LEVELDB_SST_API void *xl_leveldb_sst_dump(const char *path, void *file);

XL_LEVELDB_SST_API XlLevelTableOptions xl_leveldb_sst_options(void);
XL_LEVELDB_SST_API void xl_leveldb_sst_builder(void *file, XlLevelTableOptions options,
                                               void **builder, void **status);
XL_LEVELDB_SST_API void xl_leveldb_sst_builder_with(void *file, XlLevelTableOptions options, void *owner,
                                                    void **builder, void **status);
XL_LEVELDB_SST_API void xl_leveldb_sst_builder_drop(void *builder);
XL_LEVELDB_SST_API void *xl_leveldb_sst_builder_add_views(void *builder,
    const char *key, size_t size, size_t start, size_t count,
    const char *value, size_t length, size_t offset, size_t n);
XL_LEVELDB_SST_API void *xl_leveldb_sst_builder_add(void *builder, const char *key, size_t key_size,
                                                    const char *value, size_t value_size);
XL_LEVELDB_SST_API void *xl_leveldb_sst_builder_options(void *builder, XlLevelTableOptions options);
XL_LEVELDB_SST_API void *xl_leveldb_sst_builder_flush(void *builder);
XL_LEVELDB_SST_API void *xl_leveldb_sst_builder_finish(void *builder);
XL_LEVELDB_SST_API void xl_leveldb_sst_builder_abandon(void *builder);
XL_LEVELDB_SST_API void *xl_leveldb_sst_builder_status(void *builder);
XL_LEVELDB_SST_API uint64_t xl_leveldb_sst_builder_entries(void *builder);
XL_LEVELDB_SST_API uint64_t xl_leveldb_sst_builder_size(void *builder);

XL_LEVELDB_SST_API void xl_leveldb_sst_table(void *file, uint64_t size, XlLevelTableOptions options,
                                             void **table, void **status);
XL_LEVELDB_SST_API void xl_leveldb_sst_table_with(void *file, uint64_t size, XlLevelTableOptions options,
                                                  void *owner, void **table, void **status);
XL_LEVELDB_SST_API void xl_leveldb_sst_table_drop(void *table);
XL_LEVELDB_SST_API void xl_leveldb_sst_table_offset_view(void *table,
    const char *key, size_t size, size_t start, size_t count, uint64_t *offset, void **error);
XL_LEVELDB_SST_API void xl_leveldb_sst_table_offset(void *table, const char *key, size_t size,
                                                    uint64_t *offset, void **status);
XL_LEVELDB_SST_API void xl_leveldb_sst_iterator(void *table, int verify, int fill_cache,
                                                void **iterator, void **status);
XL_LEVELDB_SST_API void xl_leveldb_iterator_new_empty(void **iterator, void **status);
XL_LEVELDB_SST_API void xl_leveldb_iterator_new_error(int code, const char *first, size_t first_size,
                                                      const char *second, size_t second_size,
                                                      void **iterator, void **status);
struct XlLevelCppIterator;
XL_LEVELDB_SST_API void *xl_leveldb_iterator_wrap(leveldb_iterator_t *iterator,
                                                  const struct XlLevelCppIterator *provider);
XL_LEVELDB_SST_API void *xl_leveldb_sst_iterator_wrap(void *iterator, const struct XlLevelCppIterator *provider);
XL_LEVELDB_SST_API void *xl_leveldb_iterator_prefix(leveldb_iterator_t *iterator, const char *prefix, size_t size);
XL_LEVELDB_SST_API void *xl_leveldb_sst_iterator_prefix(void *iterator, const char *prefix, size_t size);
XL_LEVELDB_SST_API int xl_leveldb_iterator_register_cleanup(void *iterator, void *first, void *second,
                                                            XlLevelIteratorCleanup callback, void *context,
                                                            const XlLevelCleanupOwner *owner);
XL_LEVELDB_SST_API void xl_leveldb_sst_iterator_drop(void *iterator);
XL_LEVELDB_SST_API int xl_leveldb_sst_iterator_valid(void *iterator);
XL_LEVELDB_SST_API void *xl_leveldb_sst_iterator_first(void *iterator);
XL_LEVELDB_SST_API void *xl_leveldb_sst_iterator_last(void *iterator);
XL_LEVELDB_SST_API void *xl_leveldb_sst_iterator_seek_view(void *iterator,
    const char *key, size_t size, size_t start, size_t count);
XL_LEVELDB_SST_API void *xl_leveldb_sst_iterator_seek(void *iterator, const char *key, size_t size);
XL_LEVELDB_SST_API void *xl_leveldb_sst_iterator_next(void *iterator);
XL_LEVELDB_SST_API void *xl_leveldb_sst_iterator_prev(void *iterator);
XL_LEVELDB_SST_API void xl_leveldb_sst_iterator_key(void *iterator, void **data, size_t *size);
XL_LEVELDB_SST_API void xl_leveldb_sst_iterator_value(void *iterator, void **data, size_t *size);
XL_LEVELDB_SST_API void *xl_leveldb_sst_iterator_status(void *iterator);

#ifdef __cplusplus
}
#endif
#undef XL_LEVELDB_SST_API
#endif
