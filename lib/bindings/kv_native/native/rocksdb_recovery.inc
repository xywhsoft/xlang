#include "../include/rocksdb_recovery_abi.h"

typedef struct {
    rocksdb_env_t *env;
    atomic_size_t references;
} XlRocksEnvironment;

typedef struct {
    rocksdb_backup_engine_options_t *options;
    XlRocksEnvironment *storage;
} XlRocksBackupOptions;

typedef struct {
    rocksdb_backup_engine_t *engine;
    XlRocksEnvironment *storage;
    XlRocksEnvironment *source;
} XlRocksBackup;

typedef struct {
    rocksdb_checkpoint_t *checkpoint;
    XlKvDatabase *database;
} XlRocksCheckpoint;

/* No allocation on the successful path. Keep native and converted strings
 * paired with their respective deallocators until xlang copies the message. */
static char rocks_no_memory;
static char indexed_invalid_width;

static void *rocks_status(XlKvStatus status)
{
    if (!status_error(&status)) return NULL;
    XlKvStatus *copy = malloc(sizeof(*copy));
    if (!copy) {
        dispose_status(&status);
        return &rocks_no_memory;
    }
    *copy = status;
    return copy;
}

static void *rocks_io_status(char *error)
{
    if (!error) return NULL;
    XlKvStatus status = {.error = error};
#ifdef _WIN32
    finish_path((XlKvPath){.code_page = file_code_page()}, &status);
#endif
    return rocks_status(status);
}

const char *xl_rocksdb_status_message(void *status)
{
    if (status == &indexed_invalid_width) return "Invalid RocksDB indexed batch timestamp widths";
    return status == &rocks_no_memory ? "Unable to allocate RocksDB resources" : status_error(status);
}

void xl_rocksdb_status_dispose(void *status)
{
    if (!status || status == &rocks_no_memory || status == &indexed_invalid_width) return;
    dispose_status(status);
    free(status);
}

void *xl_rocksdb_environment_create(int memory)
{
    XlRocksEnvironment *owner = malloc(sizeof(*owner));
    if (!owner) return NULL;
    owner->env = memory ? rocksdb_create_mem_env() : rocksdb_create_default_env();
    if (!owner->env) {
        free(owner);
        return NULL;
    }
    atomic_init(&owner->references, 1);
    return owner;
}

static XlRocksEnvironment *retain_rocks_environment(XlRocksEnvironment *owner)
{
    if (owner) atomic_fetch_add_explicit(&owner->references, 1, memory_order_relaxed);
    return owner;
}

void xl_rocksdb_environment_close(void *handle)
{
    XlRocksEnvironment *owner = handle;
    if (!owner || atomic_fetch_sub_explicit(&owner->references, 1, memory_order_acq_rel) != 1) return;
    rocksdb_env_destroy(owner->env);
    free(owner);
}

rocksdb_env_t *xl_rocksdb_environment_native(void *handle)
{
    return ((XlRocksEnvironment *)handle)->env;
}

void xl_rocksdb_backup_options_close(void *handle)
{
    XlRocksBackupOptions *settings = handle;
    if (!settings) return;
    if (settings->options) rocksdb_backup_engine_options_destroy(settings->options);
    xl_rocksdb_environment_close(settings->storage);
    free(settings);
}

void xl_rocksdb_backup_options_create(const char *directory, void **out, void **failure)
{
    XlRocksBackupOptions *settings = calloc(1, sizeof(*settings));
    *out = NULL;
    *failure = NULL;
    if (!settings) return;
    XlKvStatus status = {0};
    XlKvPath path = prepare_path(directory, &status);
    if (path.text) settings->options = rocksdb_backup_engine_options_create(path.text);
    finish_path(path, &status);
    *failure = rocks_status(status);
    if (!settings->options) {
        xl_rocksdb_backup_options_close(settings);
        return;
    }
    *out = settings;
}

rocksdb_backup_engine_options_t *xl_rocksdb_backup_options_native(void *handle)
{
    return ((XlRocksBackupOptions *)handle)->options;
}

void *xl_rocksdb_backup_directory(void *handle, const char *directory)
{
    XlKvStatus status = {0};
    XlKvPath path = prepare_path(directory, &status);
    if (path.text) rocksdb_backup_engine_options_set_backup_dir(xl_rocksdb_backup_options_native(handle), path.text);
    finish_path(path, &status);
    return rocks_status(status);
}

void xl_rocksdb_backup_environment(void *handle, void *environment)
{
    XlRocksBackupOptions *settings = handle;
    XlRocksEnvironment *owner = retain_rocks_environment(environment);
    rocksdb_backup_engine_options_set_env(settings->options, owner ? owner->env : NULL);
    xl_rocksdb_environment_close(settings->storage);
    settings->storage = owner;
}

void xl_rocksdb_backup_close(void *handle)
{
    XlRocksBackup *owner = handle;
    if (!owner) return;
    if (owner->engine) rocksdb_backup_engine_close(owner->engine);
    xl_rocksdb_environment_close(owner->storage);
    xl_rocksdb_environment_close(owner->source);
    free(owner);
}

void xl_rocksdb_backup_open(const char *directory, void **out, void **failure)
{
    XlRocksBackup *owner = calloc(1, sizeof(*owner));
    *out = NULL;
    *failure = NULL;
    if (!owner) return;
    rocksdb_options_t *options = rocksdb_options_create();
    XlKvStatus status = {0};
    XlKvPath path = prepare_path(directory, &status);
    if (options && path.text) owner->engine = rocksdb_backup_engine_open(options, path.text, &status.error);
    finish_path(path, &status);
    if (options) rocksdb_options_destroy(options);
    *failure = rocks_status(status);
    if (*failure || !owner->engine) {
        xl_rocksdb_backup_close(owner);
        return;
    }
    *out = owner;
}

void xl_rocksdb_backup_configured(void *handle, void *source, void **out, void **failure)
{
    XlRocksBackupOptions *settings = handle;
    XlRocksBackup *owner = calloc(1, sizeof(*owner));
    *out = NULL;
    *failure = NULL;
    if (!owner) return;
    owner->storage = retain_rocks_environment(settings->storage);
    owner->source = source ? retain_rocks_environment(source) : xl_rocksdb_environment_create(0);
    XlKvStatus status = {0};
    if (owner->source) {
        owner->engine = rocksdb_backup_engine_open_opts(settings->options, owner->source->env, &status.error);
    }
    *failure = rocks_io_status(status.error);
    if (*failure || !owner->engine) {
        xl_rocksdb_backup_close(owner);
        return;
    }
    *out = owner;
}

void *xl_rocksdb_backup_create(void *handle, void *database, int flush)
{
    XlRocksBackup *owner = handle;
    XlKvDatabase *db = database;
    char *err = NULL;
    if (flush) rocksdb_backup_engine_create_new_backup_flush(owner->engine, db->database, 1, &err);
    else rocksdb_backup_engine_create_new_backup(owner->engine, db->database, &err);
    return rocks_io_status(err);
}

void *xl_rocksdb_backup_verify(void *handle, uint32_t id)
{
    char *err = NULL;
    rocksdb_backup_engine_verify_backup(((XlRocksBackup *)handle)->engine, id, &err);
    return rocks_io_status(err);
}

void *xl_rocksdb_backup_purge(void *handle, uint32_t keep)
{
    char *err = NULL;
    rocksdb_backup_engine_purge_old_backups(((XlRocksBackup *)handle)->engine, keep, &err);
    return rocks_io_status(err);
}

void *xl_rocksdb_backup_info(void *handle)
{
    return (void *)rocksdb_backup_engine_get_backup_info(((XlRocksBackup *)handle)->engine);
}

int xl_rocksdb_backup_count(void *info)
{
    return rocksdb_backup_engine_info_count(info);
}

void xl_rocksdb_backup_entry(void *info, int index, uint32_t *id, int64_t *timestamp,
                             uint64_t *size, uint32_t *file_count)
{
    *id = rocksdb_backup_engine_info_backup_id(info, index);
    *timestamp = rocksdb_backup_engine_info_timestamp(info, index);
    *size = rocksdb_backup_engine_info_size(info, index);
    *file_count = rocksdb_backup_engine_info_number_files(info, index);
}

void xl_rocksdb_backup_info_close(void *info)
{
    rocksdb_backup_engine_info_destroy(info);
}

void *xl_rocksdb_backup_restore(void *handle, const char *directory, const char *wal_directory,
                              int latest, uint32_t id, int keep_logs)
{
    XlRocksBackup *owner = handle;
    XlKvStatus status = {0};
    XlKvPath db = prepare_path(directory, &status);
    XlKvPath wal = prepare_path(wal_directory, &status);
    if (db.text && wal.text) {
        rocksdb_restore_options_t *options = rocksdb_restore_options_create();
        if (!options) {
            finish_path(wal, &status);
            finish_path(db, &status);
            return &rocks_no_memory;
        }
        rocksdb_restore_options_set_keep_log_files(options, keep_logs);
        if (latest) {
            rocksdb_backup_engine_restore_db_from_latest_backup(owner->engine, db.text, wal.text, options,
                                                               &status.error);
        } else {
            rocksdb_backup_engine_restore_db_from_backup(owner->engine, db.text, wal.text, options, id,
                                                        &status.error);
        }
        rocksdb_restore_options_destroy(options);
    }
#ifdef _WIN32
    free(wal.local_path);
#endif
    finish_path(db, &status);
    return rocks_status(status);
}

void xl_rocksdb_checkpoint_open(void *database, void **out, void **failure)
{
    XlKvDatabase *db = database;
    XlRocksCheckpoint *owner = malloc(sizeof(*owner));
    *out = NULL;
    *failure = NULL;
    if (!owner) return;
    char *err = NULL;
    if (db->transaction_db)
        owner->checkpoint = rocksdb_transactiondb_checkpoint_object_create(db->transaction_db, &err);
    else if (db->optimistic_db)
        owner->checkpoint = rocksdb_optimistictransactiondb_checkpoint_object_create(db->optimistic_db, &err);
    else owner->checkpoint = rocksdb_checkpoint_object_create(db->database, &err);
    if (!owner->checkpoint || err) {
        if (owner->checkpoint) rocksdb_checkpoint_object_destroy(owner->checkpoint);
        free(owner);
        *failure = err;
        return;
    }
    owner->database = db;
    retain_rocks_database(db);
    *out = owner;
}

void *xl_rocksdb_checkpoint_save(void *handle, const char *directory, uint64_t threshold)
{
    XlRocksCheckpoint *owner = handle;
    XlKvStatus status = {0};
    XlKvPath path = prepare_path(directory, &status);
    if (path.text) rocksdb_checkpoint_create(owner->checkpoint, path.text, threshold, &status.error);
    finish_path(path, &status);
    return rocks_status(status);
}

void xl_rocksdb_checkpoint_close(void *handle)
{
    XlRocksCheckpoint *owner = handle;
    if (!owner) return;
    rocksdb_checkpoint_object_destroy(owner->checkpoint);
    xl_rocksdb_close(owner->database);
    free(owner);
}

uint64_t xl_rocksdb_latest_sequence(void *handle)
{
    return rocksdb_get_latest_sequence_number(((XlKvDatabase *)handle)->database);
}

void *xl_rocksdb_create_dir(rocksdb_env_t *env, const char *path)
{
    XlKvStatus status = {0};
    XlKvPath native = prepare_path(path, &status);
    if (native.text) rocksdb_create_dir_if_missing(env, native.text, &status.error);
    finish_path(native, &status);
    return rocks_status(status);
}

static void *manage_rocks_database(const char *path, const rocksdb_options_t *settings,
                                   void (*operation)(const rocksdb_options_t *, const char *, char **))
{
    XlKvStatus status = {0};
    XlKvPath native = prepare_path(path, &status);
    if (native.text) operation(settings, native.text, &status.error);
    finish_path(native, &status);
    return rocks_status(status);
}

void *xl_rocksdb_repair(const char *path, rocksdb_options_t *settings)
{
    return manage_rocks_database(path, settings, rocksdb_repair_db);
}

void *xl_rocksdb_destroy_db(const char *path, rocksdb_options_t *settings)
{
    return manage_rocks_database(path, settings, rocksdb_destroy_db);
}

void *xl_rocksdb_flush_with(void *database, void *family, rocksdb_flushoptions_t *opts)
{
    XlKvDatabase *db = database;
    XlRocksFamily *column = family;
    XlKvStatus status = {0};
    if (db->transaction_db) {
        if (column) rocksdb_transactiondb_flush_cf(db->transaction_db, opts, column->native, &status.error);
        else rocksdb_transactiondb_flush(db->transaction_db, opts, &status.error);
    } else if (column) rocksdb_flush_cf(db->database, opts, column->native, &status.error);
    else rocksdb_flush(db->database, opts, &status.error);
    return rocks_status(status);
}

void *xl_rocksdb_flush(void *database, void *family, int wait)
{
    rocksdb_flushoptions_t *opts = rocksdb_flushoptions_create();
    if (!opts) return &rocks_no_memory;
    rocksdb_flushoptions_set_wait(opts, wait != 0);
    void *status = xl_rocksdb_flush_with(database, family, opts);
    rocksdb_flushoptions_destroy(opts);
    return status;
}

void *xl_rocksdb_flush_wal(void *handle, int sync)
{
    char *err = NULL;
    XlKvDatabase *db = handle;
    if (db->transaction_db) rocksdb_transactiondb_flush_wal(db->transaction_db, sync != 0, &err);
    else rocksdb_flush_wal(db->database, sync != 0, &err);
    return rocks_io_status(err);
}
