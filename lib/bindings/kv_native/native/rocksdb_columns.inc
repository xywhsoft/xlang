#include "../include/rocksdb_columns_abi.h"
#include "../include/rocksdb_indexed_abi.h"
#include "../include/rocksdb_options_abi.h"
#include "../include/rocksdb_configuration_abi.h"

typedef struct {
    XlKvDatabase *database;
    int count;
    rocksdb_column_family_handle_t *handles[];
} XlRocksOpen;

typedef struct {
    char **names;
    size_t count;
    XlKvStatus status;
} XlRocksList;

typedef struct {
    XlKvDatabase *database;
    rocksdb_column_family_handle_t *native;
    atomic_size_t references;
} XlRocksFamily;

typedef struct {
    XlKvDatabase *database;
    const rocksdb_snapshot_t *native;
    rocksdb_readoptions_t *options;
    atomic_size_t references;
} XlRocksSnapshot;

typedef struct XlRocksIterator {
    XlKvDatabase *database;
    XlRocksFamily *family;
    XlRocksSnapshot *snapshot;
    rocksdb_iterator_t *native;
    struct XlRocksIterator **previous;
    struct XlRocksIterator *next;
    struct XlRocksIndexed *indexed;
    struct XlRocksRead *settings;
} XlRocksIterator;

static void link_rocks_iterator(XlRocksIterator **head, XlRocksIterator *iterator)
{
    iterator->previous = head;
    iterator->next = *head;
    if (iterator->next) iterator->next->previous = &iterator->next;
    *head = iterator;
}

static void unlink_rocks_iterator(XlRocksIterator *iterator)
{
    if (!iterator->previous) return;
    *iterator->previous = iterator->next;
    if (iterator->next) iterator->next->previous = iterator->previous;
    iterator->previous = NULL;
    iterator->next = NULL;
}

static void retire_rocks_iterators(XlRocksIterator **head)
{
    while (*head) {
        XlRocksIterator *view = *head;
        unlink_rocks_iterator(view);
        rocksdb_iter_destroy(view->native);
        view->native = NULL;
        if (view->indexed) {
            xl_rocksdb_indexed_close(view->indexed);
            view->indexed = NULL;
        }
    }
}

enum { BATCH_COLUMN = 1, BATCH_LOG = 2, BATCH_SINGLE = 4, BATCH_RANGE = 8 };

typedef struct XlRocksBatchMark {
    struct XlRocksBatchMark *previous;
    unsigned flags;
    int bound;
} XlRocksBatchMark;

typedef struct {
    XlKvDatabase *database;
    rocksdb_writebatch_t *native;
    XlRocksBatchMark *marks;
    unsigned flags;
    int protected_keys;
} XlRocksBatch;

static void retain_rocks_database(XlKvDatabase *database)
{
    atomic_fetch_add_explicit(&database->references, 1, memory_order_relaxed);
}

void xl_rocksdb_columns_dispose(void *handle)
{
    XlRocksOpen *operation = handle;
    if (!operation) return;
    for (int index = 0; index < operation->count; ++index) {
        if (operation->handles[index]) rocksdb_column_family_handle_destroy(operation->handles[index]);
    }
    xl_rocksdb_close(operation->database);
    free(operation);
}

void *xl_rocksdb_columns_open(const char *path, int create, int create_columns,
                             int read_only, int reject_wal, int sync,
                             const char *const *names, int count)
{
    return xl_rocksdb_columns_open_configured(path, create, create_columns, read_only, reject_wal,
                                             sync, 0, names, count);
}

void *xl_rocksdb_columns_open_configured(const char *path, int create, int create_columns,
                                        int read_only, int reject_wal, int sync, int uint64_add,
                                        const char *const *names, int count)
{
    return xl_rocksdb_columns_open_options(path, create, create_columns, read_only, reject_wal,
                                          sync, uint64_add, NULL, NULL, names, count);
}

static rocksdb_options_t *rocks_options_from_string(const char *settings, char **error)
{
    rocksdb_options_t *options = rocksdb_options_create();
    if (!options || !settings || !*settings) return options;
    rocksdb_options_t *base = rocksdb_options_create();
    if (!base) {
        rocksdb_options_destroy(options);
        return NULL;
    }
    rocksdb_get_options_from_string(base, settings, options, error);
    rocksdb_options_destroy(base);
    if (!*error) return options;
    rocksdb_options_destroy(options);
    return NULL;
}

static void *open_rocks_columns(const char *path, int create, int create_columns,
                                int read_only, int reject_wal, int sync, int uint64_add,
                                const char *settings, void *manager, const char *const *names, int count,
                                rocksdb_options_t *config, const rocksdb_options_t **supplied,
                                const char *secondary_path, const int *ttls, char *trim_timestamp)
{
#ifndef _WIN32
    if (manager) return NULL;
#endif
    if (count <= 0 || (size_t)count > (SIZE_MAX - sizeof(XlRocksOpen)) / sizeof(void *)) return NULL;
    XlRocksOpen *operation = calloc(1, sizeof(*operation) + (size_t)count * sizeof(operation->handles[0]));
    if (!operation) return NULL;
    operation->count = count;
    operation->database = allocate_database();
    XlKvDatabase *database = operation->database;
    if (!database) {
        free(operation);
        return NULL;
    }
    rocksdb_options_t *options = config ? rocksdb_options_create_copy(config)
        : rocks_options_from_string(settings, &database->status.error);
    if (!options) return operation;
    const rocksdb_options_t **family_options = supplied ? supplied : malloc((size_t)count * sizeof(*family_options));
    if (!family_options) {
        rocksdb_options_destroy(options);
        xl_rocksdb_columns_dispose(operation);
        return NULL;
    }
    if (!supplied) {
        for (int index = 0; index < count; ++index) family_options[index] = options;
    }
    // Recovery must never create a missing DB or a misspelled column family.
    if (!config || trim_timestamp) {
        rocksdb_options_set_create_if_missing(options, create != 0);
        rocksdb_options_set_create_missing_column_families(options, create_columns != 0);
    }
    database->uint64_add = uint64_add;
    if (uint64_add) rocksdb_options_set_uint64add_merge_operator(options);
#ifdef _WIN32
    if (manager) attach_sst_manager(database, options, manager);
#endif
    XlKvPath native_path = prepare_path(path, &database->status);
    if (native_path.text && trim_timestamp) {
        database->database = rocksdb_open_and_trim_history(options, native_path.text, count, names,
            family_options, operation->handles, trim_timestamp, sizeof(uint64_t), &database->status.error);
    } else if (native_path.text && secondary_path) {
        XlKvPath secondary = prepare_path(secondary_path, &database->status);
        rocksdb_options_set_max_open_files(options, -1);
        if (secondary.text) {
            database->database = rocksdb_open_as_secondary_column_families(options, native_path.text,
                secondary.text, count, names, family_options, operation->handles, &database->status.error);
            database->secondary = 1;
        }
        release_path(secondary);
    } else if (native_path.text && ttls) {
        database->database = rocksdb_open_column_families_with_ttl(options, native_path.text, count,
            names, family_options, operation->handles, ttls, &database->status.error);
        database->with_ttl = 1;
    } else if (native_path.text && read_only) {
        database->database = rocksdb_open_for_read_only_column_families(options, native_path.text,
            count, names, family_options, operation->handles, reject_wal != 0, &database->status.error);
    } else if (native_path.text) {
        database->database = rocksdb_open_column_families(options, native_path.text, count, names,
            family_options, operation->handles, &database->status.error);
    }
    finish_path(native_path, &database->status);
    if (!supplied) free(family_options);
    if ((config || manager || (settings && *settings)) && database->database) database->column_options = options;
    else rocksdb_options_destroy(options);
    prepare_database_io(database, sync);
    return operation;
}

void *xl_rocksdb_columns_open_options(const char *path, int create, int create_columns,
                                     int read_only, int reject_wal, int sync, int uint64_add,
                                     const char *settings, void *manager, const char *const *names, int count)
{
    return open_rocks_columns(path, create, create_columns, read_only, reject_wal, sync, uint64_add,
                              settings, manager, names, count, NULL, NULL, NULL, NULL, NULL);
}

const char *xl_rocksdb_columns_error(void *handle)
{
    XlRocksOpen *operation = handle;
    return xl_rocksdb_open_error(operation ? operation->database : NULL);
}

void *xl_rocksdb_columns_database(void *handle)
{
    XlRocksOpen *operation = handle;
    XlKvDatabase *database = operation->database;
    if (!xl_rocksdb_valid(database)) return NULL;
    retain_rocks_database(database);
    return database;
}

static XlRocksFamily *adopt_rocks_family(XlRocksFamily *family, XlKvDatabase *database,
                                        rocksdb_column_family_handle_t *native)
{
    family->database = database;
    family->native = native;
    atomic_init(&family->references, 1);
    retain_rocks_database(database);
    return family;
}

void *xl_rocksdb_columns_take(void *handle, int index)
{
    XlRocksOpen *operation = handle;
    if (index < 0 || index >= operation->count || !operation->handles[index]) return NULL;
    XlRocksFamily *family = malloc(sizeof(*family));
    if (!family) return NULL;
    adopt_rocks_family(family, operation->database, operation->handles[index]);
    operation->handles[index] = NULL;
    return family;
}

void *xl_rocksdb_columns_list(const char *path)
{
    XlRocksList *operation = calloc(1, sizeof(*operation));
    if (!operation) return NULL;
    rocksdb_options_t *options = rocksdb_options_create();
    if (!options) {
        free(operation);
        return NULL;
    }
    XlKvPath native = prepare_path(path, &operation->status);
    if (native.text) operation->names = rocksdb_list_column_families(options, native.text, &operation->count,
                                                                   &operation->status.error);
    finish_path(native, &operation->status);
    rocksdb_options_destroy(options);
    return operation;
}

const char *xl_rocksdb_columns_list_error(void *handle)
{
    XlRocksList *operation = handle;
    const char *error = status_error(&operation->status);
    return error ? error : "";
}

size_t xl_rocksdb_columns_list_count(void *handle)
{
    return ((XlRocksList *)handle)->count;
}

void xl_rocksdb_columns_list_name(void *handle, size_t index, xstrview *out)
{
    XlRocksList *operation = handle;
    const char *name = operation->names[index];
    *out = (xstrview){name, strlen(name)};
}

void xl_rocksdb_columns_list_dispose(void *handle)
{
    XlRocksList *operation = handle;
    if (operation->names) rocksdb_list_column_families_destroy(operation->names, operation->count);
    dispose_status(&operation->status);
    free(operation);
}

/* Both pinned c.cc versions allocate a two-field wrapper even on failed
 * CreateColumnFamilyWithTtl. Linux 9.11.2 does so for plain and transactional creation too.
 * Never destroy the uninitialized rep. Free only the trivial wrapper using
 * the same libstdc++ global operator delete(void*) as RocksDB. */
extern void rocks_discard_failed_column(void *) __asm__("_ZdlPv");

void xl_rocksdb_family_create(void *handle, const char *name, void **out_family, void **out_error)
{
    xl_rocksdb_family_create_with(handle, name, NULL, out_family, out_error);
}

static rocksdb_options_t *rocks_family_options(XlKvDatabase *database, rocksdb_options_t *config)
{
    rocksdb_options_t *base = config ? config : database->column_options;
    rocksdb_options_t *options = base ? rocksdb_options_create_copy(base) : rocksdb_options_create();
    if (options && !config && database->uint64_add) rocksdb_options_set_uint64add_merge_operator(options);
    return options;
}

void xl_rocksdb_family_create_with(void *handle, const char *name, rocksdb_options_t *config,
                                   void **out_family, void **out_error)
{
    XlKvDatabase *database = handle;
    *out_family = NULL;
    *out_error = NULL;
    XlRocksFamily *family = malloc(sizeof(*family));
    if (!family) return;
    rocksdb_options_t *options = rocks_family_options(database, config);
    if (!options) {
        free(family);
        return;
    }
    char *error = NULL;
    /* Going through the base DB bypasses TransactionDB's lock manager. */
    rocksdb_column_family_handle_t *native = database->transaction_db
        ? rocksdb_transactiondb_create_column_family(database->transaction_db, options, name, &error)
        : rocksdb_create_column_family(database->database, options, name, &error);
    rocksdb_options_destroy(options);
    if (native && !error) {
        *out_family = adopt_rocks_family(family, database, native);
    } else {
#ifdef __linux__
        /* 9.11.2 returns an uninitialized wrapper on both failure paths. */
        if (native) rocks_discard_failed_column(native);
#endif
        free(family);
        *out_error = error;
    }
}

void xl_rocksdb_family_create_many(void *handle, rocksdb_options_t *config, const char *const *names,
                                    int count, void **out_group, void **out_error)
{
    XlKvDatabase *database = handle;
    *out_group = NULL;
    *out_error = NULL;
    if (database->transaction_db || !names || count <= 0 ||
        (size_t)count > (SIZE_MAX - sizeof(XlRocksOpen)) / sizeof(void *)) return;
    XlRocksOpen *operation = calloc(1, sizeof(*operation) + (size_t)count * sizeof(operation->handles[0]));
    if (!operation) return;
    rocksdb_options_t *options = rocks_family_options(database, config);
    if (!options) {
        free(operation);
        return;
    }
    char *error = NULL;
    size_t created = 0;
    rocksdb_column_family_handle_t **handles =
        rocksdb_create_column_families(database->database, options, count, names, &created, &error);
    rocksdb_options_destroy(options);
    /* CreateColumnFamilies may return valid handles and a non-OK status together. */
    operation->database = database;
    retain_rocks_database(database);
    operation->count = (int)created;
    for (size_t i = 0; i < created; ++i) operation->handles[i] = handles[i];
    rocksdb_create_column_families_destroy(handles);
    *out_error = error;
    *out_group = operation;
}

void xl_rocksdb_family_create_defaults(void *handle, const char *const *names, int count, void **out_group, void **out_error)
{
    xl_rocksdb_family_create_many(handle, NULL, names, count, out_group, out_error);
}

int xl_rocksdb_created_count(void *handle)
{
    return ((XlRocksOpen *)handle)->count;
}

void xl_rocksdb_family_name(void *handle, void **data, size_t *length)
{
    *data = rocksdb_column_family_handle_get_name(((XlRocksFamily *)handle)->native, length);
}

void xl_rocksdb_family_name_view(void *data, size_t length, xstrview *out)
{
    *out = (xstrview){data, length};
}

int xl_rocksdb_uses_ttl(void *handle)
{
    return ((XlKvDatabase *)handle)->with_ttl;
}

void xl_rocksdb_family_create_ttl(void *handle, const char *name, rocksdb_options_t *config, int ttl,
                                  void **out_family, void **out_error)
{
    XlKvDatabase *db = handle;
    *out_family = NULL;
    *out_error = NULL;
    /* The upstream C entry point statically casts the DB to DBWithTTL. */
    if (!db->with_ttl) return;
    XlRocksFamily *family = malloc(sizeof(*family));
    if (!family) return;
    char *error = NULL;
    rocksdb_column_family_handle_t *native = rocksdb_create_column_family_with_ttl(
        db->database, config, name, ttl, &error);
    if (!native || error) {
        if (native) rocks_discard_failed_column(native);
        free(family);
        *out_error = error;
        return;
    }
    *out_family = adopt_rocks_family(family, db, native);
}

void *xl_rocksdb_family_default(void *handle)
{
    XlKvDatabase *database = handle;
    XlRocksFamily *family = malloc(sizeof(*family));
    if (!family) return NULL;
    rocksdb_column_family_handle_t *native = rocksdb_get_default_column_family_handle(database->database);
    if (!native) {
        free(family);
        return NULL;
    }
    return adopt_rocks_family(family, database, native);
}

void xl_rocksdb_family_close(void *handle)
{
    XlRocksFamily *family = handle;
    if (!family || atomic_fetch_sub_explicit(&family->references, 1, memory_order_acq_rel) != 1) return;
    rocksdb_column_family_handle_destroy(family->native);
    xl_rocksdb_close(family->database);
    free(family);
}

uint32_t xl_rocksdb_family_id(void *handle)
{
    return rocksdb_column_family_handle_get_id(((XlRocksFamily *)handle)->native);
}

void *xl_rocksdb_family_database(void *handle)
{
    return ((XlRocksFamily *)handle)->database;
}

void *xl_rocksdb_family_drop(void *handle)
{
    XlRocksFamily *family = handle;
    char *error = NULL;
    rocksdb_drop_column_family(family->database->database, family->native, &error);
    return error;
}

void *xl_rocksdb_family_put(void *handle, const char *key, size_t key_length, const char *value, size_t value_length)
{
    XlRocksFamily *family = handle;
    XlKvDatabase *db = family->database;
    char *error = NULL;
    if (db->transaction_db)
        rocksdb_transactiondb_put_cf(db->transaction_db, db->write_options, family->native,
                                     key ? key : "", key_length, value ? value : "", value_length, &error);
    else rocksdb_put_cf(db->database, db->write_options, family->native, key ? key : "", key_length,
                        value ? value : "", value_length, &error);
    return error;
}

void *xl_rocksdb_family_remove(void *handle, const char *key, size_t key_length)
{
    XlRocksFamily *family = handle;
    XlKvDatabase *db = family->database;
    char *error = NULL;
    if (db->transaction_db)
        rocksdb_transactiondb_delete_cf(db->transaction_db, db->write_options, family->native,
                                        key ? key : "", key_length, &error);
    else rocksdb_delete_cf(db->database, db->write_options, family->native, key ? key : "", key_length, &error);
    return error;
}

void *xl_rocksdb_family_remove_range(void *handle, const char *start, size_t start_length,
                                    const char *limit, size_t limit_length)
{
    XlRocksFamily *family = handle;
    XlKvDatabase *db = family->database;
    char *error = NULL;
    rocksdb_delete_range_cf(db->database, db->write_options, family->native, start ? start : "", start_length,
                            limit ? limit : "", limit_length, &error);
    return error;
}

void *xl_rocksdb_family_get(void *handle, void *view, const char *key, size_t key_length)
{
    XlRocksFamily *family = handle;
    XlRocksSnapshot *snapshot = view;
    XlKvDatabase *db = family->database;
    if (snapshot && snapshot->database != db) return NULL;
    XlKvResult *result = calloc(1, sizeof(*result));
    if (!result) return NULL;
    const rocksdb_readoptions_t *options = snapshot ? snapshot->options : db->read_options;
    if (db->transaction_db)
        result->data = rocksdb_transactiondb_get_cf(db->transaction_db, options, family->native,
                                                     key ? key : "", key_length, &result->length, &result->error);
    else result->data = rocksdb_get_cf(db->database, options, family->native, key ? key : "", key_length,
                                       &result->length, &result->error);
    return result;
}

void *xl_rocksdb_snapshot_create(void *handle)
{
    XlKvDatabase *database = handle;
    XlRocksSnapshot *snapshot = calloc(1, sizeof(*snapshot));
    if (!snapshot) return NULL;
    snapshot->options = rocksdb_readoptions_create();
    if (snapshot->options) {
        snapshot->native = database->transaction_db
            ? rocksdb_transactiondb_create_snapshot(database->transaction_db)
            : rocksdb_create_snapshot(database->database);
    }
    if (!snapshot->native) {
        if (snapshot->options) rocksdb_readoptions_destroy(snapshot->options);
        free(snapshot);
        return NULL;
    }
    snapshot->database = database;
    atomic_init(&snapshot->references, 1);
    retain_rocks_database(database);
    rocksdb_readoptions_set_snapshot(snapshot->options, snapshot->native);
    return snapshot;
}

void xl_rocksdb_snapshot_close(void *handle)
{
    XlRocksSnapshot *snapshot = handle;
    if (!snapshot || atomic_fetch_sub_explicit(&snapshot->references, 1, memory_order_acq_rel) != 1) return;
    rocksdb_readoptions_destroy(snapshot->options);
    if (snapshot->database->transaction_db)
        rocksdb_transactiondb_release_snapshot(snapshot->database->transaction_db, snapshot->native);
    else rocksdb_release_snapshot(snapshot->database->database, snapshot->native);
    xl_rocksdb_close(snapshot->database);
    free(snapshot);
}

uint64_t xl_rocksdb_snapshot_sequence(void *handle)
{
    return rocksdb_snapshot_get_sequence_number(((XlRocksSnapshot *)handle)->native);
}

/* The C API has no GetPerfLevel. Keep the last level selected via this
 * binding on each thread, and prevent nested measurement from resetting
 * its caller's counters. No native PerfContext leaves its calling thread. */
static _Thread_local int current_perf_level = rocksdb_disable;
static _Thread_local int saved_perf_level;

void *xl_rocksdb_perf_report(rocksdb_perfcontext_t *context, unsigned char exclude_zero)
{
    return rocksdb_perfcontext_report(context, exclude_zero);
}

int xl_rocksdb_perf_level(int level)
{
    if (level == rocksdb_uninitialized) return current_perf_level;
    if (saved_perf_level || level < rocksdb_disable || level >= rocksdb_out_of_bounds) return -1;
    rocksdb_set_perf_level(level);
    current_perf_level = level;
    return level;
}

int xl_rocksdb_perf_active(void)
{
    return saved_perf_level != 0;
}

int xl_rocksdb_perf_begin(int level)
{
    int previous = current_perf_level;
    if (level <= rocksdb_disable || xl_rocksdb_perf_level(level) < 0) return 0;
    saved_perf_level = previous;
    return 1;
}

void xl_rocksdb_perf_end(void)
{
    if (!saved_perf_level) return;
    int restore = saved_perf_level;
    saved_perf_level = 0;
    xl_rocksdb_perf_level(restore);
}

void *xl_rocksdb_snapshot_database(void *handle)
{
    return ((XlRocksSnapshot *)handle)->database;
}

void *xl_rocksdb_snapshot_get(void *handle, const char *key, size_t key_length)
{
    XlRocksSnapshot *snapshot = handle;
    return read_value(snapshot->database, snapshot->options, key, key_length);
}

static XlRocksIterator *create_rocks_iterator(XlKvDatabase *database, XlRocksFamily *family,
                                              XlRocksSnapshot *snapshot, const rocksdb_readoptions_t *options)
{
    if ((family && family->database != database) || (snapshot && snapshot->database != database)) return NULL;
    XlRocksIterator *iterator = malloc(sizeof(*iterator));
    if (!iterator) return NULL;
    rocksdb_iterator_t *native;
    if (database->transaction_db) {
        native = family ? rocksdb_transactiondb_create_iterator_cf(database->transaction_db, options, family->native)
                        : rocksdb_transactiondb_create_iterator(database->transaction_db, options);
    } else {
        native = family ? rocksdb_create_iterator_cf(database->database, options, family->native)
                        : rocksdb_create_iterator(database->database, options);
    }
    if (!native) {
        free(iterator);
        return NULL;
    }
    *iterator = (XlRocksIterator){.database = database, .family = family, .snapshot = snapshot, .native = native};
    retain_rocks_database(database);
    if (family) atomic_fetch_add_explicit(&family->references, 1, memory_order_relaxed);
    if (snapshot) atomic_fetch_add_explicit(&snapshot->references, 1, memory_order_relaxed);
    return iterator;
}

void *xl_rocksdb_iterator_create(void *handle, void *column, void *view)
{
    XlKvDatabase *database = handle;
    XlRocksSnapshot *snapshot = view;
    return create_rocks_iterator(database, column, snapshot, snapshot ? snapshot->options : database->read_options);
}

void xl_rocksdb_iterator_close(void *handle)
{
    XlRocksIterator *iterator = handle;
    if (!iterator) return;
    unlink_rocks_iterator(iterator);
    if (iterator->native) rocksdb_iter_destroy(iterator->native);
    if (iterator->indexed) xl_rocksdb_indexed_close(iterator->indexed);
    xl_rocksdb_family_close(iterator->family);
    xl_rocksdb_snapshot_close(iterator->snapshot);
    if (iterator->settings) xl_rocksdb_read_close(iterator->settings);
    xl_rocksdb_close(iterator->database);
    free(iterator);
}

int xl_rocksdb_iterator_valid(void *handle)
{
    return rocksdb_iter_valid(((XlRocksIterator *)handle)->native);
}

void xl_rocksdb_iterator_first(void *handle)
{
    rocksdb_iter_seek_to_first(((XlRocksIterator *)handle)->native);
}

void xl_rocksdb_iterator_last(void *handle)
{
    rocksdb_iter_seek_to_last(((XlRocksIterator *)handle)->native);
}

void xl_rocksdb_iterator_next(void *handle)
{
    rocksdb_iter_next(((XlRocksIterator *)handle)->native);
}

void xl_rocksdb_iterator_previous(void *handle)
{
    rocksdb_iter_prev(((XlRocksIterator *)handle)->native);
}

void xl_rocksdb_iterator_seek(void *handle, const char *key, size_t key_length, int backward)
{
    rocksdb_iterator_t *iterator = ((XlRocksIterator *)handle)->native;
    if (backward) rocksdb_iter_seek_for_prev(iterator, key ? key : "", key_length);
    else rocksdb_iter_seek(iterator, key ? key : "", key_length);
}

void xl_rocksdb_iterator_value(void *handle, int key, xbytesview *out)
{
    rocksdb_iterator_t *iterator = ((XlRocksIterator *)handle)->native;
#ifdef _WIN32
    if (((XlRocksIterator *)handle)->settings) {
        rocksdb_slice_t s = key ? rocksdb_iter_key_slice(iterator) : rocksdb_iter_value_slice(iterator);
        *out = (xbytesview){(const unsigned char *)(s.size ? s.data : ""), s.size};
        return;
    }
#endif
    size_t length = 0;
    const char *value = key ? rocksdb_iter_key(iterator, &length) : rocksdb_iter_value(iterator, &length);
    *out = (xbytesview){(const unsigned char *)(length ? value : ""), length};
}

void *xl_rocksdb_iterator_error(void *handle)
{
    char *error = NULL;
    rocksdb_iter_get_error(((XlRocksIterator *)handle)->native, &error);
    return error;
}

void *xl_rocksdb_batch_create(void)
{
    XlRocksBatch *batch = calloc(1, sizeof(*batch));
    if (!batch) return NULL;
    batch->native = rocksdb_writebatch_create();
    if (!batch->native) {
        free(batch);
        return NULL;
    }
    return batch;
}

static void batch_reset_metadata(XlRocksBatch *batch)
{
    while (batch->marks) {
        XlRocksBatchMark *mark = batch->marks;
        batch->marks = mark->previous;
        free(mark);
    }
    batch->flags = 0;
    xl_rocksdb_close(batch->database);
    batch->database = NULL;
}

void xl_rocksdb_batch_close(void *handle)
{
    XlRocksBatch *batch = handle;
    if (!batch) return;
    rocksdb_writebatch_destroy(batch->native);
    batch_reset_metadata(batch);
    free(batch);
}

void xl_rocksdb_batch_clear(void *handle)
{
    XlRocksBatch *batch = handle;
    rocksdb_writebatch_clear(batch->native);
    batch_reset_metadata(batch);
}

int xl_rocksdb_batch_count(void *handle)
{
    return rocksdb_writebatch_count(((XlRocksBatch *)handle)->native);
}

static int batch_accepts(XlRocksBatch *batch, XlRocksFamily *family)
{
    return !family || !batch->database || batch->database == family->database;
}

/* The C mutators discard Status. Bind a family only if the record was
 * actually appended, including when a byte limit or timestamp check fails. */
static int batch_appended(XlRocksBatch *batch, XlRocksFamily *family, int before, unsigned flags)
{
    if (rocksdb_writebatch_count(batch->native) == before) return -1;
    if (family && !batch->database) {
        batch->database = family->database;
        retain_rocks_database(batch->database);
    }
    batch->flags |= flags | (family ? BATCH_COLUMN : 0);
    return 1;
}

int xl_rocksdb_batch_put(void *handle, void *column, const char *key, size_t key_length,
                         const char *value, size_t value_length)
{
    XlRocksBatch *batch = handle;
    XlRocksFamily *family = column;
    if (!batch_accepts(batch, family)) return 0;
    int before = rocksdb_writebatch_count(batch->native);
    if (family) {
        rocksdb_writebatch_put_cf(batch->native, family->native, key ? key : "", key_length,
                                  value ? value : "", value_length);
    } else {
        rocksdb_writebatch_put(batch->native, key ? key : "", key_length, value ? value : "", value_length);
    }
    return batch_appended(batch, family, before, 0);
}

int xl_rocksdb_batch_remove(void *handle, void *column, const char *key, size_t key_length)
{
    XlRocksBatch *batch = handle;
    XlRocksFamily *family = column;
    if (!batch_accepts(batch, family)) return 0;
    int before = rocksdb_writebatch_count(batch->native);
    if (family) {
        rocksdb_writebatch_delete_cf(batch->native, family->native, key ? key : "", key_length);
    } else {
        rocksdb_writebatch_delete(batch->native, key ? key : "", key_length);
    }
    return batch_appended(batch, family, before, 0);
}

int xl_rocksdb_batch_remove_range(void *handle, void *column, const char *start, size_t start_length,
                                  const char *limit, size_t limit_length)
{
    XlRocksBatch *batch = handle;
    XlRocksFamily *family = column;
    if (!batch_accepts(batch, family)) return 0;
    int before = rocksdb_writebatch_count(batch->native);
    if (family) {
        rocksdb_writebatch_delete_range_cf(batch->native, family->native, start ? start : "", start_length,
                                           limit ? limit : "", limit_length);
    } else {
        rocksdb_writebatch_delete_range(batch->native, start ? start : "", start_length,
                                        limit ? limit : "", limit_length);
    }
    return batch_appended(batch, family, before, BATCH_RANGE);
}

int xl_rocksdb_batch_write(void *handle, void *operation, void **out_error)
{
    XlKvDatabase *database = handle;
    XlRocksBatch *batch = operation;
    *out_error = NULL;
    if (batch->database && batch->database != database) return 0;
    char *error = NULL;
    if (database->transaction_db)
        rocksdb_transactiondb_write(database->transaction_db, database->write_options, batch->native, &error);
    else if (database->optimistic_db)
        rocksdb_optimistictransactiondb_write(database->optimistic_db, database->write_options, batch->native, &error);
    else rocksdb_write(database->database, database->write_options, batch->native, &error);
    *out_error = error;
    return 1;
}
