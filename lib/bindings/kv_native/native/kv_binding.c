#include "kv_binding.h"

#include <stdlib.h>
#ifndef XL_KV_ROCKSDB
#include <stdatomic.h>
#include <string.h>
#endif
#ifdef _WIN32
#include <windows.h>
#endif

#if defined(XL_KV_ROCKSDB)
#include <rocksdb/c.h>
#define ENGINE(name) XL_KV_JOIN(rocksdb_, name)
typedef rocksdb_t Database;
#else
#include <leveldb/c.h>
#define ENGINE(name) XL_KV_JOIN(leveldb_, name)
typedef leveldb_t Database;
#endif

typedef struct {
    Database *database;
    ENGINE(readoptions_t) *read_options;
    ENGINE(writeoptions_t) *write_options;
    char *error;
#ifndef XL_KV_ROCKSDB
    atomic_size_t references;
#endif
#ifdef _WIN32
    const char *binding_error;
    char *error_utf8;
#endif
} XlKvDatabase;

typedef struct {
    char *data;
    size_t length;
    char *error;
} XlKvResult;

#ifdef _WIN32
static char *convert_text(const char *text, UINT input_code_page, UINT output_code_page)
{
    int wide_length = MultiByteToWideChar(input_code_page, MB_ERR_INVALID_CHARS, text, -1, NULL, 0);
    if (!wide_length) return NULL;
    WCHAR *wide = malloc((size_t)wide_length * sizeof(*wide));
    if (!wide) return NULL;
    char *result = NULL;
    if (MultiByteToWideChar(input_code_page, MB_ERR_INVALID_CHARS, text, -1, wide, wide_length)) {
        BOOL substituted = FALSE;
        BOOL *used_default = output_code_page == CP_UTF8 ? NULL : &substituted;
        DWORD flags = output_code_page == CP_UTF8 ? WC_ERR_INVALID_CHARS : WC_NO_BEST_FIT_CHARS;
        int result_length = WideCharToMultiByte(output_code_page, flags, wide, -1, NULL, 0, NULL, used_default);
        if (result_length && !substituted) {
            result = malloc((size_t)result_length);
            if (result && (!WideCharToMultiByte(output_code_page, flags, wide, -1, result, result_length,
                                                 NULL, used_default) || substituted)) {
                free(result);
                result = NULL;
            }
        }
    }
    free(wide);
    return result;
}
#endif

void *XL_KV(open)(const char *path, int create, int exclusive, int sync)
{
    XlKvDatabase *database = calloc(1, sizeof(*database));
    if (!database) return NULL;
#ifndef XL_KV_ROCKSDB
    atomic_init(&database->references, 1);
#endif
#ifdef _WIN32
    UINT code_page = AreFileApisANSI() ? GetACP() : GetOEMCP();
    char *local_path = NULL;
    if (code_page != CP_UTF8) {
        local_path = convert_text(path, CP_UTF8, code_page);
        if (!local_path) {
            database->binding_error = "Database path cannot be represented in the active Windows file code page";
            return database;
        }
        path = local_path;
    }
#endif
    ENGINE(options_t) *options = ENGINE(options_create)();
    if (options) {
        ENGINE(options_set_create_if_missing)(options, create != 0);
        ENGINE(options_set_error_if_exists)(options, exclusive != 0);
        database->database = ENGINE(open)(options, path, &database->error);
        ENGINE(options_destroy)(options);
    }
#ifdef _WIN32
    free(local_path);
    if (database->error && code_page != CP_UTF8) {
        database->error_utf8 = convert_text(database->error, code_page, CP_UTF8);
        if (!database->error_utf8) database->binding_error = "Unable to decode the database open error";
    }
#endif
    if (database->database) {
        database->read_options = ENGINE(readoptions_create)();
        database->write_options = ENGINE(writeoptions_create)();
        if (database->write_options) {
            ENGINE(writeoptions_set_sync)(database->write_options, sync != 0);
        }
    }
    return database;
}

int XL_KV(valid)(void *handle)
{
    XlKvDatabase *database = handle;
    return database && database->database && database->read_options && database->write_options;
}

const char *XL_KV(open_error)(void *handle)
{
    XlKvDatabase *database = handle;
#ifdef _WIN32
    if (database && database->binding_error) return database->binding_error;
    if (database && database->error_utf8) return database->error_utf8;
#endif
    return database && database->error ? database->error : "Unable to allocate database options";
}

void XL_KV(close)(void *handle)
{
    XlKvDatabase *database = handle;
    if (!database) return;
#ifndef XL_KV_ROCKSDB
    if (atomic_fetch_sub_explicit(&database->references, 1, memory_order_acq_rel) != 1)
        return;
#endif
    if (database->database) ENGINE(close)(database->database);
    if (database->read_options) ENGINE(readoptions_destroy)(database->read_options);
    if (database->write_options) ENGINE(writeoptions_destroy)(database->write_options);
    if (database->error) ENGINE(free)(database->error);
#ifdef _WIN32
    free(database->error_utf8);
#endif
    free(database);
}

void *XL_KV(put)(void *handle, const char *key, size_t key_size,
                 const char *value, size_t value_size)
{
    XlKvDatabase *database = handle;
    char *error = NULL;
    ENGINE(put)(database->database, database->write_options, key ? key : "", key_size,
                value ? value : "", value_size, &error);
    return error;
}

void *XL_KV(remove)(void *handle, const char *key, size_t key_size)
{
    XlKvDatabase *database = handle;
    char *error = NULL;
    ENGINE(delete)(database->database, database->write_options, key ? key : "", key_size, &error);
    return error;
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

#ifndef XL_KV_ROCKSDB
typedef struct {
    XlKvDatabase *database;
    const leveldb_snapshot_t *snapshot;
    leveldb_readoptions_t *options;
} XlLevelSnapshot;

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
    char *error = NULL;
    leveldb_write(database->database, database->write_options, batch, &error);
    return error;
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
    atomic_fetch_add_explicit(&database->references, 1, memory_order_relaxed);
    return snapshot;
}

void XL_KV(snapshot_destroy)(void *handle)
{
    XlLevelSnapshot *snapshot = handle;
    if (!snapshot) return;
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
#endif
