#include "mongodb_internal.h"

/* Allocate before issuing createCollection so allocation failure cannot leave
 * an unexpected server-side collection. A scope borrows the session and
 * retains its actual owner directly. It never borrows the parent's policy. */
static MongoConnection *new_scope(MongoConnection *source)
{
    mongo_clear(source);
    MongoConnection *scope = calloc(1, sizeof(*scope));
    if (!scope) mongo_report(source, "Unable to allocate MongoDB namespace");
    return scope;
}

static MongoConnection *finish_scope(MongoConnection *source, MongoConnection *scope)
{
    if (!scope->database && !scope->collection) {
        free(scope);
        if (!source->error.code) mongo_report(source, "Unable to open MongoDB namespace");
        return NULL;
    }
    scope->references = 1;
    scope->parent = (source->database || source->collection) ? source->parent : source;
    ++scope->parent->references;
    scope->client = source->client;
    scope->session = source->session;
    return scope;
}

API void *xl_mongo_database(void *handle, const char *name)
{
    MongoConnection *c = handle;
    MongoConnection *scope = new_scope(c);
    if (!scope) return NULL;
    scope->database = mongoc_client_get_database(c->client, name);
    return finish_scope(c, scope);
}

API void *xl_mongo_collection(void *handle, const char *name, bool create, const char *options)
{
    MongoConnection *c = handle;
    MongoConnection *scope = new_scope(c);
    if (!scope) return NULL;
    if (create) {
        bson_t *opts = mongo_options(c, options);
        if (opts) {
            scope->collection = mongoc_database_create_collection(c->database, name, opts, &c->error);
            bson_destroy(opts);
        }
    } else {
        scope->collection = mongoc_database_get_collection(c->database, name);
    }
    return finish_scope(c, scope);
}

API void *xl_mongo_scope_copy(void *handle)
{
    MongoConnection *c = handle;
    MongoConnection *scope = new_scope(c);
    if (!scope) return NULL;
    if (c->database) scope->database = mongoc_database_copy(c->database);
    else if (c->collection) scope->collection = mongoc_collection_copy(c->collection);
    return finish_scope(c, scope);
}

API const char *xl_mongo_scope_name(void *handle)
{
    MongoConnection *c = handle;
    if (c->database) return mongoc_database_get_name(c->database);
    return mongoc_collection_get_name(c->collection);
}

/* The driver treats raw, read, write and read-write commands differently.
 * In particular the raw call does not attach the configured concerns. */
API void *xl_mongo_scope_command(void *handle, int mode, const char *text, const char *options)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    if (mode == 4 && c->session) {
        mongo_report(c, "Use command with a session");
        return NULL;
    }
    bson_t *command = mongo_parse(c, text);
    if (!command) return NULL;
    bson_t *opts = mongo_options(c, options);
    if (!opts) {
        bson_destroy(command);
        return NULL;
    }
    bson_t reply = BSON_INITIALIZER;
    bool ok = false;
    if (c->database) {
        mongoc_database_t *db = c->database;
        switch (mode) {
        case 4: ok = mongoc_database_command_simple(db, command, NULL, &reply, &c->error); break;
        case 0: ok = mongoc_database_command_with_opts(db, command, NULL, opts, &reply, &c->error); break;
        case 1: ok = mongoc_database_read_command_with_opts(db, command, NULL, opts, &reply, &c->error); break;
        case 2: ok = mongoc_database_write_command_with_opts(db, command, opts, &reply, &c->error); break;
        case 3: ok = mongoc_database_read_write_command_with_opts(db, command, NULL, opts, &reply, &c->error); break;
        }
    } else {
        mongoc_collection_t *coll = c->collection;
        switch (mode) {
        case 4: ok = mongoc_collection_command_simple(coll, command, NULL, &reply, &c->error); break;
        case 0: ok = mongoc_collection_command_with_opts(coll, command, NULL, opts, &reply, &c->error); break;
        case 1: ok = mongoc_collection_read_command_with_opts(coll, command, NULL, opts, &reply, &c->error); break;
        case 2: ok = mongoc_collection_write_command_with_opts(coll, command, opts, &reply, &c->error); break;
        case 3: ok = mongoc_collection_read_write_command_with_opts(coll, command, NULL, opts, &reply, &c->error); break;
        }
    }
    void *json = mongo_result(c, ok, &reply);
    bson_destroy(&reply);
    bson_destroy(opts);
    bson_destroy(command);
    return json;
}

API int xl_mongo_scope_drop(void *handle, const char *options)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    bson_t *opts = mongo_options(c, options);
    if (!opts) return 0;
    bool ok;
    if (bson_empty(opts)) {
        ok = c->database ? mongoc_database_drop(c->database, &c->error)
                         : mongoc_collection_drop(c->collection, &c->error);
    } else {
        ok = c->database ? mongoc_database_drop_with_opts(c->database, opts, &c->error)
                         : mongoc_collection_drop_with_opts(c->collection, opts, &c->error);
    }
    bson_destroy(opts);
    if (!ok && !c->error.code) mongo_report(c, "Unable to drop MongoDB namespace");
    return ok;
}

API int xl_mongo_has_collection(void *handle, const char *name)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    if (c->session) {
        mongo_report(c, "Use listCollections with a session");
        return -1;
    }
    bool found = mongoc_database_has_collection(c->database, name, &c->error);
    return c->error.code ? -1 : (int)found;
}

API void *xl_mongo_collection_names(void *handle, const char *options)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    bson_t *opts = mongo_options(c, options);
    if (!opts) return NULL;
    char **names = mongoc_database_get_collection_names_with_opts(c->database, opts, &c->error);
    bson_destroy(opts);
    if (!names && !c->error.code) mongo_report(c, "Unable to list MongoDB collection names");
    return names;
}

/* Iterate until the driver's trailing NULL. Only the original vector is freed. */
API const char *xl_mongo_collection_name_at(void *names, int64_t index)
{
    return ((char **)names)[index];
}

API void xl_mongo_collection_names_free(void *names)
{
    bson_strfreev(names);
}

API void *xl_mongo_index_name(void *keys)
{
    return mongoc_collection_keys_to_index_string(keys);
}

static mongoc_index_model_t *parse_model(bson_iter_t *source)
{
    bson_iter_t field;
    if (!BSON_ITER_HOLDS_DOCUMENT(source) || !bson_iter_recurse(source, &field)) return NULL;
    bson_t keys;
    bson_t options = BSON_INITIALIZER;
    bool found = false;
    bool valid = true;
    while (valid && bson_iter_next(&field)) {
        if (strcmp(bson_iter_key(&field), "key")) {
            valid = bson_append_iter(&options, NULL, 0, &field);
        } else if (!found && BSON_ITER_HOLDS_DOCUMENT(&field)) {
            const uint8_t *data;
            uint32_t length;
            bson_iter_document(&field, &length, &data);
            found = bson_init_static(&keys, data, length);
            valid = found && !bson_empty(&keys);
        } else {
            valid = false;
        }
    }
    mongoc_index_model_t *model = valid && found ? mongoc_index_model_new(&keys, &options) : NULL;
    if (found) bson_destroy(&keys);
    bson_destroy(&options);
    return model;
}

API void *xl_mongo_create_indexes(void *handle, const char *text, const char *options)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    bson_t *array = mongo_parse(c, text);
    if (!array) return NULL;
    size_t count = bson_count_keys(array);
    size_t used = 0;
    mongoc_index_model_t **models = NULL;
    bson_t *opts = NULL;
    void *json = NULL;
    if (!count || text[strspn(text, " \t\r\n")] != '[') {
        mongo_report(c, "createIndexes expects a non-empty JSON array");
        goto cleanup;
    }
    opts = mongo_options(c, options);
    if (!opts) goto cleanup;
    models = calloc(count, sizeof(*models));
    if (!models) {
        mongo_report(c, "Unable to allocate MongoDB index models");
        goto cleanup;
    }
    bson_iter_t iter;
    if (bson_iter_init(&iter, array)) {
        while (used < count && bson_iter_next(&iter)) {
            models[used] = parse_model(&iter);
            if (!models[used]) break;
            ++used;
        }
    }
    if (used == count) {
        bson_t reply = BSON_INITIALIZER;
        bool ok = mongoc_collection_create_indexes_with_opts(c->collection, models, count, opts, &reply, &c->error);
        json = mongo_result(c, ok, &reply);
        bson_destroy(&reply);
    } else {
        mongo_report(c, "Each MongoDB index needs one non-empty key document");
    }
cleanup:
    while (used) mongoc_index_model_destroy(models[--used]);
    free(models);
    bson_destroy(opts);
    bson_destroy(array);
    return json;
}

API int xl_mongo_drop_index(void *handle, const char *name, const char *options)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    bson_t *opts = mongo_options(c, options);
    if (!opts) return 0;
    bool ok = bson_empty(opts) ? mongoc_collection_drop_index(c->collection, name, &c->error)
                               : mongoc_collection_drop_index_with_opts(c->collection, name, opts, &c->error);
    bson_destroy(opts);
    if (!ok && !c->error.code) mongo_report(c, "Unable to drop MongoDB index");
    return ok;
}

API int xl_mongo_rename(void *handle, const char *db, const char *name, bool replace, const char *options)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    bson_t *opts = mongo_options(c, options);
    if (!opts) return 0;
    bool ok = bson_empty(opts) ? mongoc_collection_rename(c->collection, db, name, replace, &c->error)
                               : mongoc_collection_rename_with_opts(c->collection, db, name, replace, opts, &c->error);
    bson_destroy(opts);
    if (!ok && !c->error.code) mongo_report(c, "Unable to rename MongoDB collection");
    return ok;
}
