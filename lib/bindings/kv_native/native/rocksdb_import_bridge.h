#pragma once

#include <stdint.h>
#include <stddef.h>
#include <rocksdb/c.h>

#ifdef __cplusplus
extern "C" {
#endif

int xli_assign_comparator(void *metadata, const char *name);

// Appending transfers an entry only on success. A caller can still abort
// and destroy the entire temporary list on allocation failure.
int xli_append_file(rocksdb_livefiles_t *files, const char *family, const char *name,
                    const char *directory, int level, size_t size,
                    const char *first, size_t first_size, const char *last, size_t last_size,
                    uint64_t low, uint64_t high, uint64_t entries, uint64_t deletions);

#ifndef _WIN32
void *xli_export(rocksdb_checkpoint_t *checkpoint, rocksdb_column_family_handle_t *family,
                 const char *directory, char **error);
rocksdb_column_family_handle_t *xli_import(rocksdb_t *database, const char *name,
                                            void *metadata, int move, char **error);
#endif

#ifdef __cplusplus
}
#endif
