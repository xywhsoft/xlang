#ifndef XLANG_LEVELDB_ADMIN_ABI_H
#define XLANG_LEVELDB_ADMIN_ABI_H

#include <leveldb/c.h>

#ifdef XL_KV_API
#define XL_LEVELDB_API XL_KV_API
#else
#define XL_LEVELDB_API
#endif

/* Only the adapter that allocated the C handle may delete that wrapper. */
typedef struct XlLevelOpenTarget {
    leveldb_t **destination;
    void (*release)(leveldb_t *);
} XlLevelOpenTarget;

XL_LEVELDB_API void xl_leveldb_prepare_open(void *options, int sync, void **owner, void **target);

typedef struct XlLevelRange {
    const char *start;
    size_t start_size;
    const char *limit;
    size_t limit_size;
} XlLevelRange;

typedef int (*XlLevelBatchVisitor)(void *context, const char *key, size_t key_size,
                                   const char *value, size_t value_size, int is_put);

XL_LEVELDB_API int xl_leveldb_visit_batch(const leveldb_writebatch_t *batch,
                                          XlLevelBatchVisitor visitor, void *context);
XL_LEVELDB_API void *xl_leveldb_open_configured(const char *path, const leveldb_options_t *options, int sync);
XL_LEVELDB_API void xl_leveldb_read_handles(void *handle, void *options, void **database, void **settings);
XL_LEVELDB_API void xl_leveldb_snapshot_handles(void *handle, void **database, void **settings);
XL_LEVELDB_API void xl_leveldb_write_handles(void *handle, leveldb_writeoptions_t *options,
                                              void **database, void **settings);
XL_LEVELDB_API void *xl_leveldb_get_with(void *database, void *options,
                                        const char *key, size_t key_size);
XL_LEVELDB_API leveldb_iterator_t *xl_leveldb_iterator_with(void *database, void *options);
XL_LEVELDB_API void *xl_leveldb_read_options_create(int verify_checksums, int fill_cache);
XL_LEVELDB_API void xl_leveldb_read_options_destroy(void *options);
XL_LEVELDB_API void xl_leveldb_read_options_verify(void *options, int verify_checksums);
XL_LEVELDB_API void xl_leveldb_read_options_cache(void *options, int fill_cache);
XL_LEVELDB_API void xl_leveldb_read_options_snapshot(void *options, void *snapshot);
XL_LEVELDB_API int xl_leveldb_read_options_match(void *options, void *database);
XL_LEVELDB_API void *xl_leveldb_put_with(void *database, const leveldb_writeoptions_t *options,
                                        const char *key, size_t key_size, const char *value, size_t value_size);
XL_LEVELDB_API void *xl_leveldb_remove_with(void *database, const leveldb_writeoptions_t *options,
                                           const char *key, size_t key_size);
XL_LEVELDB_API void *xl_leveldb_write_with(void *database, const leveldb_writeoptions_t *options,
                                          leveldb_writebatch_t *batch);
XL_LEVELDB_API void *xl_leveldb_property(void *database, const char *name);
XL_LEVELDB_API void xl_leveldb_compact(void *database, const char *start, size_t start_size,
                                     const char *limit, size_t limit_size, int has_start, int has_limit);
XL_LEVELDB_API void *xl_leveldb_approximate(void *database, const XlLevelRange *ranges, int count);
XL_LEVELDB_API uint64_t xl_leveldb_range_size(void *sizes, size_t index);
XL_LEVELDB_API void *xl_leveldb_repair(const char *path, const leveldb_options_t *options);
XL_LEVELDB_API void *xl_leveldb_destroy_database(const char *path, const leveldb_options_t *options);
XL_LEVELDB_API const char *xl_leveldb_status_message(void *status);
XL_LEVELDB_API void xl_leveldb_dispose_status(void *status);

#undef XL_LEVELDB_API
#endif
