#if !defined(XL_KV_ROCKSDB) && !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include "kv_binding.h"

#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>
#include "kv_windows_text.h"

#if defined(XL_KV_ROCKSDB)
#include <rocksdb/c.h>
#include "../include/rocksdb_filter_abi.h"
typedef struct XlSharedFilterPin {
    void *owner;
    struct XlSharedFilterPin *next;
} XlSharedFilterPin;
#include "../include/rocksdb_recovery_abi.h"
#define ENGINE(name) XL_KV_JOIN(rocksdb_, name)
typedef rocksdb_t Database;
#else
#include <leveldb/c.h>
#include "../include/leveldb_admin_abi.h"
#include "leveldb_dependencies.h"
#ifndef _WIN32
#include <dlfcn.h>
#endif
#define ENGINE(name) XL_KV_JOIN(leveldb_, name)
typedef leveldb_t Database;
#endif

typedef struct {
    char *error;
#ifdef _WIN32
    const char *binding_error;
    char *error_utf8;
#endif
} XlKvStatus;

typedef struct {
    Database *database;
    ENGINE(readoptions_t) *read_options;
    ENGINE(writeoptions_t) *write_options;
    XlKvStatus status;
    atomic_size_t references;
#ifdef XL_KV_ROCKSDB
    rocksdb_transactiondb_t *transaction_db;
    rocksdb_optimistictransactiondb_t *optimistic_db;
    struct XlRocksTransaction *prepared;
    atomic_bool prepared_lock;
    int uint64_add;
    int secondary;
    int with_ttl;
    rocksdb_options_t *column_options;
    void *environment;
    _Atomic(XlSharedFilterPin *) filters;
#else
    XlLevelDependencies dependencies;
    XlLevelOpenTarget open_target;
#endif
} XlKvDatabase;

#ifdef XL_KV_ROCKSDB
static void discard_recovered_handles(XlKvDatabase *db);
#ifdef _WIN32
static void attach_sst_manager(XlKvDatabase *db, rocksdb_options_t *options, void *manager);
#endif
#endif

typedef struct {
    char *data;
    size_t length;
    char *error;
} XlKvResult;

typedef struct {
    const char *text;
#ifdef _WIN32
    UINT code_page;
    char *local_path;
#endif
} XlKvPath;

static XlKvPath prepare_path(const char *path, XlKvStatus *status)
{
    XlKvPath result = {.text = path};
#ifdef _WIN32
    result.code_page = file_code_page();
    if (result.code_page != CP_UTF8) {
        result.local_path = convert_text(path, CP_UTF8, result.code_page);
        result.text = result.local_path;
        if (!result.text)
            status->binding_error = "Database path cannot be represented in the active Windows file code page";
    }
#else
    (void)status;
#endif
    return result;
}

static void release_path(XlKvPath path)
{
#ifdef _WIN32
    free(path.local_path);
#else
    (void)path;
#endif
}

static void finish_path(XlKvPath path, XlKvStatus *status)
{
    release_path(path);
#ifdef _WIN32
    if (status->error && path.code_page != CP_UTF8) {
        status->error_utf8 = convert_text(status->error, path.code_page, CP_UTF8);
        if (!status->error_utf8) status->binding_error = "Unable to decode the database error";
    }
#else
    (void)path;
    (void)status;
#endif
}

static const char *status_error(const XlKvStatus *status)
{
#ifdef _WIN32
    if (status->binding_error) return status->binding_error;
    if (status->error_utf8) return status->error_utf8;
#endif
    return status->error;
}

static void dispose_status(XlKvStatus *status)
{
    if (status->error) ENGINE(free)(status->error);
#ifdef _WIN32
    free(status->error_utf8);
#endif
}

#ifndef XL_KV_ROCKSDB
/* DB::Open and writes can schedule compactions without an explicit call to
 * Env::Schedule from xlang. LevelDB 1.23 never joins its default worker, so
 * unloading the last CLI bridge must not unmap the scheduler underneath it. */
static int keep_leveldb_scheduler(void)
{
    static atomic_int resident;
    if (atomic_load_explicit(&resident, memory_order_acquire)) return 1;
#ifdef _WIN32
    HMODULE module;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            (LPCSTR)&leveldb_open, &module)) return 0;
#else
    Dl_info info;
    if (!dladdr((const void *)&leveldb_open, &info)) return 0;
    void *module = dlopen(info.dli_fname, RTLD_NOW | RTLD_LOCAL | RTLD_NOLOAD | RTLD_NODELETE);
    if (!module) return 0;
    dlclose(module);
#endif
    atomic_store_explicit(&resident, 1, memory_order_release);
    return 1;
}
#endif

static XlKvDatabase *allocate_database(void)
{
#ifndef XL_KV_ROCKSDB
    if (!keep_leveldb_scheduler()) return NULL;
#endif
    XlKvDatabase *database = calloc(1, sizeof(*database));
    if (database) {
        atomic_init(&database->references, 1);
#ifdef XL_KV_ROCKSDB
        atomic_init(&database->filters, NULL);
#endif
    }
    return database;
}

static void allocate_database_io(XlKvDatabase *database, int sync)
{
    database->read_options = ENGINE(readoptions_create)();
    database->write_options = ENGINE(writeoptions_create)();
    if (database->write_options) ENGINE(writeoptions_set_sync)(database->write_options, sync != 0);
}

static void prepare_database_io(XlKvDatabase *database, int sync)
{
    if (database->database) allocate_database_io(database, sync);
}

static XlKvDatabase *open_with_options(const char *path, const ENGINE(options_t) *options, int sync)
{
    XlKvDatabase *database = allocate_database();
    if (!database) return NULL;
    XlKvPath native_path = prepare_path(path, &database->status);
    if (native_path.text)
        database->database = ENGINE(open)(options, native_path.text, &database->status.error);
    finish_path(native_path, &database->status);
    prepare_database_io(database, sync);
    return database;
}

void *XL_KV(open)(const char *path, int create, int exclusive, int sync)
{
    ENGINE(options_t) *options = ENGINE(options_create)();
    if (!options) return NULL;
    ENGINE(options_set_create_if_missing)(options, create != 0);
    ENGINE(options_set_error_if_exists)(options, exclusive != 0);
    XlKvDatabase *database = open_with_options(path, options, sync);
    ENGINE(options_destroy)(options);
    return database;
}

int XL_KV(valid)(void *handle)
{
    XlKvDatabase *database = handle;
    return database && database->database && database->read_options && database->write_options;
}

const char *XL_KV(open_error)(void *handle)
{
    const XlKvDatabase *database = handle;
    const char *error = database ? status_error(&database->status) : NULL;
    return error ? error : "Unable to allocate database options";
}

void XL_KV(close)(void *handle)
{
    XlKvDatabase *database = handle;
    if (!database) return;
    if (atomic_fetch_sub_explicit(&database->references, 1, memory_order_acq_rel) != 1)
        return;
#ifdef XL_KV_ROCKSDB
    if (database->transaction_db) {
        discard_recovered_handles(database);
        if (database->database) rocksdb_transactiondb_close_base_db(database->database);
        rocksdb_transactiondb_close(database->transaction_db);
    } else if (database->optimistic_db) {
        if (database->database) rocksdb_optimistictransactiondb_close_base_db(database->database);
        rocksdb_optimistictransactiondb_close(database->optimistic_db);
    } else if (database->database) rocksdb_close(database->database);
    if (database->column_options) rocksdb_options_destroy(database->column_options);
    XlSharedFilterPin *filters = atomic_load(&database->filters);
    while (filters) {
        XlSharedFilterPin *pin = filters;
        filters = pin->next;
        xl_rocksdb_shared_release(pin->owner);
        free(pin);
    }
    xl_rocksdb_environment_close(database->environment);
#else
    if (database->open_target.release) database->open_target.release(database->database);
    else if (database->database) ENGINE(close)(database->database);
    xl_level_dependencies_release(&database->dependencies);
#endif
    if (database->read_options) ENGINE(readoptions_destroy)(database->read_options);
    if (database->write_options) ENGINE(writeoptions_destroy)(database->write_options);
    dispose_status(&database->status);
    free(database);
}

static void *put_with_options(XlKvDatabase *database, const ENGINE(writeoptions_t) *options,
                              const char *key, size_t key_size, const char *value, size_t value_size)
{
    char *error = NULL;
    ENGINE(put)(database->database, options, key ? key : "", key_size,
                value ? value : "", value_size, &error);
    return error;
}

void *XL_KV(put)(void *handle, const char *key, size_t key_size,
                 const char *value, size_t value_size)
{
    XlKvDatabase *database = handle;
    return put_with_options(database, database->write_options, key, key_size, value, value_size);
}

static void *remove_with_options(XlKvDatabase *database, const ENGINE(writeoptions_t) *options,
                                 const char *key, size_t key_size)
{
    char *error = NULL;
    ENGINE(delete)(database->database, options, key ? key : "", key_size, &error);
    return error;
}

void *XL_KV(remove)(void *handle, const char *key, size_t key_size)
{
    XlKvDatabase *database = handle;
    return remove_with_options(database, database->write_options, key, key_size);
}

static XlKvResult *read_value(XlKvDatabase *database, const ENGINE(readoptions_t) *options,
                              const char *key, size_t key_size)
{
    XlKvResult *result = calloc(1, sizeof(*result));
    if (!result) return NULL;
    result->data = ENGINE(get)(database->database, options, key ? key : "", key_size,
                               &result->length, &result->error);
    return result;
}

void *XL_KV(get)(void *handle, const char *key, size_t key_size)
{
    XlKvDatabase *database = handle;
    return read_value(database, database->read_options, key, key_size);
}

int XL_KV(found)(void *handle)
{
    XlKvResult *result = handle;
    return result && result->data;
}

size_t XL_KV(length)(void *handle)
{
    XlKvResult *result = handle;
    return result->length;
}

void *XL_KV(take)(void *handle)
{
    XlKvResult *result = handle;
    char *data = result->data;
    result->data = NULL;
    return data;
}

const char *XL_KV(read_error)(void *handle)
{
    XlKvResult *result = handle;
    return result->error ? result->error : "";
}

void XL_KV(dispose)(void *handle)
{
    XlKvResult *result = handle;
    if (result->data) ENGINE(free)(result->data);
    if (result->error) ENGINE(free)(result->error);
    free(result);
}

const char *XL_KV(error_text)(void *error)
{
    return error;
}

void XL_KV(free_text)(void *data)
{
    ENGINE(free)(data);
}

#ifdef XL_KV_ROCKSDB
#include "rocksdb_columns.inc"
#include "rocksdb_recovery.inc"
#include "rocksdb_wal.inc"
#include "rocksdb_files.inc"
#include "rocksdb_transactions.inc"
#include "rocksdb_reads.inc"
#include "rocksdb_indexed.inc"
#include "rocksdb_batch.inc"
#include "rocksdb_sst.inc"
#include "rocksdb_options.inc"
#include "rocksdb_configuration.inc"
#include "rocksdb_log.inc"
#include "rocksdb_storage.inc"
#else
_Static_assert(leveldb_no_compression == 0 && leveldb_snappy_compression == 1,
               "LevelDB compression constants used by xlang");

typedef struct {
    XlKvDatabase *database;
    const leveldb_snapshot_t *snapshot;
    leveldb_readoptions_t *options;
    atomic_size_t references;
} XlLevelSnapshot;

typedef struct {
    leveldb_readoptions_t *native;
    XlLevelSnapshot *snapshot;
} XlLevelReadOptions;

#include "leveldb_status.inc"

static leveldb_readoptions_t *make_read_options(int verify_checksums, int fill_cache)
{
    leveldb_readoptions_t *options = leveldb_readoptions_create();
    if (options) {
        leveldb_readoptions_set_verify_checksums(options, verify_checksums != 0);
        leveldb_readoptions_set_fill_cache(options, fill_cache != 0);
    }
    return options;
}

void *XL_KV(write_batch)(void *handle, leveldb_writebatch_t *batch)
{
    XlKvDatabase *database = handle;
    return XL_KV(write_with)(handle, database->write_options, batch);
}

void *XL_KV(snapshot_create)(void *handle, int verify_checksums, int fill_cache)
{
    XlKvDatabase *database = handle;
    XlLevelSnapshot *snapshot = calloc(1, sizeof(*snapshot));
    if (!snapshot) return NULL;
    snapshot->options = make_read_options(verify_checksums, fill_cache);
    if (!snapshot->options) {
        free(snapshot);
        return NULL;
    }
    snapshot->snapshot = leveldb_create_snapshot(database->database);
    if (!snapshot->snapshot) {
        leveldb_readoptions_destroy(snapshot->options);
        free(snapshot);
        return NULL;
    }
    leveldb_readoptions_set_snapshot(snapshot->options, snapshot->snapshot);
    snapshot->database = database;
    atomic_init(&snapshot->references, 1);
    atomic_fetch_add_explicit(&database->references, 1, memory_order_relaxed);
    return snapshot;
}

void XL_KV(snapshot_destroy)(void *handle)
{
    XlLevelSnapshot *snapshot = handle;
    if (!snapshot || atomic_fetch_sub_explicit(&snapshot->references, 1, memory_order_acq_rel) != 1)
        return;
    leveldb_readoptions_destroy(snapshot->options);
    leveldb_release_snapshot(snapshot->database->database, snapshot->snapshot);
    XL_KV(close)(snapshot->database);
    free(snapshot);
}

void *XL_KV(snapshot_get)(void *handle, const char *key, size_t key_size)
{
    XlLevelSnapshot *snapshot = handle;
    return read_value(snapshot->database, snapshot->options, key, key_size);
}

static leveldb_iterator_t *create_iterator(XlKvDatabase *database, const leveldb_readoptions_t *options)
{
    leveldb_iterator_t *iterator = leveldb_create_iterator(database->database, options);
    if (iterator) atomic_fetch_add_explicit(&database->references, 1, memory_order_relaxed);
    return iterator;
}

leveldb_iterator_t *XL_KV(snapshot_iterator)(void *handle)
{
    XlLevelSnapshot *snapshot = handle;
    return create_iterator(snapshot->database, snapshot->options);
}

leveldb_iterator_t *XL_KV(iterator_create)(void *handle, int verify_checksums, int fill_cache)
{
    leveldb_readoptions_t *options = make_read_options(verify_checksums, fill_cache);
    if (!options) return NULL;
    leveldb_iterator_t *iterator = create_iterator(handle, options);
    leveldb_readoptions_destroy(options);
    return iterator;
}

static void *copy_slice(const char *data, size_t length)
{
    char *copy = malloc(length ? length : 1);
    if (copy && length) memcpy(copy, data, length);
    return copy;
}

void XL_KV(iterator_key)(const leveldb_iterator_t *iterator, void **data, size_t *length)
{
    const char *key = leveldb_iter_key(iterator, length);
    *data = copy_slice(key, *length);
}

void XL_KV(iterator_value)(const leveldb_iterator_t *iterator, void **data, size_t *length)
{
    const char *value = leveldb_iter_value(iterator, length);
    *data = copy_slice(value, *length);
}

void *XL_KV(iterator_error)(const leveldb_iterator_t *iterator)
{
    char *error = NULL;
    leveldb_iter_get_error(iterator, &error);
    return error;
}

void XL_KV(free_copy)(void *data)
{
    free(data);
}

void *XL_KV(open_configured)(const char *path, const leveldb_options_t *options, int sync)
{
    return open_with_options(path, options, sync);
}

void *XL_KV(open_with_dependencies)(const char *path, void *handle, int sync)
{
    const XlLevelOpenOptions *options = handle;
    XlLevelDependencies dependencies = options->dependencies;
    xl_level_dependencies_retain(&dependencies);
    XlKvDatabase *database = open_with_options(path, options->native, sync);
    if (database && database->database)
        database->dependencies = dependencies;
    else
        xl_level_dependencies_release(&dependencies);
    return database;
}

void *XL_KV(environment_test_directory)(void *environment)
{
    char *directory = xl_level_environment_directory(environment);
#ifdef _WIN32
    if (!directory) return NULL;
    UINT code_page = file_code_page();
    char *utf8 = convert_text(directory, code_page, CP_UTF8);
    leveldb_free(directory);
    return utf8;
#else
    return directory;
#endif
}

void XL_KV(environment_free_directory)(void *directory)
{
#ifdef _WIN32
    free(directory);
#else
    leveldb_free(directory);
#endif
}

void *XL_KV(get_with)(void *handle, void *read_options, const char *key, size_t key_size)
{
    const XlLevelReadOptions *options = read_options;
    return read_value(handle, options->native, key, key_size);
}

leveldb_iterator_t *XL_KV(iterator_with)(void *handle, void *read_options)
{
    const XlLevelReadOptions *options = read_options;
    return create_iterator(handle, options->native);
}

void *XL_KV(read_options_create)(int verify_checksums, int fill_cache)
{
    XlLevelReadOptions *options = calloc(1, sizeof(*options));
    if (!options) return NULL;
    options->native = make_read_options(verify_checksums, fill_cache);
    if (!options->native) {
        free(options);
        return NULL;
    }
    return options;
}

void XL_KV(read_options_destroy)(void *handle)
{
    XlLevelReadOptions *options = handle;
    if (!options) return;
    leveldb_readoptions_destroy(options->native);
    XL_KV(snapshot_destroy)(options->snapshot);
    free(options);
}

void XL_KV(read_options_verify)(void *handle, int verify_checksums)
{
    XlLevelReadOptions *options = handle;
    leveldb_readoptions_set_verify_checksums(options->native, verify_checksums != 0);
}

void XL_KV(read_options_cache)(void *handle, int fill_cache)
{
    XlLevelReadOptions *options = handle;
    leveldb_readoptions_set_fill_cache(options->native, fill_cache != 0);
}

void XL_KV(read_options_snapshot)(void *handle, void *snapshot_handle)
{
    XlLevelReadOptions *options = handle;
    XlLevelSnapshot *snapshot = snapshot_handle;
    XlLevelSnapshot *previous = options->snapshot;
    if (snapshot == previous) return;
    if (snapshot) atomic_fetch_add_explicit(&snapshot->references, 1, memory_order_relaxed);
    leveldb_readoptions_set_snapshot(options->native, snapshot ? snapshot->snapshot : NULL);
    options->snapshot = snapshot;
    XL_KV(snapshot_destroy)(previous);
}

int XL_KV(read_options_match)(void *handle, void *database)
{
    const XlLevelReadOptions *options = handle;
    return !options->snapshot || options->snapshot->database == database;
}

void *XL_KV(put_with)(void *handle, const leveldb_writeoptions_t *options,
                      const char *key, size_t key_size, const char *value, size_t value_size)
{
    return put_with_options(handle, options, key, key_size, value, value_size);
}

void *XL_KV(remove_with)(void *handle, const leveldb_writeoptions_t *options,
                         const char *key, size_t key_size)
{
    return remove_with_options(handle, options, key, key_size);
}

void *XL_KV(write_with)(void *handle, const leveldb_writeoptions_t *options, leveldb_writebatch_t *batch)
{
    XlKvDatabase *database = handle;
    char *error = NULL;
    leveldb_write(database->database, options, batch, &error);
    return error;
}

void *XL_KV(property)(void *handle, const char *name)
{
    XlKvDatabase *database = handle;
    return leveldb_property_value(database->database, name);
}

void XL_KV(compact)(void *handle, const char *start, size_t start_size,
                   const char *limit, size_t limit_size, int has_start, int has_limit)
{
    XlKvDatabase *database = handle;
    // NULL is unbounded in LevelDB, so preserve an explicitly empty key.
    const char *first = has_start ? (start ? start : "") : NULL;
    const char *last = has_limit ? (limit ? limit : "") : NULL;
    leveldb_compact_range(database->database, first, start_size, last, limit_size);
}

typedef union {
    const char *key;
    size_t length;
    uint64_t estimate;
} XlLevelRangeSlot;

void *XL_KV(approximate)(void *handle, const XlLevelRange *ranges, int count)
{
    XlKvDatabase *database = handle;
    if (count <= 0 || (size_t)count > SIZE_MAX / (5 * sizeof(XlLevelRangeSlot)))
        return NULL;
    size_t length = (size_t)count;
    XlLevelRangeSlot *storage = malloc(5 * length * sizeof(*storage));
    if (!storage) return NULL;
    // The union gives each column its required alignment in one allocation.
    uint64_t *result = (void *)storage;
    const char **starts = (void *)(storage + length);
    size_t *start_sizes = (void *)(storage + 2 * length);
    const char **limits = (void *)(storage + 3 * length);
    size_t *limit_sizes = (void *)(storage + 4 * length);
    for (size_t i = 0; i < length; ++i) {
        starts[i] = ranges[i].start ? ranges[i].start : "";
        start_sizes[i] = ranges[i].start_size;
        limits[i] = ranges[i].limit ? ranges[i].limit : "";
        limit_sizes[i] = ranges[i].limit_size;
    }
    leveldb_approximate_sizes(database->database, count, starts, start_sizes, limits, limit_sizes, result);
    return result;
}

uint64_t XL_KV(range_size)(void *handle, size_t index)
{
    const uint64_t *sizes = handle;
    return sizes[index];
}

static XlKvStatus *manage_database(const char *path, const leveldb_options_t *options,
                                  void (*operation)(const leveldb_options_t *, const char *, char **))
{
    XlKvStatus *status = calloc(1, sizeof(*status));
    if (!status) return NULL;
    XlKvPath native_path = prepare_path(path, status);
    if (native_path.text) operation(options, native_path.text, &status->error);
    finish_path(native_path, status);
    return status;
}

void *XL_KV(repair)(const char *path, const leveldb_options_t *options)
{
    return manage_database(path, options, leveldb_repair_db);
}

void *XL_KV(destroy_database)(const char *path, const leveldb_options_t *options)
{
    return manage_database(path, options, leveldb_destroy_db);
}

const char *XL_KV(status_message)(void *handle)
{
    const char *error = status_error(handle);
    return error ? error : "";
}

void XL_KV(dispose_status)(void *handle)
{
    XlKvStatus *status = handle;
    dispose_status(status);
    free(status);
}

typedef struct {
    XlLevelBatchVisitor visitor;
    void *context;
    int status;
} XlLevelBatchVisit;

static void visit_batch_put(void *context, const char *key, size_t key_size,
                            const char *value, size_t value_size)
{
    XlLevelBatchVisit *visit = context;
    if (visit->status == 0)
        visit->status = visit->visitor(visit->context, key, key_size, value, value_size, 1);
}

static void visit_batch_delete(void *context, const char *key, size_t key_size)
{
    XlLevelBatchVisit *visit = context;
    if (visit->status == 0)
        visit->status = visit->visitor(visit->context, key, key_size, "", 0, 0);
}

int XL_KV(visit_batch)(const leveldb_writebatch_t *batch, XlLevelBatchVisitor visitor, void *context)
{
    XlLevelBatchVisit visit = {visitor, context, 0};
    leveldb_writebatch_iterate(batch, &visit, visit_batch_put, visit_batch_delete);
    return visit.status;
}
#endif
