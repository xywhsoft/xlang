#include "kv_binding.h"

#include <stdlib.h>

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
} XlKvDatabase;

typedef struct {
    char *data;
    size_t length;
    char *error;
} XlKvResult;

void *XL_KV(open)(const char *path, int create, int exclusive, int sync)
{
    XlKvDatabase *database = calloc(1, sizeof(*database));
    if (!database) return NULL;
    ENGINE(options_t) *options = ENGINE(options_create)();
    if (options) {
        ENGINE(options_set_create_if_missing)(options, create != 0);
        ENGINE(options_set_error_if_exists)(options, exclusive != 0);
        database->database = ENGINE(open)(options, path, &database->error);
        ENGINE(options_destroy)(options);
    }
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
    return database && database->error ? database->error : "Unable to allocate database options";
}

void XL_KV(close)(void *handle)
{
    XlKvDatabase *database = handle;
    if (!database) return;
    if (database->database) ENGINE(close)(database->database);
    if (database->read_options) ENGINE(readoptions_destroy)(database->read_options);
    if (database->write_options) ENGINE(writeoptions_destroy)(database->write_options);
    if (database->error) ENGINE(free)(database->error);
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

void *XL_KV(get)(void *handle, const char *key, size_t key_size)
{
    XlKvDatabase *database = handle;
    XlKvResult *result = calloc(1, sizeof(*result));
    if (!result) return NULL;
    result->data = ENGINE(get)(database->database, database->read_options, key ? key : "", key_size,
                               &result->length, &result->error);
    return result;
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
