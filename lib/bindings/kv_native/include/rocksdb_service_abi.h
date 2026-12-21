#ifndef XLANG_ROCKSDB_SERVICE_ABI_H
#define XLANG_ROCKSDB_SERVICE_ABI_H
#include "rocksdb_columns_abi.h"
#include <rocksdb/c.h>

#ifdef __cplusplus
extern "C" {
#endif

XL_ROCKS_API void *xl_rocksdb_worker_default(void);
XL_ROCKS_API void *xl_rocksdb_worker_config(void *opaque);
XL_ROCKS_API size_t xl_rocksdb_collector_count(rocksdb_options_t *options);
XL_ROCKS_API void *xl_rocksdb_collector_at(rocksdb_options_t *options, size_t index);
XL_ROCKS_API void xl_rocksdb_collector_destroy(void *collector);
XL_ROCKS_API const char *xl_rocksdb_collector_name(void *collector);
XL_ROCKS_API int xl_rocksdb_options_add_collector(rocksdb_options_t *options, void *collector);
XL_ROCKS_API int xl_rocksdb_worker_add_collector(void *worker, void *collector);
XL_ROCKS_API int xl_rocksdb_worker_crc(void *opaque);
XL_ROCKS_API int xl_rocksdb_worker_partition(void *opaque, size_t size);
XL_ROCKS_API int xl_rocksdb_length_first(rocksdb_options_t *options, int timestamps);
XL_ROCKS_API int xl_rocksdb_worker_length_first(void *opaque, int timestamps);
XL_ROCKS_API int xl_rocksdb_worker_prefix(void *opaque, size_t size);
XL_ROCKS_API void *xl_rocksdb_worker_new(rocksdb_options_t *options);
XL_ROCKS_API void xl_rocksdb_worker_close(void *opaque);
XL_ROCKS_API int xl_rocksdb_worker_environment(void *opaque, rocksdb_env_t *env);
XL_ROCKS_API int xl_rocksdb_worker_log(void *opaque, rocksdb_options_t *options);
XL_ROCKS_API int xl_rocksdb_worker_statistics(void *opaque, rocksdb_options_t *options);
XL_ROCKS_API int xl_rocksdb_worker_option(void *opaque, const char *key, const char *value);
XL_ROCKS_API int xl_rocksdb_worker_run(void *opaque, const char *db, const char *directory, const char *data, size_t size);
XL_ROCKS_API void xl_rocksdb_worker_result(void *opaque, int success_flag, xbytesview *value);
XL_ROCKS_API int xl_rocksdb_worker_block(void *opaque, rocksdb_block_based_table_options_t *table);
XL_ROCKS_API int xl_rocksdb_worker_cuckoo(void *opaque, rocksdb_cuckoo_table_options_t *table);

XL_ROCKS_API void *xl_rocksdb_service_new(size_t capacity, size_t max_bytes, int wait_ms);
XL_ROCKS_API void xl_rocksdb_service_close(void *service);
XL_ROCKS_API int xl_rocksdb_service_attach(void *service, rocksdb_options_t *options);
XL_ROCKS_API void xl_rocksdb_service_stats(void *service, size_t *queued, uint64_t *dropped,
                                         uint64_t *timeouts, uint64_t *installed, uint64_t *failed);
XL_ROCKS_API void *xl_rocksdb_service_take(void *service);
XL_ROCKS_API void xl_rocksdb_task_close(void *task);
XL_ROCKS_API void xl_rocksdb_task_strings(void *task, xbytesview *db, xbytesview *identity,
                                        xbytesview *session, xbytesview *family, xbytesview *input);
XL_ROCKS_API void xl_rocksdb_task_info(void *task, uint64_t *id, unsigned *cf, int *priority, int *reason,
                                     int *base, int *output, int *flags);
XL_ROCKS_API int xl_rocksdb_task_compact(void *task, rocksdb_options_t *options, const char *directory,
                                       int resume);
XL_ROCKS_API void xl_rocksdb_task_error(void *task, xbytesview *message);
XL_ROCKS_API int xl_rocksdb_task_reply(void *task, int decision, const char *data, size_t size);

#ifdef __cplusplus
}
#endif
#endif
