#ifndef XLANG_ROCKSDB_EVENTS_ABI_H
#define XLANG_ROCKSDB_EVENTS_ABI_H
#include "rocksdb_columns_abi.h"
#include <rocksdb/c.h>

#ifdef __cplusplus
extern "C" {
#endif

XL_ROCKS_API void *xl_rocksdb_listener_new(size_t capacity, size_t max_bytes);
XL_ROCKS_API void xl_rocksdb_listener_close(void *listener);
XL_ROCKS_API int xl_rocksdb_listener_attach_worker(void *listener, void *config);
XL_ROCKS_API int xl_rocksdb_listener_attach(void *listener, rocksdb_options_t *options);
XL_ROCKS_API void xl_rocksdb_listener_stats(void *listener, size_t *count, uint64_t *dropped);
XL_ROCKS_API int xl_rocksdb_listener_arm_reset(void *listener, unsigned reason, const char *error, size_t length);
XL_ROCKS_API int xl_rocksdb_listener_cancel_reset(void *listener);
XL_ROCKS_API int xl_rocksdb_listener_reset_stats(void *listener, uint64_t *total);
XL_ROCKS_API int xl_rocksdb_event_reset(void *event);
XL_ROCKS_API void *xl_rocksdb_listener_take(void *listener);
XL_ROCKS_API void xl_rocksdb_event_free(void *event);
XL_ROCKS_API void xl_rocksdb_event_info(void *event, int *kind, unsigned *reason,
                                      xbytesview *family, xbytesview *path, xbytesview *error);
XL_ROCKS_API void xl_rocksdb_event_flush(void *event, uint64_t *smallest, uint64_t *largest,
                                       int *slowdown, int *stop);
XL_ROCKS_API void xl_rocksdb_event_memory(void *event, uint64_t *first, uint64_t *earliest,
                                        uint64_t *entries, uint64_t *deletes);
XL_ROCKS_API void xl_rocksdb_event_stall(void *event, int *previous, int *current);
XL_ROCKS_API void xl_rocksdb_event_levels(void *event, int *base, int *output, uint64_t *thread);
XL_ROCKS_API void xl_rocksdb_event_stats(void *event, uint64_t *micros, uint64_t *corrupt,
                                       uint64_t *in_records, uint64_t *out_records,
                                       uint64_t *in_bytes, uint64_t *out_bytes,
                                       uint64_t *in_files, uint64_t *at_output);
XL_ROCKS_API size_t xl_rocksdb_event_files(void *event, int output);
XL_ROCKS_API void xl_rocksdb_event_file(void *event, int output, size_t index, xbytesview *name);

#ifdef __cplusplus
}
#endif
#endif
