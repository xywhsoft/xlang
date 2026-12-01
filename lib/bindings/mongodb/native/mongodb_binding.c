#ifndef _WIN32
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#else
#include <winsock2.h>
#include <windows.h>
#endif

#include <bson/bson.h>
#include <mongoc/mongoc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) && defined(XL_SERVICE_BUILD_DLL)
#define API __declspec(dllexport)
#else
#define API
#endif

typedef struct {
    mongoc_client_t *client;
    bson_error_t error;
} MongoConnection;

static int process_driver_ready;

/* libmongoc cannot be reinitialized after cleanup. Keep this provider and its
 * dependencies resident across embedded xlang module retirement. */
#ifdef _WIN32
static INIT_ONCE init_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK initialize(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
    (void)once;
    (void)parameter;
    (void)context;
    HMODULE module;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            (LPCSTR)&process_driver_ready, &module)) return TRUE;
    if (atexit(mongoc_cleanup)) return TRUE;
    mongoc_init();
    process_driver_ready = 1;
    return TRUE;
}

static void ensure_process_driver(void)
{
    (void)InitOnceExecuteOnce(&init_once, initialize, NULL, NULL);
}
#else
static pthread_once_t init_once = PTHREAD_ONCE_INIT;
static void initialize(void)
{
    Dl_info info;
    if (!dladdr(&process_driver_ready, &info)) return;
    void *library = dlopen(info.dli_fname, RTLD_NOW | RTLD_LOCAL | RTLD_NODELETE);
    if (!library) return;
    dlclose(library);
    if (atexit(mongoc_cleanup)) return;
    mongoc_init();
    process_driver_ready = 1;
}

static void ensure_process_driver(void)
{
    (void)pthread_once(&init_once, initialize);
}
#endif

static void report(MongoConnection *connection, const char *message)
{
    connection->error.domain = 0;
    connection->error.code = 1;
    snprintf(connection->error.message, sizeof(connection->error.message), "%s", message);
}

API void *xl_mongo_open(const char *uri_text)
{
    MongoConnection *connection = calloc(1, sizeof(*connection));
    if (!connection) return NULL;
    ensure_process_driver();
    if (!process_driver_ready) {
        report(connection, "Unable to establish process-wide libmongoc lifetime");
        return connection;
    }
    mongoc_uri_t *uri = mongoc_uri_new_with_error(uri_text, &connection->error);
    if (!uri) return connection;
    connection->client = mongoc_client_new_from_uri_with_error(uri, &connection->error);
    mongoc_uri_destroy(uri);
    return connection;
}

API int xl_mongo_ready(void *handle)
{
    MongoConnection *connection = handle;
    return connection && connection->client;
}

API void xl_mongo_close(void *handle)
{
    MongoConnection *connection = handle;
    if (!connection) return;
    if (connection->client) mongoc_client_destroy(connection->client);
    free(connection);
}

API const char *xl_mongo_message(void *handle)
{
    MongoConnection *connection = handle;
    return connection ? connection->error.message : "Unable to allocate MongoDB connection";
}

API unsigned int xl_mongo_error_code(void *handle) { return ((MongoConnection *)handle)->error.code; }
API unsigned int xl_mongo_error_domain(void *handle) { return ((MongoConnection *)handle)->error.domain; }

static bson_t *parse_json(MongoConnection *connection, const char *text)
{
    connection->error = (bson_error_t){0};
    return bson_new_from_json((const uint8_t *)text, -1, &connection->error);
}

static void *json_reply(MongoConnection *connection, const bson_t *reply)
{
    char *json = bson_as_canonical_extended_json(reply, NULL);
    if (!json) report(connection, "Unable to encode MongoDB response as Extended JSON");
    return json;
}

API void *xl_mongo_command(void *handle, const char *database, const char *text)
{
    MongoConnection *connection = handle;
    bson_t *command = parse_json(connection, text);
    if (!command) return NULL;
    bson_t reply = BSON_INITIALIZER;
    bool ok = mongoc_client_command_simple(connection->client, database, command, NULL, &reply, &connection->error);
    void *json = ok ? json_reply(connection, &reply) : NULL;
    bson_destroy(&reply);
    bson_destroy(command);
    return json;
}

API void *xl_mongo_insert(void *handle, const char *database, const char *name, const char *text)
{
    MongoConnection *connection = handle;
    bson_t *document = parse_json(connection, text);
    if (!document) return NULL;
    mongoc_collection_t *collection = mongoc_client_get_collection(connection->client, database, name);
    if (!collection) {
        report(connection, "Unable to allocate MongoDB collection");
        bson_destroy(document);
        return NULL;
    }
    bson_t reply = BSON_INITIALIZER;
    bool ok = mongoc_collection_insert_one(collection, document, NULL, &reply, &connection->error);
    void *json = ok ? json_reply(connection, &reply) : NULL;
    bson_destroy(&reply);
    mongoc_collection_destroy(collection);
    bson_destroy(document);
    return json;
}

API void *xl_mongo_find(void *handle, const char *database, const char *name, const char *text)
{
    MongoConnection *connection = handle;
    bson_t *filter = parse_json(connection, text);
    if (!filter) return NULL;
    mongoc_collection_t *collection = mongoc_client_get_collection(connection->client, database, name);
    if (!collection) {
        report(connection, "Unable to allocate MongoDB collection");
        bson_destroy(filter);
        return NULL;
    }
    bson_t options = BSON_INITIALIZER;
    void *json = NULL;
    if (!BSON_APPEND_INT32(&options, "limit", 1)) {
        report(connection, "Unable to allocate MongoDB query options");
    } else {
        mongoc_cursor_t *cursor = mongoc_collection_find_with_opts(collection, filter, &options, NULL);
        if (cursor) {
            const bson_t *document;
            if (mongoc_cursor_next(cursor, &document)) {
                json = json_reply(connection, document);
            } else {
                (void)mongoc_cursor_error(cursor, &connection->error);
            }
            mongoc_cursor_destroy(cursor);
        } else {
            report(connection, "Unable to allocate MongoDB cursor");
        }
    }
    bson_destroy(&options);
    mongoc_collection_destroy(collection);
    bson_destroy(filter);
    return json;
}

API void xl_mongo_free(void *output) { bson_free(output); }
