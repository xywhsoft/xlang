#include "../include/rocksdb_sst_abi.h"

#ifdef _WIN32
typedef struct {
    XlRocksEnvironment *environment;
    rocksdb_sst_file_manager_t *native;
} XlRocksManager;

void *xl_rocksdb_manager_create(void *environment)
{
    XlRocksManager *manager = malloc(sizeof(*manager));
    if (!manager) return NULL;
    manager->environment = environment ? retain_rocks_environment(environment) : xl_rocksdb_environment_create(0);
    if (!manager->environment) {
        free(manager);
        return NULL;
    }
    manager->native = rocksdb_sst_file_manager_create(manager->environment->env);
    if (manager->native) return manager;
    xl_rocksdb_environment_close(manager->environment);
    free(manager);
    return NULL;
}

void xl_rocksdb_manager_close(void *handle)
{
    XlRocksManager *manager = handle;
    if (!manager) return;
    rocksdb_sst_file_manager_destroy(manager->native);
    xl_rocksdb_environment_close(manager->environment);
    free(manager);
}

rocksdb_sst_file_manager_t *xl_rocksdb_manager_native(void *handle)
{
    return ((XlRocksManager *)handle)->native;
}

static void attach_sst_manager(XlKvDatabase *db, rocksdb_options_t *options, void *handle)
{
    XlRocksManager *manager = handle;
    /* The options copy the manager's shared_ptr but only borrow Env. */
    db->sst_environment = retain_rocks_environment(manager->environment);
    rocksdb_options_set_env(options, manager->environment->env);
    rocksdb_options_set_sst_file_manager(options, manager->native);
}
#endif

/* The optional xlang comparator is scoped to this synchronous writer.
 * A database may call comparators on background threads and never borrows it. */
typedef struct {
    IndexedComparison comparison;
    rocksdb_comparator_t *comparator;
    rocksdb_sstfilewriter_t *native;
    char name[];
} XlRocksSst;

static const char *sst_comparator_name(void *state)
{
    return ((XlRocksSst *)state)->name;
}

void *xl_rocksdb_sst_create(void)
{
    return calloc(1, sizeof(XlRocksSst));
}

void *xl_rocksdb_sst_custom(const char *name, XlRocksIndexCompare compare, void *context,
                            const XlRocksIndexOwner *owner)
{
    if (!name || !*name || !compare || !context || !owner || !owner->Hold || !owner->Drop) return NULL;
    size_t n = strlen(name);
    if (n >= SIZE_MAX - sizeof(XlRocksSst)) return NULL;
    XlRocksSst *writer = calloc(1, sizeof(*writer) + n + 1);
    if (!writer) return NULL;
    if (!owner->Hold(context)) {
        free(writer);
        return NULL;
    }
    writer->comparison = (IndexedComparison){compare, context, *owner, 0, 0};
    memcpy(writer->name, name, n + 1);
    writer->comparator = rocksdb_comparator_create(writer, indexed_custom_release,
                                                   indexed_custom_compare, sst_comparator_name);
    if (writer->comparator) return writer;
    owner->Drop(context);
    free(writer);
    return NULL;
}

void *xl_rocksdb_sst_configure(void *handle, const char *settings)
{
    XlRocksSst *writer = handle;
    char *error = NULL;
    rocksdb_options_t *options = rocks_options_from_string(settings, &error);
    if (!options) return error ? rocks_io_status(error) : &rocks_no_memory;
    rocksdb_envoptions_t *env = rocksdb_envoptions_create();
    if (env) {
        if (writer->comparator) {
            /* Both pinned c.cc implementations ignore the third argument. */
            rocksdb_options_set_comparator(options, writer->comparator);
            writer->native = rocksdb_sstfilewriter_create_with_comparator(env, options, writer->comparator);
        } else {
            writer->native = rocksdb_sstfilewriter_create(env, options);
        }
        rocksdb_envoptions_destroy(env);
    }
    rocksdb_options_destroy(options);
    return writer->native ? NULL : &rocks_no_memory;
}

int xl_rocksdb_sst_state(void *handle)
{
    XlRocksSst *writer = handle;
    if (!writer) return 0;
    return writer->comparison.active ? 1 : -writer->comparison.failed;
}

void xl_rocksdb_sst_close(void *handle)
{
    XlRocksSst *writer = handle;
    if (!writer) return;
    if (writer->native) rocksdb_sstfilewriter_destroy(writer->native);
    if (writer->comparator) rocksdb_comparator_destroy(writer->comparator);
    free(writer);
}

void *xl_rocksdb_sst_open(void *handle, const char *name)
{
    XlRocksSst *writer = handle;
    XlKvStatus status = {0};
    XlKvPath path = prepare_path(name, &status);
    if (path.text) rocksdb_sstfilewriter_open(writer->native, path.text, &status.error);
    finish_path(path, &status);
    return rocks_status(status);
}

uint64_t xl_rocksdb_sst_size(void *handle)
{
    XlRocksSst *writer = handle;
    uint64_t size = 0;
    rocksdb_sstfilewriter_file_size(writer->native, &size);
    return size;
}

void *xl_rocksdb_sst_put(void *handle, const char *key, size_t key_len, const char *value, size_t value_len)
{
    XlRocksSst *writer = handle;
    char *error = NULL;
    rocksdb_sstfilewriter_put(writer->native, key ? key : "", key_len, value ? value : "", value_len, &error);
    return rocks_io_status(error);
}

void *xl_rocksdb_sst_add(void *handle, const char *key, size_t key_len, const char *value, size_t value_len)
{
    XlRocksSst *writer = handle;
    char *error = NULL;
    rocksdb_sstfilewriter_add(writer->native, key ? key : "", key_len, value ? value : "", value_len, &error);
    return rocks_io_status(error);
}

void *xl_rocksdb_sst_merge(void *handle, const char *key, size_t key_len, const char *operand, size_t operand_len)
{
    XlRocksSst *writer = handle;
    char *error = NULL;
    rocksdb_sstfilewriter_merge(writer->native, key ? key : "", key_len, operand ? operand : "", operand_len, &error);
    return rocks_io_status(error);
}

void *xl_rocksdb_sst_delete(void *handle, const char *key, size_t key_len)
{
    XlRocksSst *writer = handle;
    char *error = NULL;
    rocksdb_sstfilewriter_delete(writer->native, key ? key : "", key_len, &error);
    return rocks_io_status(error);
}

void *xl_rocksdb_sst_delete_range(void *handle, const char *first, size_t first_len, const char *limit, size_t limit_len)
{
    XlRocksSst *writer = handle;
    char *error = NULL;
    rocksdb_sstfilewriter_delete_range(writer->native, first ? first : "", first_len, limit ? limit : "", limit_len, &error);
    return rocks_io_status(error);
}

void *xl_rocksdb_sst_put_with_ts(void *handle, const char *key, size_t key_len, const char *timestamp, size_t timestamp_len, const char *value, size_t value_len)
{
    XlRocksSst *writer = handle;
    char *error = NULL;
    rocksdb_sstfilewriter_put_with_ts(writer->native, key ? key : "", key_len, timestamp ? timestamp : "", timestamp_len, value ? value : "", value_len, &error);
    return rocks_io_status(error);
}

void *xl_rocksdb_sst_delete_with_ts(void *handle, const char *key, size_t key_len, const char *timestamp, size_t timestamp_len)
{
    XlRocksSst *writer = handle;
    char *error = NULL;
    rocksdb_sstfilewriter_delete_with_ts(writer->native, key ? key : "", key_len, timestamp ? timestamp : "", timestamp_len, &error);
    return rocks_io_status(error);
}

void *xl_rocksdb_sst_finish(void *handle)
{
    XlRocksSst *writer = handle;
    char *error = NULL;
    rocksdb_sstfilewriter_finish(writer->native, &error);
    return rocks_io_status(error);
}

void *xl_rocksdb_ingest(void *handle, void *column, const char *const *files, int count,
                        int move, int consistent, int global_seqno, int blocking_flush, int behind,
                        int bottommost)
{
    XlKvDatabase *database = handle;
    XlRocksFamily *family = column;
    XlKvStatus status = {0};
    if (count < 1 || !files || (size_t)count > SIZE_MAX / sizeof(char *)) return &rocks_no_memory;
#ifdef _WIN32
    UINT page = file_code_page();
    char **local = NULL;
    if (page != CP_UTF8) {
        local = calloc((size_t)count, sizeof(*local));
        if (!local) return &rocks_no_memory;
        for (int i = 0; i < count; ++i) {
            local[i] = convert_text(files[i], CP_UTF8, page);
            if (!local[i]) {
                for (int j = 0; j < i; ++j) free(local[j]);
                free(local);
                status.binding_error = "Cannot convert an external SST path to the Windows file code page";
                return rocks_status(status);
            }
        }
        files = (const char *const *)local;
    }
#endif
    rocksdb_ingestexternalfileoptions_t *options = rocksdb_ingestexternalfileoptions_create();
    int allocated = options != NULL;
    if (options) {
        rocksdb_ingestexternalfileoptions_set_move_files(options, move != 0);
        rocksdb_ingestexternalfileoptions_set_snapshot_consistency(options, consistent != 0);
        rocksdb_ingestexternalfileoptions_set_allow_global_seqno(options, global_seqno != 0);
        rocksdb_ingestexternalfileoptions_set_allow_blocking_flush(options, blocking_flush != 0);
        rocksdb_ingestexternalfileoptions_set_ingest_behind(options, behind != 0);
        rocksdb_ingestexternalfileoptions_set_fail_if_not_bottommost_level(options, bottommost != 0);
        if (family) rocksdb_ingest_external_file_cf(database->database, family->native,
                                                    files, (size_t)count, options, &status.error);
        else rocksdb_ingest_external_file(database->database, files, (size_t)count, options, &status.error);
        rocksdb_ingestexternalfileoptions_destroy(options);
    }
#ifdef _WIN32
    if (local) {
        for (int i = 0; i < count; ++i) free(local[i]);
        free(local);
    }
    finish_path((XlKvPath){.code_page = page}, &status);
#endif
    return allocated ? rocks_status(status) : &rocks_no_memory;
}

void *xl_rocksdb_put_at(void *handle, void *column, const char *key, size_t n,
                        const char *ts, size_t width, const char *value, size_t size)
{
    XlKvDatabase *db = handle;
    XlRocksFamily *family = column;
    char *error = NULL;
    if (family) rocksdb_put_cf_with_ts(db->database, db->write_options, family->native,
                                       key ? key : "", n, ts, width, value ? value : "", size, &error);
    else rocksdb_put_with_ts(db->database, db->write_options, key ? key : "", n,
                             ts, width, value ? value : "", size, &error);
    return error;
}

void *xl_rocksdb_single_delete_at(void *handle, void *column, const char *key, size_t n, const char *ts, size_t width)
{
    XlKvDatabase *db = handle;
    XlRocksFamily *family = column;
    char *error = NULL;
    if (family) rocksdb_singledelete_cf_with_ts(db->database, db->write_options, family->native,
                                                key ? key : "", n, ts, width, &error);
    else rocksdb_singledelete_with_ts(db->database, db->write_options, key ? key : "", n, ts, width, &error);
    return error;
}

void *xl_rocksdb_remove_at(void *handle, void *column, const char *key, size_t n, const char *ts, size_t width)
{
    XlKvDatabase *db = handle;
    XlRocksFamily *family = column;
    char *error = NULL;
    if (family) rocksdb_delete_cf_with_ts(db->database, db->write_options, family->native,
                                          key ? key : "", n, ts, width, &error);
    else rocksdb_delete_with_ts(db->database, db->write_options, key ? key : "", n, ts, width, &error);
    return error;
}

/* The first member is shared with the ordinary found/error/take accessors.
 * Each returned allocation remains owned until individually taken. */
typedef struct {
    XlKvResult value;
    char *timestamp;
    size_t width;
} XlRocksVersion;

void *xl_rocksdb_get_at(void *handle, void *column, void *view, const char *key, size_t n,
                        const char *ts, size_t width)
{
    XlKvDatabase *db = handle;
    XlRocksFamily *family = column;
    XlRocksSnapshot *snapshot = view;
    XlRocksVersion *result = calloc(1, sizeof(*result));
    if (!result) return NULL;
    rocksdb_readoptions_t *options = rocksdb_readoptions_create();
    if (!options) {
        free(result);
        return NULL;
    }
    if (snapshot) rocksdb_readoptions_set_snapshot(options, snapshot->native);
    rocksdb_readoptions_set_timestamp(options, ts, width);
    XlKvResult *value = &result->value;
    if (family) value->data = rocksdb_get_cf_with_ts(db->database, options, family->native,
        key ? key : "", n, &value->length, &result->timestamp, &result->width, &value->error);
    else value->data = rocksdb_get_with_ts(db->database, options, key ? key : "", n,
        &value->length, &result->timestamp, &result->width, &value->error);
    rocksdb_readoptions_destroy(options);
    return result;
}

void xl_rocksdb_version_take_timestamp(void *handle, void **data, size_t *width)
{
    XlRocksVersion *result = handle;
    *data = result->timestamp;
    *width = result->width;
    result->timestamp = NULL;
}

void xl_rocksdb_version_close(void *handle)
{
    XlRocksVersion *result = handle;
    if (!result) return;
    if (result->timestamp) rocksdb_free(result->timestamp);
    xl_rocksdb_dispose(&result->value);
}

/* The column owns all levels and files. The C SDK still allocates one
 * wrapper per borrowed level/file. Release wrappers from the inside out. */
void *xl_rocksdb_column_metadata(void *handle, void *column)
{
    XlKvDatabase *db = handle;
    XlRocksFamily *family = column;
    return family ? rocksdb_get_column_family_metadata_cf(db->database, family->native)
                  : rocksdb_get_column_family_metadata(db->database);
}

void xl_rocksdb_column_metadata_close(void *column)
{
    rocksdb_column_family_metadata_destroy(column);
}

void xl_rocksdb_column_metadata_info(void *column, uint64_t *size, size_t *count, size_t *levels)
{
    *size = rocksdb_column_family_metadata_get_size(column);
    *count = rocksdb_column_family_metadata_get_file_count(column);
    *levels = rocksdb_column_family_metadata_get_level_count(column);
}

void *xl_rocksdb_column_metadata_name(void *column)
{
    return rocksdb_column_family_metadata_get_name(column);
}

void *xl_rocksdb_level_metadata(void *column, size_t index)
{
    return rocksdb_column_family_metadata_get_level_metadata(column, index);
}

void xl_rocksdb_level_metadata_info(void *level, int *number, uint64_t *size, size_t *count)
{
    *number = rocksdb_level_metadata_get_level(level);
    *size = rocksdb_level_metadata_get_size(level);
    *count = rocksdb_level_metadata_get_file_count(level);
}

void xl_rocksdb_level_metadata_close(void *level)
{
    rocksdb_level_metadata_destroy(level);
}

void *xl_rocksdb_sst_metadata(void *level, size_t index)
{
    return rocksdb_level_metadata_get_sst_file_metadata(level, index);
}

void xl_rocksdb_sst_metadata_close(void *file)
{
    rocksdb_sst_file_metadata_destroy(file);
}

uint64_t xl_rocksdb_sst_metadata_size(void *file)
{
    return rocksdb_sst_file_metadata_get_size(file);
}

void *xl_rocksdb_sst_metadata_name(void *file)
{
    return rocksdb_sst_file_metadata_get_relative_filename(file);
}

void *xl_rocksdb_sst_metadata_directory(void *file)
{
    char *path = rocksdb_sst_file_metadata_get_directory(file);
#ifdef _WIN32
    if (!path) return NULL;
    char *decoded = convert_text(path, file_code_page(), CP_UTF8);
    rocksdb_free(path);
    return decoded;
#else
    return path;
#endif
}

void xl_rocksdb_sst_directory_free(void *path)
{
#ifdef _WIN32
    free(path);
#else
    rocksdb_free(path);
#endif
}

void xl_rocksdb_sst_metadata_key(void *file, int largest, void **data, size_t *length)
{
    *data = largest ? rocksdb_sst_file_metadata_get_largestkey(file, length)
                    : rocksdb_sst_file_metadata_get_smallestkey(file, length);
}
