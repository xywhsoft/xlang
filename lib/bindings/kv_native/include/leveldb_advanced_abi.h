#ifndef XLANG_LEVELDB_ADVANCED_ABI_H
#define XLANG_LEVELDB_ADVANCED_ABI_H

#include <stddef.h>
#include <leveldb/c.h>

void *xl_leveldb_write_batch(void *database, leveldb_writebatch_t *batch);
void *xl_leveldb_snapshot_get(void *snapshot, const char *key, size_t key_size);
leveldb_iterator_t *xl_leveldb_snapshot_iterator(void *snapshot);
leveldb_iterator_t *xl_leveldb_iterator_create(void *database, int verify_checksums, int fill_cache);
void xl_leveldb_iterator_key(const leveldb_iterator_t *iterator, void **data, size_t *length);
void xl_leveldb_iterator_value(const leveldb_iterator_t *iterator, void **data, size_t *length);
void *xl_leveldb_iterator_error(const leveldb_iterator_t *iterator);

#endif
