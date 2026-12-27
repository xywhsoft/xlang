#ifndef XLANG_ROCKSDB_FILTER_ABI_H
#define XLANG_ROCKSDB_FILTER_ABI_H
#include "rocksdb_columns_abi.h"
#include <rocksdb/c.h>

#ifdef __cplusplus
extern "C" {
#endif

XL_ROCKS_API void *xl_rocksdb_filter_new(int manual, int full);
XL_ROCKS_API void xl_rocksdb_filter_close(void *handle);
XL_ROCKS_API int xl_rocksdb_filter_rule(void *handle, int action, int exact,
                                       const void *key, size_t key_size,
                                       int conditional, const void *value, size_t value_size,
                                       const void *replacement, size_t replacement_size);
/* -1 accepts every callback level. Nonnegative levels require equality. */
XL_ROCKS_API int xl_rocksdb_filter_rule_level(void *handle, int action, int exact,
                                             const void *key, size_t key_size,
                                             int conditional, const void *value, size_t value_size,
                                             const void *replacement, size_t replacement_size, int level);
/* Preparation freezes a nonempty policy. Both install operations consume
 * the prepared factory even on failure. Close only an unused factory. */
XL_ROCKS_API int xl_rocksdb_factory_prepare(void *handle, void **output);
XL_ROCKS_API void xl_rocksdb_factory_close(void *factory);
XL_ROCKS_API int xl_rocksdb_factory_options(void *factory, rocksdb_options_t *options);
XL_ROCKS_API int xl_rocksdb_factory_worker(void *factory, void *config);
/* share creates a raw filter. take consumes it even if allocating the owner fails. */
XL_ROCKS_API int xl_rocksdb_filter_share(void *handle, void **output);
XL_ROCKS_API void *xl_rocksdb_shared_take(void *filter);
XL_ROCKS_API void *xl_rocksdb_shared_retain(void *owner);
XL_ROCKS_API void xl_rocksdb_shared_release(void *owner);
XL_ROCKS_API void *xl_rocksdb_shared_native(void *owner);
XL_ROCKS_API int xl_rocksdb_shared_options(void *filter, rocksdb_options_t *options);
XL_ROCKS_API int xl_rocksdb_shared_worker(void *filter, void *config);
XL_ROCKS_API int xl_rocksdb_shared_pin(void *database, void *owner, int columns);
XL_ROCKS_API int xl_rocksdb_filter_worker(void *handle, void *config);
XL_ROCKS_API int xl_rocksdb_filter_attach(void *handle, rocksdb_options_t *options);
XL_ROCKS_API void xl_rocksdb_filter_stats(void *handle, uint64_t *created, uint64_t *skipped,
                                         uint64_t *failures, uint64_t *checked,
                                         uint64_t *removed, uint64_t *replaced);

#ifdef __cplusplus
}
#endif
#endif
