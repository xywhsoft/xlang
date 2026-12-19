/* TransactionLogIterator::GetBatch moves the current batch. Return one owner
 * per position and advance only on the next read, even after a copy failure. */
typedef struct {
    XlKvDatabase *database;
    rocksdb_wal_iterator_t *iterator;
    int consumed;
    int ended;
} XlRocksWal;

void xl_rocksdb_identity(void *database, void **out, size_t *length)
{
    XlKvDatabase *db = database;
    *length = 0;
    *out = rocksdb_get_db_identity(db->database, length);
}

void xl_rocksdb_wal_open(void *database, uint64_t sequence, void **out, void **failure)
{
    XlKvDatabase *db = database;
    *out = NULL;
    *failure = NULL;
    XlRocksWal *cursor = calloc(1, sizeof(*cursor));
    if (!cursor) {
        *failure = &rocks_no_memory;
        return;
    }
    char *error = NULL;
    cursor->iterator = rocksdb_get_updates_since(db->database, sequence, NULL, &error);
    if (error || !cursor->iterator) {
        if (cursor->iterator) rocksdb_wal_iter_destroy(cursor->iterator);
        free(cursor);
        *failure = error ? rocks_io_status(error) : &rocks_no_memory;
        return;
    }
    retain_rocks_database(db);
    cursor->database = db;
    *out = cursor;
}

void xl_rocksdb_wal_close(void *handle)
{
    XlRocksWal *cursor = handle;
    if (!cursor) return;
    rocksdb_wal_iter_destroy(cursor->iterator);
    xl_rocksdb_close(cursor->database);
    free(cursor);
}

void xl_rocksdb_wal_read(void *handle, void **out, uint64_t *sequence, int *count, void **failure)
{
    XlRocksWal *cursor = handle;
    *out = NULL;
    *sequence = 0;
    *count = 0;
    *failure = NULL;
    if (cursor->ended) return;
    if (cursor->consumed) {
        rocksdb_wal_iter_next(cursor->iterator);
        cursor->consumed = 0;
    }
    char *error = NULL;
    rocksdb_wal_iter_status(cursor->iterator, &error);
    if (error) {
        *failure = rocks_io_status(error);
        return;
    }
    if (!rocksdb_wal_iter_valid(cursor->iterator)) {
        cursor->ended = 1;
        return;
    }
    rocksdb_writebatch_t *batch = rocksdb_wal_iter_get_batch(cursor->iterator, sequence);
    cursor->consumed = 1;
    if (!batch) {
        *failure = &rocks_no_memory;
        return;
    }
    *count = rocksdb_writebatch_count(batch);
    *out = batch;
}

void xl_rocksdb_wal_data(void *batch, xbytesview *out)
{
    size_t size;
    const char *data = rocksdb_writebatch_data(batch, &size);
    *out = (xbytesview){(const unsigned char *)data, size};
}

void xl_rocksdb_wal_release(void *batch)
{
    rocksdb_writebatch_destroy(batch);
}

/* Successful disables must be paired one for one, including on early exits.
 * The SDK consumes the disable count even if later file cleanup fails. */
void *xl_rocksdb_hold_files(void *database)
{
    XlKvDatabase *db = database;
    char *error = NULL;
    rocksdb_disable_file_deletions(db->database, &error);
    if (!error) retain_rocks_database(db);
    return rocks_io_status(error);
}

void *xl_rocksdb_release_files(void *database)
{
    XlKvDatabase *db = database;
    if (!db) return NULL;
    char *error = NULL;
    rocksdb_enable_file_deletions(db->database, &error);
    void *failure = rocks_io_status(error);
    xl_rocksdb_close(db);
    return failure;
}
