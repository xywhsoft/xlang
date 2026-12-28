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

API void *xl_mongo_default_database(void *handle)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    const mongoc_uri_t *uri = mongoc_client_get_uri(c->client);
    if (!uri || !mongoc_uri_get_database(uri)) return NULL;
    MongoConnection *scope = new_scope(c);
    if (!scope) return NULL;
    scope->database = mongoc_client_get_default_database(c->client);
    return finish_scope(c, scope);
}

API void *xl_mongo_database(void *handle, const char *name)
{
    MongoConnection *c = handle;
    MongoConnection *scope = new_scope(c);
    if (!scope) return NULL;
    scope->database = mongoc_client_get_database(c->client, name);
    return finish_scope(c, scope);
}

/* The database user helpers always call command_simple and cannot carry
 * session options. Refuse the operation before contacting the server. */
static bool user_operation_ready(MongoConnection *c)
{
    mongo_clear(c);
    if (!c->session) return true;
    mongo_report(c, "Database user operations cannot carry a MongoDB session");
    return false;
}

static bool user_roles_array(const bson_t *roles)
{
    if (!roles) return true;
    bson_iter_t entry;
    if (!bson_iter_init(&entry, roles)) return false;
    uint32_t index = 0;
    while (bson_iter_next(&entry)) {
        char buffer[16];
        const char *key;
        bson_uint32_to_string(index++, &key, buffer, sizeof buffer);
        if (strcmp(bson_iter_key(&entry), key)) return false;
    }
    return true;
}

API void xl_mongo_add_user(void *handle, const char *name, const char *password, void *roles, void *data)
{
    MongoConnection *c = handle;
    if (!user_operation_ready(c)) return;
    /* 2.5.10 passes the password directly to BSON_APPEND_UTF8 (strlen). */
    if (!name || !password || !user_roles_array(roles)) {
        mongo_report(c, "Expected a user name, password and optional BSON array of roles");
        return;
    }
    if (!mongoc_database_add_user(c->database, name, password, roles, data, &c->error) && !c->error.code)
        mongo_report(c, "Unable to create MongoDB user");
}

API void xl_mongo_remove_user(void *handle, const char *name)
{
    MongoConnection *c = handle;
    if (!user_operation_ready(c)) return;
    if (!mongoc_database_remove_user(c->database, name, &c->error) && !c->error.code)
        mongo_report(c, "Unable to remove MongoDB user");
}

API void xl_mongo_remove_all_users(void *handle)
{
    MongoConnection *c = handle;
    if (!user_operation_ready(c)) return;
    if (!mongoc_database_remove_all_users(c->database, &c->error) && !c->error.code)
        mongo_report(c, "Unable to remove MongoDB users");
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

// Both collections belong to the GridFS handle. Hand xlang its own copy.
void *mongo_copy_grid_collection(MongoConnection *owner, mongoc_collection_t *borrowed)
{
    MongoConnection *scope = new_scope(owner);
    if (!scope) return NULL;
    scope->collection = mongoc_collection_copy(borrowed);
    return finish_scope(owner, scope);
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

API void *xl_mongo_database_names(void *handle, const char *options)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    bson_t *opts = mongo_options(c, options);
    if (!opts) return NULL;
    // The legacy no-options function dispatches with NULL. Keep session
    // fields and non-empty filters on the explicit options path.
    char **names = mongoc_client_get_database_names_with_opts(c->client, bson_empty(opts) ? NULL : opts, &c->error);
    bson_destroy(opts);
    if (!names && !c->error.code) mongo_report(c, "Unable to list MongoDB database names");
    return names;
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

/* These three SDK entries have no session or reply parameter. Never let a
 * write silently escape its caller's session, even outside a transaction. */
static bool flag_write_ready(MongoConnection *c, unsigned flags, unsigned allowed,
                             const mongoc_write_concern_t *wc)
{
    mongo_clear(c);
    if (c->session)
        mongo_report(c, "Flag-based writes cannot carry a MongoDB session");
    else if (flags & ~allowed)
        mongo_report(c, "Unsupported MongoDB write flags");
    else if (wc && !mongoc_write_concern_is_valid(wc))
        mongo_report(c, "Invalid MongoDB write concern");
    else
        return true;
    return false;
}

static void finish_flag_write(MongoConnection *c, bool ok)
{
    if (!ok && !c->error.code) mongo_report(c, "MongoDB write failed without a driver code");
}

API void xl_mongo_insert_flags(void *handle, unsigned flags, void *document, void *policy)
{
    MongoConnection *c = handle;
    const mongoc_write_concern_t *wc = mongo_policy_write(policy);
    if (!flag_write_ready(c, flags, MONGOC_INSERT_CONTINUE_ON_ERROR | MONGOC_INSERT_NO_VALIDATE, wc)) return;
    finish_flag_write(c, mongoc_collection_insert(c->collection, (mongoc_insert_flags_t)flags,
                                                   document, wc, &c->error));
}

API void xl_mongo_update_flags(void *handle, unsigned flags, void *selector, void *update, void *policy)
{
    MongoConnection *c = handle;
    const mongoc_write_concern_t *wc = mongo_policy_write(policy);
    const unsigned allowed = MONGOC_UPDATE_UPSERT | MONGOC_UPDATE_MULTI_UPDATE | MONGOC_UPDATE_NO_VALIDATE;
    if (!flag_write_ready(c, flags, allowed, wc)) return;
    finish_flag_write(c, mongoc_collection_update(c->collection, (mongoc_update_flags_t)flags,
                                                   selector, update, wc, &c->error));
}

API void xl_mongo_remove_flags(void *handle, unsigned flags, void *selector, void *policy)
{
    MongoConnection *c = handle;
    const mongoc_write_concern_t *wc = mongo_policy_write(policy);
    if (!flag_write_ready(c, flags, MONGOC_REMOVE_SINGLE_REMOVE, wc)) return;
    finish_flag_write(c, mongoc_collection_remove(c->collection, (mongoc_remove_flags_t)flags,
                                                   selector, wc, &c->error));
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
