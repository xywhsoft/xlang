#ifndef XLANG_ROCKSDB_FILES_ABI_H
#define XLANG_ROCKSDB_FILES_ABI_H

#include "rocksdb_columns_abi.h"
#include <rocksdb/c.h>

XL_ROCKS_API void *xl_rocksdb_live_files(void *database);
XL_ROCKS_API int xl_rocksdb_files_count(void *files);
XL_ROCKS_API void xl_rocksdb_files_close(void *files);
XL_ROCKS_API const char *xl_rocksdb_file_name(void *files, int index);
XL_ROCKS_API const char *xl_rocksdb_file_family(void *files, int index);
XL_ROCKS_API void xl_rocksdb_file_info(void *files, int index, int *level, size_t *size, uint64_t *entries, uint64_t *deletions);
XL_ROCKS_API void xl_rocksdb_file_key(void *files, int index, int largest, xbytesview *out);
XL_ROCKS_API void xl_rocksdb_file_sequence(void *files, int index, uint64_t *low, uint64_t *high);
XL_ROCKS_API void *xl_rocksdb_file_directory(void *files, int index);
XL_ROCKS_API void xl_rocksdb_file_directory_free(void *directory);
XL_ROCKS_API void *xl_rocksdb_metadata_create(void);
XL_ROCKS_API void xl_rocksdb_metadata_close(void *metadata);
XL_ROCKS_API void *xl_rocksdb_metadata_comparator(void *metadata);
XL_ROCKS_API int xl_rocksdb_metadata_assign(void *metadata, const char *name);
XL_ROCKS_API void xl_rocksdb_metadata_set_comparator(void *metadata, const char *name);
XL_ROCKS_API void *xl_rocksdb_metadata_files(void *metadata);
XL_ROCKS_API void *xl_rocksdb_files_create(void);
XL_ROCKS_API void *xl_rocksdb_files_add(void *files, const char *family, const char *name, const char *directory, int level, size_t size, const char *first, size_t first_size, const char *last, size_t last_size, uint64_t low, uint64_t high, uint64_t entries, uint64_t deletions);
XL_ROCKS_API void xl_rocksdb_metadata_set_files(void *metadata, void *files);
XL_ROCKS_API void *xl_rocksdb_checkpoint_database(void *handle);
XL_ROCKS_API void xl_rocksdb_export_family(void *handle, void *column, const char *directory, void **out, void **failure);
XL_ROCKS_API void xl_rocksdb_import_family(void *handle, const char *name, void *metadata, int move, void **out, void **failure);
#endif
