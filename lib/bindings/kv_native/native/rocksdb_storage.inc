#include "../include/rocksdb_storage_abi.h"

/* Unlike a factory, a direct filter is borrowed by RocksDB. Keep it alive
 * through the last database child and the completion of background work. */
typedef struct {
    atomic_size_t references;
    rocksdb_compactionfilter_t *filter;
} XlSharedFilter;

void *xl_rocksdb_shared_take(void *filter)
{
    if (!filter) return NULL;
    XlSharedFilter *owner = malloc(sizeof(*owner));
    if (!owner) {
        rocksdb_compactionfilter_destroy(filter);
        return NULL;
    }
    atomic_init(&owner->references, 1);
    owner->filter = filter;
    return owner;
}

void *xl_rocksdb_shared_retain(void *owner)
{
    XlSharedFilter *ref = owner;
    if (ref) atomic_fetch_add_explicit(&ref->references, 1, memory_order_relaxed);
    return ref;
}

void xl_rocksdb_shared_release(void *owner)
{
    XlSharedFilter *ref = owner;
    if (ref && atomic_fetch_sub_explicit(&ref->references, 1, memory_order_acq_rel) == 1) {
        rocksdb_compactionfilter_destroy(ref->filter);
        free(ref);
    }
}

void *xl_rocksdb_shared_native(void *owner)
{
    return owner ? ((XlSharedFilter *)owner)->filter : NULL;
}

int xl_rocksdb_shared_pin(void *target, void *owner, int columns)
{
    if (!owner) return 1;
    if (!target) return 0;
    XlKvDatabase *db = columns ? ((XlRocksOpen *)target)->database : target;
    if (!db) return 0;
    XlSharedFilterPin *head = atomic_load(&db->filters);
    // Pins are append-only until the last database reference closes.
    for (;;) {
        for (XlSharedFilterPin *p = head; p; p = p->next)
            if (p->owner == owner) return 1;
        XlSharedFilterPin *pin = malloc(sizeof(*pin));
        if (!pin) return 0;
        pin->owner = xl_rocksdb_shared_retain(owner);
        pin->next = head;
        if (atomic_compare_exchange_strong(&db->filters, &head, pin)) return 1;
        xl_rocksdb_shared_release(pin->owner);
        free(pin);
    }
}

/* The SDK copies shared caches, but it only borrows Env. Keep one reference
 * for every Options copy and another for the open database and its children. */
void *xl_rocksdb_storage_retain_env(void *environment)
{
    return retain_rocks_environment(environment);
}

void xl_rocksdb_storage_adopt_env(void *database, void *environment)
{
    XlKvDatabase *db = database;
    XlRocksEnvironment *owner = retain_rocks_environment(environment);
    xl_rocksdb_environment_close(db->environment);
    db->environment = owner;
}

void xl_rocksdb_storage_columns_env(void *operation, void *environment)
{
    XlRocksOpen *open = operation;
    if (open) xl_rocksdb_storage_adopt_env(open->database, environment);
}

void xl_rocksdb_allocator_create(rocksdb_memory_allocator_t **out, void **failure)
{
    char *error = NULL;
    rocksdb_memory_allocator_t *allocator = rocksdb_jemalloc_nodump_allocator_create(&error);
    /* c.cc can return a wrapper with an empty implementation on failure. */
    if (error && allocator) {
        rocksdb_memory_allocator_destroy(allocator);
        allocator = NULL;
    }
    *out = allocator;
    *failure = error;
}

void xl_rocksdb_consumers_db(rocksdb_memory_consumers_t *consumers, void *database)
{
    XlKvDatabase *db = database;
    rocksdb_memory_consumers_add_db(consumers, db->database);
}

void xl_rocksdb_consumers_usage(rocksdb_memory_consumers_t *consumers,
                                rocksdb_memory_usage_t **out, void **failure)
{
    char *error = NULL;
    *out = rocksdb_approximate_memory_usage_create(consumers, &error);
    *failure = error;
}

static void storage_paths_close(const rocksdb_dbpath_t **paths, size_t count)
{
    for (size_t i = 0; i < count; ++i) rocksdb_dbpath_destroy((rocksdb_dbpath_t *)paths[i]);
    free(paths);
}

/* Both path setters copy DbPath by value before returning. */
static const rocksdb_dbpath_t **storage_paths(const char *const *names, const uint64_t *sizes, size_t count)
{
    if (!count || count > SIZE_MAX / sizeof(rocksdb_dbpath_t *)) return NULL;
    const rocksdb_dbpath_t **paths = malloc(count * sizeof(*paths));
    if (!paths) return NULL;
    for (size_t i = 0; i < count; ++i) {
        XlKvStatus status = {0};
        XlKvPath native = prepare_path(names[i], &status);
        paths[i] = native.text ? rocksdb_dbpath_create(native.text, sizes[i]) : NULL;
        finish_path(native, &status);
        if (!paths[i]) {
            storage_paths_close(paths, i);
            return NULL;
        }
    }
    return paths;
}

int xl_rocksdb_db_paths(rocksdb_options_t *options, const char *const *names, const uint64_t *sizes, size_t count)
{
    const rocksdb_dbpath_t **paths = storage_paths(names, sizes, count);
    if (count && !paths) return 0;
    rocksdb_options_set_db_paths(options, paths, count);
    storage_paths_close(paths, count);
    return 1;
}

int xl_rocksdb_cf_paths(rocksdb_options_t *options, const char *const *names, const uint64_t *sizes, size_t count)
{
    const rocksdb_dbpath_t **paths = storage_paths(names, sizes, count);
    if (count && !paths) return 0;
    rocksdb_options_set_cf_paths(options, paths, count);
    storage_paths_close(paths, count);
    return 1;
}

void xl_rocksdb_range_sizes(void *database, void *column, int flags, const XlRocksRange *ranges, int count,
                            void **out, void **failure)
{
    XlKvDatabase *db = database;
    XlRocksFamily *cf = column;
    *out = NULL;
    *failure = NULL;
    size_t stride = sizeof(uint64_t) + 2 * (sizeof(const char *) + sizeof(size_t));
    if (count <= 0 || (size_t)count > SIZE_MAX / stride) return;
    uint64_t *sizes = malloc((size_t)count * stride);
    if (!sizes) return;
    const char **starts = (void *)(sizes + count);
    const char **limits = starts + count;
    size_t *start_lengths = (void *)(limits + count);
    size_t *limit_lengths = start_lengths + count;
    for (int i = 0; i < count; ++i) {
        starts[i] = ranges[i].start ? ranges[i].start : "";
        limits[i] = ranges[i].limit ? ranges[i].limit : "";
        start_lengths[i] = ranges[i].start_size;
        limit_lengths[i] = ranges[i].limit_size;
    }
    char *error = NULL;
    if (flags >= 0) {
        rocksdb_column_family_handle_t *native = cf ? cf->native : rocksdb_get_default_column_family_handle(db->database);
        if (!native) {
            free(sizes);
            return;
        }
        rocksdb_approximate_sizes_cf_with_flags(db->database, native, count, starts, start_lengths,
                                                limits, limit_lengths, (uint8_t)flags, sizes, &error);
        if (!cf) rocksdb_column_family_handle_destroy(native);
    } else if (cf) {
        rocksdb_approximate_sizes_cf(db->database, cf->native, count, starts, start_lengths,
                                     limits, limit_lengths, sizes, &error);
    } else {
        rocksdb_approximate_sizes(db->database, count, starts, start_lengths, limits, limit_lengths, sizes, &error);
    }
    if (error) {
        free(sizes);
        *failure = error;
    } else {
        *out = sizes;
    }
}

uint64_t xl_rocksdb_range_size(void *sizes, size_t index)
{
    return ((uint64_t *)sizes)[index];
}

void xl_rocksdb_range_close(void *sizes)
{
    free(sizes);
}
