#ifndef XLANG_ROCKSDB_RECOVERY_ABI_H
#define XLANG_ROCKSDB_RECOVERY_ABI_H

#include "rocksdb_columns_abi.h"
#include <rocksdb/c.h>

XL_ROCKS_API const char *xl_rocksdb_status_message(void *status);
XL_ROCKS_API void xl_rocksdb_status_dispose(void *status);
XL_ROCKS_API void *xl_rocksdb_environment_create(int memory);
XL_ROCKS_API void xl_rocksdb_environment_close(void *handle);
XL_ROCKS_API rocksdb_env_t *xl_rocksdb_environment_native(void *handle);
XL_ROCKS_API void xl_rocksdb_backup_options_close(void *handle);
XL_ROCKS_API void xl_rocksdb_backup_options_create(const char *directory, void **out, void **failure);
XL_ROCKS_API rocksdb_backup_engine_options_t *xl_rocksdb_backup_options_native(void *handle);
XL_ROCKS_API void *xl_rocksdb_backup_directory(void *handle, const char *directory);
XL_ROCKS_API void xl_rocksdb_backup_environment(void *handle, void *environment);
XL_ROCKS_API void xl_rocksdb_backup_close(void *handle);
XL_ROCKS_API void xl_rocksdb_backup_open(const char *directory, void **out, void **failure);
XL_ROCKS_API void xl_rocksdb_backup_configured(void *handle, void *source, void **out, void **failure);
XL_ROCKS_API void *xl_rocksdb_backup_create(void *handle, void *database, int flush);
XL_ROCKS_API void *xl_rocksdb_backup_verify(void *handle, uint32_t id);
XL_ROCKS_API void *xl_rocksdb_backup_purge(void *handle, uint32_t keep);
XL_ROCKS_API void *xl_rocksdb_backup_info(void *handle);
XL_ROCKS_API int xl_rocksdb_backup_count(void *info);
XL_ROCKS_API void xl_rocksdb_backup_entry(void *info, int index, uint32_t *id, int64_t *timestamp, uint64_t *size, uint32_t *file_count);
XL_ROCKS_API void xl_rocksdb_backup_info_close(void *info);
XL_ROCKS_API void *xl_rocksdb_backup_restore(void *handle, const char *directory, const char *wal_directory, int latest, uint32_t id, int keep_logs);
XL_ROCKS_API void xl_rocksdb_checkpoint_open(void *database, void **out, void **failure);
XL_ROCKS_API void *xl_rocksdb_checkpoint_save(void *handle, const char *directory, uint64_t threshold);
XL_ROCKS_API void xl_rocksdb_checkpoint_close(void *handle);
XL_ROCKS_API void xl_rocksdb_identity(void *database, void **out, size_t *length);
XL_ROCKS_API void xl_rocksdb_wal_open(void *database, uint64_t sequence, void **out, void **failure);
XL_ROCKS_API void xl_rocksdb_wal_close(void *handle);
XL_ROCKS_API void xl_rocksdb_wal_read(void *handle, void **out, uint64_t *sequence, int *count, void **failure);
XL_ROCKS_API void xl_rocksdb_wal_data(void *batch, xbytesview *out);
XL_ROCKS_API void xl_rocksdb_wal_release(void *batch);
XL_ROCKS_API void *xl_rocksdb_hold_files(void *database);
XL_ROCKS_API void *xl_rocksdb_release_files(void *database);
XL_ROCKS_API uint64_t xl_rocksdb_latest_sequence(void *handle);
XL_ROCKS_API void *xl_rocksdb_create_dir(rocksdb_env_t *env, const char *path);
XL_ROCKS_API void *xl_rocksdb_repair(const char *path, rocksdb_options_t *settings);
XL_ROCKS_API void *xl_rocksdb_destroy_db(const char *path, rocksdb_options_t *settings);
XL_ROCKS_API void *xl_rocksdb_flush_with(void *database, void *family, rocksdb_flushoptions_t *options);
XL_ROCKS_API void *xl_rocksdb_flush(void *database, void *family, int wait);
XL_ROCKS_API void *xl_rocksdb_flush_wal(void *handle, int sync);

#endif
