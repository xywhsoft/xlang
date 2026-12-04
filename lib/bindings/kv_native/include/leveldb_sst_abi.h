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

XL_LEVELDB_SST_API int xl_leveldb_status_code(void *status);
XL_LEVELDB_SST_API const char *xl_leveldb_status_text(void *status);
XL_LEVELDB_SST_API void xl_leveldb_status_bytes(void *status, void **data, size_t *size);
XL_LEVELDB_SST_API void xl_leveldb_status_dispose(void *status);
XL_LEVELDB_SST_API void *xl_leveldb_status_make(int code, const char *first, size_t first_size,
                                                const char *second, size_t second_size);
XL_LEVELDB_SST_API void xl_leveldb_sst_free(void *data);
XL_LEVELDB_SST_API void xl_leveldb_batch_copy(const leveldb_writebatch_t *source,
                                               leveldb_writebatch_t **result, void **status);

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
XL_LEVELDB_SST_API void *xl_leveldb_sst_sequential_skip(void *file, uint64_t wanted);
XL_LEVELDB_SST_API void *xl_leveldb_sst_writable_append(void *file, const char *data, size_t length);
XL_LEVELDB_SST_API void *xl_leveldb_sst_writable_flush(void *file);
XL_LEVELDB_SST_API void *xl_leveldb_sst_writable_sync(void *file);
XL_LEVELDB_SST_API void *xl_leveldb_sst_writable_close(void *file);
XL_LEVELDB_SST_API void xl_leveldb_sst_file_size(const char *path, uint64_t *size, void **status);
XL_LEVELDB_SST_API void *xl_leveldb_sst_dump(const char *path, void *file);

XL_LEVELDB_SST_API XlLevelTableOptions xl_leveldb_sst_options(void);
XL_LEVELDB_SST_API void xl_leveldb_sst_builder(void *file, XlLevelTableOptions options,
                                               void **builder, void **status);
XL_LEVELDB_SST_API void xl_leveldb_sst_builder_drop(void *builder);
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
XL_LEVELDB_SST_API void xl_leveldb_sst_table_drop(void *table);
XL_LEVELDB_SST_API void xl_leveldb_sst_table_offset(void *table, const char *key, size_t size,
                                                    uint64_t *offset, void **status);
XL_LEVELDB_SST_API void xl_leveldb_sst_iterator(void *table, int verify, int fill_cache,
                                                void **iterator, void **status);
XL_LEVELDB_SST_API void xl_leveldb_iterator_new_empty(void **iterator, void **status);
XL_LEVELDB_SST_API void xl_leveldb_iterator_new_error(int code, const char *first, size_t first_size,
                                                      const char *second, size_t second_size,
                                                      void **iterator, void **status);
XL_LEVELDB_SST_API int xl_leveldb_iterator_register_cleanup(void *iterator, void *first, void *second,
                                                            XlLevelIteratorCleanup callback, void *context,
                                                            const XlLevelCleanupOwner *owner);
XL_LEVELDB_SST_API void xl_leveldb_sst_iterator_drop(void *iterator);
XL_LEVELDB_SST_API int xl_leveldb_sst_iterator_valid(void *iterator);
XL_LEVELDB_SST_API void *xl_leveldb_sst_iterator_first(void *iterator);
XL_LEVELDB_SST_API void *xl_leveldb_sst_iterator_last(void *iterator);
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
