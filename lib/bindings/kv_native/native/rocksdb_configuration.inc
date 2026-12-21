#include "../include/rocksdb_configuration_abi.h"

/* One vendor allocation group. Borrow its members only while making copies. */
typedef struct {
    rocksdb_options_t *database;
    size_t count;
    char **names;
    rocksdb_options_t **families;
} XlRocksLatest;

void xl_rocksdb_latest_destroy(void *handle)
{
    XlRocksLatest *saved = handle;
    if (!saved) return;
    rocksdb_load_latest_options_destroy(saved->database, saved->names, saved->families, saved->count);
    free(saved);
}

void xl_rocksdb_latest_options(const char *path, rocksdb_env_t *env, rocksdb_cache_t *cache,
                              int ignore_unknown, void **output, void **error)
{
    *output = NULL;
    *error = NULL;
    XlRocksLatest *saved = calloc(1, sizeof(*saved));
    if (!saved) {
        *error = &rocks_no_memory;
        return;
    }
    XlKvStatus status = {0};
    XlKvPath native = prepare_path(path, &status);
    if (native.text) {
        rocksdb_load_latest_options(native.text, env, ignore_unknown != 0, cache,
                                    &saved->database, &saved->count, &saved->names,
                                    &saved->families, &status.error);
    }
    finish_path(native, &status);
    *error = rocks_status(status);
    if (*error) {
        free(saved); /* The SDK only creates the result group on success. */
        return;
    }
    *output = saved;
}

size_t xl_rocksdb_latest_count(void *handle) { return ((XlRocksLatest *)handle)->count; }
rocksdb_options_t *xl_rocksdb_latest_database(void *handle) { return ((XlRocksLatest *)handle)->database; }

const char *xl_rocksdb_latest_name(void *handle, size_t index)
{
    XlRocksLatest *saved = handle;
    return index < saved->count ? saved->names[index] : NULL;
}

rocksdb_options_t *xl_rocksdb_latest_family(void *handle, size_t index)
{
    XlRocksLatest *saved = handle;
    return index < saved->count ? saved->families[index] : NULL;
}

void *xl_rocksdb_option_parse(rocksdb_options_t *base, const char *text, rocksdb_options_t *target)
{
    char *error = NULL;
    rocksdb_get_options_from_string(base, text, target, &error);
    return error;
}

void *xl_rocksdb_option_stats(rocksdb_options_t *options)
{
    return rocksdb_options_statistics_get_string(options);
}

int xl_rocksdb_log_dir(rocksdb_options_t *options, const char *path)
{
    XlKvStatus status = {0};
    XlKvPath native = prepare_path(path, &status);
    if (!native.text) return 0;
    rocksdb_options_set_db_log_dir(options, native.text);
    finish_path(native, &status);
    return 1;
}

int xl_rocksdb_wal_dir(rocksdb_options_t *options, const char *path)
{
    XlKvStatus status = {0};
    XlKvPath native = prepare_path(path, &status);
    if (!native.text) return 0;
    rocksdb_options_set_wal_dir(options, native.text);
    finish_path(native, &status);
    return 1;
}

void xl_rocksdb_option_multipliers(rocksdb_options_t *options, const int *values, size_t count)
{
    /* The pinned C implementations only read this array, despite the signature. */
    rocksdb_options_set_max_bytes_for_level_multiplier_additional(options, (int *)values, count);
}

/* A prefix ends immediately after the first separator. Subsequent bytes
 * belong to the suffix. This keeps each group contiguous in bytewise order.
 * Background reads can use this immutable state without entering xlang. */
typedef struct {
    rocksdb_slicetransform_t *transform;
    size_t size;
    char data[];
} XlDelimitedPrefix;

static size_t delimited_length(const XlDelimitedPrefix *p, const char *key, size_t length)
{
    if (length < p->size) return 0;
    const size_t last = length - p->size;
    for (size_t i = 0; i <= last; ) {
        const char *hit = memchr(key + i, p->data[0], last - i + 1);
        if (!hit) break;
        i = (size_t)(hit - key);
        if (memcmp(hit, p->data, p->size) == 0) return i + p->size;
        ++i;
    }
    return 0;
}

static char *delimited_transform(void *state, const char *key, size_t length, size_t *out)
{
    *out = delimited_length(state, key, length);
    /* The C wrapper returns a Slice borrowing the original input. */
    return (char *)key;
}

static unsigned char delimited_domain(void *state, const char *key, size_t length)
{
    return delimited_length(state, key, length) != 0;
}

#ifndef _WIN32
/* The pinned Linux 9.11.2 ABI still takes InRange. Windows 11.1.1 removed it. */
static unsigned char delimited_range(void *state, const char *key, size_t length)
{
    return length && delimited_length(state, key, length) == length;
}
#endif

static const char *delimited_name(void *state)
{
    XlDelimitedPrefix *p = state;
    return p->data + p->size;
}

static void delimited_release(void *state)
{
    free(state);
}

void *xl_rocksdb_delimited_new(const char *separator, size_t size)
{
    static const char tag[] = "xlang.DelimitedPrefix.v1.";
    static const char hex[] = "0123456789abcdef";
    if (!separator || !size || size > (SIZE_MAX - sizeof(XlDelimitedPrefix) - sizeof(tag)) / 3) return NULL;
    XlDelimitedPrefix *p = malloc(sizeof(*p) + 3 * size + sizeof(tag));
    if (!p) return NULL;
    p->size = size;
    memcpy(p->data, separator, size);
    char *name = p->data + size;
    memcpy(name, tag, sizeof(tag) - 1);
    name += sizeof(tag) - 1;
    for (size_t i = 0; i < size; ++i) {
        unsigned char byte = (unsigned char)separator[i];
        *name++ = hex[byte >> 4];
        *name++ = hex[byte & 15];
    }
    *name = 0;
    p->transform = rocksdb_slicetransform_create(p, delimited_release, delimited_transform, delimited_domain,
#ifndef _WIN32
                                                 delimited_range,
#endif
                                                 delimited_name);
    if (!p->transform) {
        free(p);
        return NULL;
    }
    return p;
}

size_t xl_rocksdb_delimited_length(void *handle, const char *key, size_t size)
{
    return delimited_length(handle, key, size);
}

void xl_rocksdb_delimited_destroy(void *handle)
{
    XlDelimitedPrefix *p = handle;
    if (p) rocksdb_slicetransform_destroy(p->transform);
}

void xl_rocksdb_delimited_take(rocksdb_options_t *options, void *handle)
{
    XlDelimitedPrefix *p = handle;
    rocksdb_options_set_prefix_extractor(options, p->transform);
}

int xl_rocksdb_option_prefix(rocksdb_options_t *options, int identity, size_t length)
{
    rocksdb_slicetransform_t *prefix = identity ? rocksdb_slicetransform_create_noop()
                                               : rocksdb_slicetransform_create_fixed_prefix(length);
    if (!prefix) return 0;
    /* set_prefix_extractor takes ownership. Copies use RocksDB's shared_ptr. */
    rocksdb_options_set_prefix_extractor(options, prefix);
    return 1;
}

void *xl_rocksdb_with_options(const char *path, rocksdb_options_t *options, int sync,
                              int read_only, int reject_wal, int with_ttl, int ttl)
{
    XlKvDatabase *db;
    if (!read_only && !with_ttl) {
        db = open_with_options(path, options, sync);
    } else {
        db = allocate_database();
        if (!db) return NULL;
        db->with_ttl = with_ttl && !read_only;
        XlKvPath native = prepare_path(path, &db->status);
        if (native.text) {
            db->database = read_only
                ? rocksdb_open_for_read_only(options, native.text, reject_wal != 0, &db->status.error)
                : rocksdb_open_with_ttl(options, native.text, ttl, &db->status.error);
        }
        finish_path(native, &db->status);
        prepare_database_io(db, sync);
    }
    if (db && db->database) {
        db->column_options = rocksdb_options_create_copy(options);
        if (!db->column_options) {
            xl_rocksdb_close(db);
            return NULL;
        }
    }
    return db;
}

typedef struct {
    int count;
    const rocksdb_options_t *values[];
} XlRocksDescriptors;

void *xl_rocksdb_descriptors_create(int count)
{
    if (count <= 0 || (size_t)count > (SIZE_MAX - sizeof(XlRocksDescriptors)) / sizeof(void *)) return NULL;
    XlRocksDescriptors *list = calloc(1, sizeof(*list) + (size_t)count * sizeof(list->values[0]));
    if (list) list->count = count;
    return list;
}

void xl_rocksdb_descriptors_set(void *handle, int index, rocksdb_options_t *config)
{
    XlRocksDescriptors *list = handle;
    if (index >= 0 && index < list->count) list->values[index] = config;
}

void xl_rocksdb_descriptors_close(void *handle)
{
    free(handle);
}

static void *open_descriptors(const char *path, rocksdb_options_t *config, void *handle, int sync,
                              int read_only, int reject_wal, const char *const *names, int count,
                              const char *secondary_path, const int *ttls, char *trim_timestamp)
{
    XlRocksDescriptors *list = handle;
    if (list) {
        if (list->count != count) return NULL;
        for (int i = 0; i < count; ++i) if (!list->values[i]) return NULL;
    }
    return open_rocks_columns(path, 0, 0, read_only, reject_wal, sync, 0, NULL, NULL, names, count,
                              config, list ? list->values : NULL, secondary_path, ttls, trim_timestamp);
}

void *xl_rocksdb_descriptors_open(const char *path, rocksdb_options_t *config, void *handle,
                                  int sync, int read_only, int reject_wal, const char *const *names, int count)
{
    return open_descriptors(path, config, handle, sync, read_only, reject_wal, names, count, NULL, NULL, NULL);
}

void *xl_rocksdb_secondary_columns(const char *path, const char *secondary_path, rocksdb_options_t *config,
                                   void *handle, const char *const *names, int count)
{
    return open_descriptors(path, config, handle, 0, 1, 0, names, count, secondary_path, NULL, NULL);
}

void *xl_rocksdb_trim_columns(const char *path, rocksdb_options_t *config, void *handle, int sync,
                              const char *const *names, int count, const char *timestamp, size_t length)
{
    char trim[sizeof(uint64_t)];
    if (!config || !timestamp || length != sizeof(trim)) return NULL;
    memcpy(trim, timestamp, sizeof(trim));
    return open_descriptors(path, config, handle, sync, 0, 0, names, count, NULL, NULL, trim);
}

void *xl_rocksdb_ttl_columns(const char *path, rocksdb_options_t *config, void *handle, int sync,
                              const char *const *names, const int *ttls, int count)
{
    if (!ttls) return NULL;
    return open_descriptors(path, config, handle, sync, 0, 0, names, count, NULL, ttls, NULL);
}

void *xl_rocksdb_secondary(const char *path, const char *secondary_path, rocksdb_options_t *config)
{
    XlKvDatabase *db = allocate_database();
    if (!db) return NULL;
    db->column_options = rocksdb_options_create_copy(config);
    if (!db->column_options) {
        xl_rocksdb_close(db);
        return NULL;
    }
    /* Keep all SST handles open across primary compactions. Never mutate
     * the caller's settings, which may also be used for the primary. */
    rocksdb_options_set_max_open_files(db->column_options, -1);
    XlKvPath primary = prepare_path(path, &db->status);
    if (primary.text) {
        XlKvPath secondary = prepare_path(secondary_path, &db->status);
        if (secondary.text) {
            db->database = rocksdb_open_as_secondary(db->column_options, primary.text, secondary.text,
                                                    &db->status.error);
            db->secondary = 1;
        }
        release_path(secondary);
    }
    finish_path(primary, &db->status);
    prepare_database_io(db, 0);
    return db;
}

int xl_rocksdb_is_secondary(void *handle)
{
    return ((XlKvDatabase *)handle)->secondary;
}

void *xl_rocksdb_catch_up(void *handle)
{
    XlKvDatabase *db = handle;
    char *error = NULL;
    if (db->secondary) rocksdb_try_catch_up_with_primary(db->database, &error);
    return error;
}

void *xl_rocksdb_property(void *handle, void *column, const char *name)
{
    XlKvDatabase *db = handle;
    XlRocksFamily *cf = column;
    return cf ? rocksdb_property_value_cf(db->database, cf->native, name)
              : rocksdb_property_value(db->database, name);
}

int xl_rocksdb_property_int(void *handle, void *column, const char *name, uint64_t *value)
{
    XlKvDatabase *db = handle;
    XlRocksFamily *cf = column;
    *value = 0;
    return cf ? rocksdb_property_int_cf(db->database, cf->native, name, value)
              : rocksdb_property_int(db->database, name, value);
}

void *xl_rocksdb_set_options(void *handle, void *column, const char *const *keys, const char *const *values, int count)
{
    XlKvDatabase *db = handle;
    XlRocksFamily *cf = column;
    char *error = NULL;
    if (cf) rocksdb_set_options_cf(db->database, cf->native, count, keys, values, &error);
    else rocksdb_set_options(db->database, count, keys, values, &error);
    return error;
}

void xl_rocksdb_manual_compaction(void *database, int enable)
{
    XlKvDatabase *db = database;
    if (enable) rocksdb_enable_manual_compaction(db->database);
    else rocksdb_disable_manual_compaction(db->database);
}

void *xl_rocksdb_delete_files_in_range(void *database, void *column, int has_first,
                                        const char *first, size_t n, int has_limit, const char *limit, size_t m)
{
    XlKvDatabase *db = database;
    XlRocksFamily *cf = column;
    char *error = NULL;
    /* An empty byte key is a real bound. Only an absent key means unbounded. */
    first = has_first ? (first ? first : "") : NULL;
    limit = has_limit ? (limit ? limit : "") : NULL;
    if (cf) rocksdb_delete_file_in_range_cf(db->database, cf->native, first, n, limit, m, &error);
    else rocksdb_delete_file_in_range(db->database, first, n, limit, m, &error);
    return rocks_io_status(error);
}

void *xl_rocksdb_suggest_compact(void *handle, void *column, int has_first, const char *first, size_t n,
                                 int has_limit, const char *limit, size_t m)
{
    XlKvDatabase *db = handle;
    XlRocksFamily *cf = column;
    char *error = NULL;
    first = has_first ? (first ? first : "") : NULL;
    limit = has_limit ? (limit ? limit : "") : NULL;
    if (cf) rocksdb_suggest_compact_range_cf(db->database, cf->native, first, n, limit, m, &error);
    else rocksdb_suggest_compact_range(db->database, first, n, limit, m, &error);
    return error;
}

void xl_rocksdb_compact(void *handle, void *column, rocksdb_compactoptions_t *settings,
                        int has_first, const char *first, size_t n, int has_limit, const char *limit, size_t m,
                        int has_history, const char *history, size_t size)
{
    XlKvDatabase *db = handle;
    XlRocksFamily *cf = column;
    first = has_first ? (first ? first : "") : NULL;
    limit = has_limit ? (limit ? limit : "") : NULL;
    if (settings) {
        /* c.cc points a borrowed Slice at the caller buffer until explicitly reset. */
        if (has_history) rocksdb_compactoptions_set_full_history_ts_low(settings, (char *)(history ? history : ""), size);
        if (cf) rocksdb_compact_range_cf_opt(db->database, cf->native, settings, first, n, limit, m);
        else rocksdb_compact_range_opt(db->database, settings, first, n, limit, m);
        if (has_history) rocksdb_compactoptions_set_full_history_ts_low(settings, NULL, 0);
    } else if (cf) {
        rocksdb_compact_range_cf(db->database, cf->native, first, n, limit, m);
    } else {
        rocksdb_compact_range(db->database, first, n, limit, m);
    }
}

/* Cancellation starts shutdown. Reject it before touching the engine if
 * another owner could still access the DB. The caller closes immediately. */
int xl_rocksdb_cancel_background(void *handle, int wait)
{
    XlKvDatabase *db = handle;
    if (!db || !db->database ||
        atomic_load_explicit(&db->references, memory_order_acquire) != 1 || db->prepared) return 0;
    rocksdb_cancel_all_background_work(db->database, wait != 0);
    return 1;
}

int xl_rocksdb_wait_compact(void *handle, rocksdb_wait_for_compact_options_t *settings, void **failure)
{
    XlKvDatabase *db = handle;
    char *error = NULL;
    *failure = NULL;
    int close_db = rocksdb_wait_for_compact_options_get_close_db(settings);
    if (close_db && atomic_load_explicit(&db->references, memory_order_acquire) != 1) return -1;
    rocksdb_wait_for_compact(db->database, settings, &error);
    *failure = error;
    return close_db;
}

void xl_rocksdb_history_low(void *column, void **data, size_t *size, void **failure)
{
    XlRocksFamily *cf = column;
    char *error = NULL;
    *data = rocksdb_get_full_history_ts_low(cf->database->database, cf->native, size, &error);
    *failure = error;
}

void *xl_rocksdb_history_increase(void *column, const char *timestamp, size_t size)
{
    XlRocksFamily *cf = column;
    char *error = NULL;
    rocksdb_increase_full_history_ts_low(cf->database->database, cf->native, timestamp ? timestamp : "", size, &error);
    return error;
}
