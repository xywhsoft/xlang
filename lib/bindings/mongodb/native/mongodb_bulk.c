#include "mongodb_internal.h"

/* A client-level bulk write may span namespaces. The driver borrows both
 * client and session until the operation is destroyed. */
typedef struct {
    MongoConnection *owner;
    mongoc_bulkwrite_t *operation;
    mongoc_bulkwritereturn_t outcome;
    bson_error_t error;
    bool executed;
} MongoBulk;

static bool bulk_error(MongoBulk *bulk, const char *message)
{
    bson_set_error(&bulk->error, 0, 1, "%s", message);
    return false;
}

static void bulk_retain(MongoBulk *bulk, MongoConnection *client)
{
    ++client->references;
    bulk->owner = client;
    if (client->session) mongoc_bulkwrite_set_session(bulk->operation, client->session);
}

API void *xl_mongo_bulk_new(void *client)
{
    if (!mongo_initialize()) return NULL;
    MongoBulk *bulk = calloc(1, sizeof(*bulk));
    if (!bulk) return NULL;
    MongoConnection *c = client;
    bulk->operation = c ? mongoc_client_bulkwrite_new(c->client) : mongoc_bulkwrite_new();
    if (c) bulk_retain(bulk, c);
    return bulk;
}

API bool xl_mongo_bulk_bind(void *handle, void *client)
{
    MongoBulk *bulk = handle;
    MongoConnection *c = client;
    if (bulk->owner || bulk->executed || !c) return false;
    mongoc_bulkwrite_set_client(bulk->operation, c->client);
    bulk_retain(bulk, c);
    return true;
}

API bool xl_mongo_bulk_current(void *handle)
{
    MongoBulk *bulk = handle;
    return bulk && (!bulk->owner || mongo_connection_current(bulk->owner));
}

API void xl_mongo_bulk_close(void *handle)
{
    MongoBulk *bulk = handle;
    if (!bulk) return;
    mongoc_bulkwriteresult_destroy(bulk->outcome.res);
    mongoc_bulkwriteexception_destroy(bulk->outcome.exc);
    mongoc_bulkwrite_destroy(bulk->operation);
    xl_mongo_close(bulk->owner);
    free(bulk);
}

API const char *xl_mongo_bulk_message(void *handle)
{
    return ((MongoBulk *)handle)->error.message;
}

static bson_t *bulk_parse(MongoBulk *bulk, const char *text, bool allow_pipeline)
{
    const char first = text[strspn(text, " \r\n\t")];
    if (first != '{' && !(first == '[' && allow_pipeline)) {
        bulk_error(bulk, "Expected a MongoDB document or update pipeline");
        return NULL;
    }
    return bson_new_from_json((const uint8_t *)text, -1, &bulk->error);
}

/* These views borrow the parsed option document until the setter copies it. */
static bool bulk_view(bson_iter_t *iter, bson_t *out, bool array)
{
    const uint8_t *bytes;
    uint32_t length;
    if (array && BSON_ITER_HOLDS_ARRAY(iter)) bson_iter_array(iter, &length, &bytes);
    else if (!array && BSON_ITER_HOLDS_DOCUMENT(iter)) bson_iter_document(iter, &length, &bytes);
    else return false;
    return bson_init_static(out, bytes, length);
}

enum { INSERT_ONE, UPDATE_ONE, UPDATE_MANY, REPLACE_ONE, DELETE_ONE, DELETE_MANY };

typedef struct {
    bson_t collation, sort, filters;
    bson_value_t hint;
    bool has_collation, has_sort, has_filters, has_upsert, upsert;
} BulkModelOptions;

static bool bulk_model_options(MongoBulk *bulk, int kind, const bson_t *doc, BulkModelOptions *opts)
{
    bson_iter_t i;
    bson_iter_init(&i, doc);
    while (bson_iter_next(&i)) {
        const char *key = bson_iter_key(&i);
        if (kind != INSERT_ONE && !strcmp(key, "collation") && !opts->has_collation &&
            bulk_view(&i, &opts->collation, false)) {
            opts->has_collation = true;
        } else if ((kind == UPDATE_ONE || kind == REPLACE_ONE) && !strcmp(key, "sort") &&
                   !opts->has_sort && bulk_view(&i, &opts->sort, false)) {
            opts->has_sort = true;
        } else if ((kind == UPDATE_ONE || kind == UPDATE_MANY) && !strcmp(key, "arrayFilters") &&
                   !opts->has_filters && bulk_view(&i, &opts->filters, true)) {
            opts->has_filters = true;
        } else if ((kind == UPDATE_ONE || kind == UPDATE_MANY || kind == REPLACE_ONE) &&
                   !strcmp(key, "upsert") && BSON_ITER_HOLDS_BOOL(&i) && !opts->has_upsert) {
            opts->has_upsert = true;
            opts->upsert = bson_iter_bool(&i);
        } else if (kind != INSERT_ONE && !strcmp(key, "hint") && opts->hint.value_type == BSON_TYPE_EOD &&
                   (BSON_ITER_HOLDS_DOCUMENT(&i) || BSON_ITER_HOLDS_UTF8(&i))) {
            bson_value_copy(bson_iter_value(&i), &opts->hint);
        } else {
            bson_set_error(&bulk->error, 0, 1, "Invalid, repeated or unsupported bulk model option: %s", key);
            return false;
        }
    }
    return true;
}

#define COMMON_MODEL_OPTIONS(name) \
    if (m->has_collation) mongoc_bulkwrite_##name##opts_set_collation(opts, &m->collation); \
    if (m->hint.value_type != BSON_TYPE_EOD) mongoc_bulkwrite_##name##opts_set_hint(opts, &m->hint)

static bool bulk_add_model(MongoBulk *bulk, int kind, const char *ns, bson_t *first, bson_t *second,
                           BulkModelOptions *m)
{
    mongoc_bulkwrite_t *op = bulk->operation;
    bson_error_t *error = &bulk->error;
    bool ok;
    switch (kind) {
    case INSERT_ONE: {
        mongoc_bulkwrite_insertoneopts_t *opts = mongoc_bulkwrite_insertoneopts_new();
        ok = mongoc_bulkwrite_append_insertone(op, ns, first, opts, error);
        mongoc_bulkwrite_insertoneopts_destroy(opts);
        break;
    }
    case UPDATE_ONE: {
        mongoc_bulkwrite_updateoneopts_t *opts = mongoc_bulkwrite_updateoneopts_new();
        COMMON_MODEL_OPTIONS(updateone);
        if (m->has_upsert) mongoc_bulkwrite_updateoneopts_set_upsert(opts, m->upsert);
        if (m->has_sort) mongoc_bulkwrite_updateoneopts_set_sort(opts, &m->sort);
        if (m->has_filters) mongoc_bulkwrite_updateoneopts_set_arrayfilters(opts, &m->filters);
        ok = mongoc_bulkwrite_append_updateone(op, ns, first, second, opts, error);
        mongoc_bulkwrite_updateoneopts_destroy(opts);
        break;
    }
    case UPDATE_MANY: {
        mongoc_bulkwrite_updatemanyopts_t *opts = mongoc_bulkwrite_updatemanyopts_new();
        COMMON_MODEL_OPTIONS(updatemany);
        if (m->has_upsert) mongoc_bulkwrite_updatemanyopts_set_upsert(opts, m->upsert);
        if (m->has_filters) mongoc_bulkwrite_updatemanyopts_set_arrayfilters(opts, &m->filters);
        ok = mongoc_bulkwrite_append_updatemany(op, ns, first, second, opts, error);
        mongoc_bulkwrite_updatemanyopts_destroy(opts);
        break;
    }
    case REPLACE_ONE: {
        mongoc_bulkwrite_replaceoneopts_t *opts = mongoc_bulkwrite_replaceoneopts_new();
        COMMON_MODEL_OPTIONS(replaceone);
        if (m->has_upsert) mongoc_bulkwrite_replaceoneopts_set_upsert(opts, m->upsert);
        if (m->has_sort) mongoc_bulkwrite_replaceoneopts_set_sort(opts, &m->sort);
        ok = mongoc_bulkwrite_append_replaceone(op, ns, first, second, opts, error);
        mongoc_bulkwrite_replaceoneopts_destroy(opts);
        break;
    }
    case DELETE_ONE: {
        mongoc_bulkwrite_deleteoneopts_t *opts = mongoc_bulkwrite_deleteoneopts_new();
        COMMON_MODEL_OPTIONS(deleteone);
        ok = mongoc_bulkwrite_append_deleteone(op, ns, first, opts, error);
        mongoc_bulkwrite_deleteoneopts_destroy(opts);
        break;
    }
    case DELETE_MANY: {
        mongoc_bulkwrite_deletemanyopts_t *opts = mongoc_bulkwrite_deletemanyopts_new();
        COMMON_MODEL_OPTIONS(deletemany);
        ok = mongoc_bulkwrite_append_deletemany(op, ns, first, opts, error);
        mongoc_bulkwrite_deletemanyopts_destroy(opts);
        break;
    }
    default: return bulk_error(bulk, "Invalid MongoDB bulk operation");
    }
    return ok;
}
#undef COMMON_MODEL_OPTIONS

API bool xl_mongo_bulk_append(void *handle, int kind, const char *ns, const char *first,
                              const char *second, const char *options)
{
    MongoBulk *bulk = handle;
    if (bulk->executed) return bulk_error(bulk, "MongoDB bulk already executed");
    bulk->error = (bson_error_t){0};
    bool ok = false;
    bool update = kind == UPDATE_ONE || kind == UPDATE_MANY;
    bson_t *a = bulk_parse(bulk, first, false), *b = NULL, *opts = NULL;
    BulkModelOptions model = {0};
    if (!a) goto done;
    if ((update || kind == REPLACE_ONE) && !(b = bulk_parse(bulk, second, update))) goto done;
    opts = bulk_parse(bulk, options, false);
    if (!opts || !bulk_model_options(bulk, kind, opts, &model)) goto done;
    ok = bulk_add_model(bulk, kind, ns, a, b, &model);
done:
    bson_value_destroy(&model.hint);
    bson_destroy(opts);
    bson_destroy(b);
    bson_destroy(a);
    return ok;
}

static bool bulk_integer(bson_iter_t *i)
{
    return BSON_ITER_HOLDS_INT32(i) || BSON_ITER_HOLDS_INT64(i);
}

static bool bulk_concern(bson_iter_t *outer, mongoc_bulkwriteopts_t *opts)
{
    bson_iter_t i;
    if (!BSON_ITER_HOLDS_DOCUMENT(outer) || !bson_iter_recurse(outer, &i)) return false;
    mongoc_write_concern_t *w = mongoc_write_concern_new();
    bool ok = false, has_w = false, has_j = false, has_timeout = false;
    int64_t timeout = 0;
    while (bson_iter_next(&i)) {
        const char *key = bson_iter_key(&i);
        if (!has_w && !strcmp(key, "w")) {
            has_w = true;
            if (bulk_integer(&i)) {
                int64_t n = bson_iter_as_int64(&i);
                if (n < -1 || n > INT32_MAX) goto done;
                mongoc_write_concern_set_w(w, (int32_t)n);
            } else if (BSON_ITER_HOLDS_UTF8(&i)) {
                uint32_t length;
                const char *tag = bson_iter_utf8(&i, &length);
                if (!length || strlen(tag) != length) goto done;
                if (!strcmp(tag, "majority")) mongoc_write_concern_set_wmajority(w, 0);
                else mongoc_write_concern_set_wtag(w, tag);
            } else goto done;
        } else if (!has_j && !strcmp(key, "j") && BSON_ITER_HOLDS_BOOL(&i)) {
            has_j = true;
            mongoc_write_concern_set_journal(w, bson_iter_bool(&i));
        } else if (!has_timeout && !strcmp(key, "wtimeout") && bulk_integer(&i)) {
            has_timeout = true;
            timeout = bson_iter_as_int64(&i);
            if (timeout < 0) goto done;
        } else goto done;
    }
    if (has_timeout) mongoc_write_concern_set_wtimeout_int64(w, timeout);
    ok = mongoc_write_concern_is_valid(w);
    if (ok) mongoc_bulkwriteopts_set_writeconcern(opts, w);
done:
    mongoc_write_concern_destroy(w);
    return ok;
}

static bool bulk_options(MongoBulk *bulk, const bson_t *doc, mongoc_bulkwriteopts_t *opts)
{
    bool ordered = false, verbose = false, bypass = false, let = false;
    bool concern = false, comment = false, extra = false, server = false;
    bson_iter_t i;
    bson_iter_init(&i, doc);
    while (bson_iter_next(&i)) {
        const char *key = bson_iter_key(&i);
        bson_t view;
        if (!ordered && !strcmp(key, "ordered") && BSON_ITER_HOLDS_BOOL(&i)) {
            ordered = true;
            mongoc_bulkwriteopts_set_ordered(opts, bson_iter_bool(&i));
        } else if (!verbose && !strcmp(key, "verboseResults") && BSON_ITER_HOLDS_BOOL(&i)) {
            verbose = true;
            mongoc_bulkwriteopts_set_verboseresults(opts, bson_iter_bool(&i));
        } else if (!bypass && !strcmp(key, "bypassDocumentValidation") && BSON_ITER_HOLDS_BOOL(&i)) {
            bypass = true;
            mongoc_bulkwriteopts_set_bypassdocumentvalidation(opts, bson_iter_bool(&i));
        } else if (!let && !strcmp(key, "let") && bulk_view(&i, &view, false)) {
            let = true;
            mongoc_bulkwriteopts_set_let(opts, &view);
        } else if (!concern && !strcmp(key, "writeConcern") && bulk_concern(&i, opts)) {
            concern = true;
        } else if (!comment && !strcmp(key, "comment")) {
            comment = true;
            mongoc_bulkwriteopts_set_comment(opts, bson_iter_value(&i));
        } else if (!extra && !strcmp(key, "extra") && bulk_view(&i, &view, false) &&
                   !bson_has_field(&view, "sessionId")) {
            extra = true;
            mongoc_bulkwriteopts_set_extra(opts, &view);
        } else if (!server && !strcmp(key, "serverId") && bulk_integer(&i) &&
                   bson_iter_as_int64(&i) > 0 && bson_iter_as_int64(&i) <= UINT32_MAX) {
            server = true;
            mongoc_bulkwriteopts_set_serverid(opts, (uint32_t)bson_iter_as_int64(&i));
        } else {
            bson_set_error(&bulk->error, 0, 1, "Invalid, repeated or unsupported bulk option: %s", key);
            return false;
        }
    }
    return true;
}

/* Invalid local options leave the bulk usable. Once sent, even a failed
 * request must not be retried implicitly. Partial successes stay visible. */
API bool xl_mongo_bulk_execute(void *handle, const char *options)
{
    MongoBulk *bulk = handle;
    if (!bulk->owner || bulk->executed) return bulk_error(bulk, "Expected a bound, unused MongoDB bulk");
    bulk->error = (bson_error_t){0};
    bson_t *doc = bulk_parse(bulk, options, false);
    if (!doc) return false;
    mongoc_bulkwriteopts_t *opts = mongoc_bulkwriteopts_new();
    bool valid = bulk_options(bulk, doc, opts);
    if (valid) {
        bulk->executed = true;
        bulk->outcome = mongoc_bulkwrite_execute(bulk->operation, opts);
        if (bulk->outcome.exc) mongoc_bulkwriteexception_error(bulk->outcome.exc, &bulk->error);
    }
    mongoc_bulkwriteopts_destroy(opts);
    bson_destroy(doc);
    return valid;
}

API int64_t xl_mongo_bulk_number(void *handle, int kind)
{
    MongoBulk *bulk = handle;
    mongoc_bulkwriteresult_t *r = bulk->outcome.res;
    switch (kind) {
    case 0: return r != NULL;
    case 1: return bulk->outcome.exc != NULL;
    case 2: return bulk->error.domain;
    case 3: return bulk->error.code;
    case 4: {
        mongoc_bulkwrite_check_acknowledged_t a = mongoc_bulkwrite_check_acknowledged(bulk->operation, NULL);
        return a.is_ok ? (int64_t)a.is_acknowledged : -1;
    }
    case 5: {
        mongoc_bulkwrite_serverid_t id = mongoc_bulkwrite_serverid(bulk->operation, NULL);
        return id.is_ok ? (int64_t)id.serverid : 0;
    }
    }
    if (!r) return 0;
    switch (kind) {
    case 6: return mongoc_bulkwriteresult_insertedcount(r);
    case 7: return mongoc_bulkwriteresult_matchedcount(r);
    case 8: return mongoc_bulkwriteresult_modifiedcount(r);
    case 9: return mongoc_bulkwriteresult_upsertedcount(r);
    case 10: return mongoc_bulkwriteresult_deletedcount(r);
    case 11: return mongoc_bulkwriteresult_serverid(r);
    default: return 0;
    }
}

API void *xl_mongo_bulk_document(void *handle, int kind)
{
    MongoBulk *bulk = handle;
    mongoc_bulkwriteresult_t *r = bulk->outcome.res;
    mongoc_bulkwriteexception_t *e = bulk->outcome.exc;
    const bson_t *doc = NULL;
    switch (kind) {
    case 0: if (r) doc = mongoc_bulkwriteresult_insertresults(r); break;
    case 1: if (r) doc = mongoc_bulkwriteresult_updateresults(r); break;
    case 2: if (r) doc = mongoc_bulkwriteresult_deleteresults(r); break;
    case 3: if (e) doc = mongoc_bulkwriteexception_writeerrors(e); break;
    case 4: if (e) doc = mongoc_bulkwriteexception_writeconcernerrors(e); break;
    case 5: if (e) doc = mongoc_bulkwriteexception_errorreply(e); break;
    }
    return doc ? bson_as_canonical_extended_json(doc, NULL) : NULL;
}

/* Single-collection writes use a different driver API and wire reply from
 * the client-level BulkWrite. Both paths retain the exact session chain. */
typedef struct {
    MongoConnection *owner;
    mongoc_bulk_operation_t *operation;
    bool started;
    bool executed;
} MongoCollectionBulk;

API void *xl_collection_bulk_new(void *owner, const char *options)
{
    MongoConnection *c = owner;
    mongo_clear(c);
    if (!c->collection) {
        mongo_report(c, "Expected a MongoDB collection");
        return NULL;
    }
    bson_t *opts = mongo_options(c, options);
    if (!opts) return NULL;
    MongoCollectionBulk *batch = calloc(1, sizeof(*batch));
    if (batch) batch->operation = mongoc_collection_create_bulk_operation_with_opts(c->collection, opts);
    bson_destroy(opts);
    if (!batch || !batch->operation) {
        free(batch);
        mongo_report(c, "Unable to allocate collection bulk");
        return NULL;
    }
    ++c->references;
    batch->owner = c;
    return batch;
}

API void *xl_collection_bulk_named(void *owner, const char *database, const char *collection, bool ordered)
{
    MongoConnection *c = owner;
    mongo_clear(c);
    MongoCollectionBulk *batch = calloc(1, sizeof(*batch));
    if (!batch || !(batch->operation = mongoc_bulk_operation_new(ordered))) {
        free(batch);
        mongo_report(c, "Unable to allocate named bulk");
        return NULL;
    }
    mongoc_bulk_operation_t *op = batch->operation;
    mongoc_bulk_operation_set_client(op, c->client);
    mongoc_bulk_operation_set_database(op, database);
    mongoc_bulk_operation_set_collection(op, collection);
    if (c->session) mongoc_bulk_operation_set_client_session(op, c->session);
    if (!c->session || !mongoc_client_session_in_transaction(c->session))
        mongoc_bulk_operation_set_write_concern(op, mongoc_client_get_write_concern(c->client));
    ++c->references;
    batch->owner = c;
    return batch;
}

API void xl_collection_bulk_close(void *handle)
{
    MongoCollectionBulk *batch = handle;
    if (!batch) return;
    mongoc_bulk_operation_destroy(batch->operation);
    xl_mongo_close(batch->owner);
    free(batch);
}

API void *xl_collection_bulk_owner(void *handle)
{
    return ((MongoCollectionBulk *)handle)->owner;
}

API const char *xl_collection_bulk_name(void *handle, bool database)
{
    mongoc_bulk_operation_t *op = ((MongoCollectionBulk *)handle)->operation;
    return database ? mongoc_bulk_operation_get_database(op) : mongoc_bulk_operation_get_collection(op);
}

API unsigned int xl_collection_bulk_server(void *handle)
{
    return mongoc_bulk_operation_get_server_id(((MongoCollectionBulk *)handle)->operation);
}

API bool xl_collection_bulk_bypass(void *handle)
{
    return mongoc_bulk_operation_get_bypass_document_validation(((MongoCollectionBulk *)handle)->operation);
}

API bool xl_collection_bulk_configure(void *handle, int kind, unsigned int number, void *value)
{
    MongoCollectionBulk *batch = handle;
    /* Some setters assert if a command has already been built. */
    if (batch->started || batch->executed) return false;
    mongoc_bulk_operation_t *op = batch->operation;
    switch (kind) {
    case 0: mongoc_bulk_operation_set_server_id(op, number); break;
    case 1: mongoc_bulk_operation_set_bypass_document_validation(op, number != 0); break;
    case 2:
        if (!value) return false;
        mongoc_bulk_operation_set_let(op, value);
        break;
    case 3: {
        const bson_value_t *comment = value ? bson_iter_value(value) : NULL;
        if (!comment || comment->value_type == BSON_TYPE_EOD) return false;
        mongoc_bulk_operation_set_comment(op, comment);
        break;
    }
    case 4: {
        MongoConnection *owner = batch->owner;
        if (owner->session && mongoc_client_session_in_transaction(owner->session)) return false;
        const mongoc_write_concern_t *wc = mongo_policy_write(value);
        if (!wc || !mongoc_write_concern_is_valid(wc)) return false;
        mongoc_bulk_operation_set_write_concern(op, wc);
        break;
    }
    default: return false;
    }
    return true;
}

/* Return independent BSON snapshots. A comment may be any BSON value,
 * so wrap it in a single-field document. */
API int xl_collection_bulk_snapshot(void *handle, int kind, void *document)
{
    mongoc_bulk_operation_t *op = ((MongoCollectionBulk *)handle)->operation;
    if (kind == 2) return bson_concat(document, mongoc_bulk_operation_get_let(op)) ? 1 : -1;
    if (kind == 3) {
        const bson_value_t *comment = mongoc_bulk_operation_get_comment(op);
        if (!comment || comment->value_type == BSON_TYPE_EOD) return 0;
        return bson_append_value(document, "comment", -1, comment) ? 1 : -1;
    }
    if (kind == 4) {
        const mongoc_write_concern_t *wc = mongoc_bulk_operation_get_write_concern(op);
        if (!wc) return 0;
        mongoc_write_concern_t *copy = mongoc_write_concern_copy(wc);
        if (!copy) return -1;
        bool ok = mongoc_write_concern_append(copy, document);
        mongoc_write_concern_destroy(copy);
        return ok ? 1 : -1;
    }
    return -1;
}

API bool xl_collection_bulk_add(void *handle, int kind, void *first, void *second, const char *options,
                                 bool defer, bool upsert)
{
    MongoCollectionBulk *batch = handle;
    MongoConnection *c = batch->owner;
    mongoc_bulk_operation_t *op = batch->operation;
    mongo_clear(c);
    if (batch->executed || !first || kind < 0 || kind > 5 || (kind >= 1 && kind <= 3 && !second)) {
        mongo_report(c, "Invalid or already executed collection bulk");
        return false;
    }
    if (defer) {
        /* The void SDK calls latch errors inside the bulk until execute. */
        switch (kind) {
        case 0: mongoc_bulk_operation_insert(op, first); break;
        case 1: mongoc_bulk_operation_update_one(op, first, second, upsert); break;
        case 2: mongoc_bulk_operation_update(op, first, second, upsert); break;
        case 3: mongoc_bulk_operation_replace_one(op, first, second, upsert); break;
        case 4: mongoc_bulk_operation_remove_one(op, first); break;
        case 5: mongoc_bulk_operation_remove(op, first); break;
        }
        batch->started = true;
        return true;
    }

    /* The session is attached to the operation, not to individual models. */
    bson_t *opts = mongo_parse(c, options);
    if (!opts) return false;
    if (bson_has_field(opts, "sessionId")) {
        bson_destroy(opts);
        mongo_report(c, "Bind a session when creating the collection bulk");
        return false;
    }
    bool ok = false;
    switch (kind) {
    case 0: ok = mongoc_bulk_operation_insert_with_opts(op, first, opts, &c->error); break;
    case 1: ok = mongoc_bulk_operation_update_one_with_opts(op, first, second, opts, &c->error); break;
    case 2: ok = mongoc_bulk_operation_update_many_with_opts(op, first, second, opts, &c->error); break;
    case 3: ok = mongoc_bulk_operation_replace_one_with_opts(op, first, second, opts, &c->error); break;
    case 4: ok = mongoc_bulk_operation_remove_one_with_opts(op, first, opts, &c->error); break;
    case 5: ok = mongoc_bulk_operation_remove_many_with_opts(op, first, opts, &c->error); break;
    }
    bson_destroy(opts);
    if (ok) batch->started = true;
    else if (!c->error.code) mongo_report(c, "Cannot append collection bulk operation");
    return ok;
}

API void *xl_collection_bulk_execute(void *handle)
{
    MongoCollectionBulk *batch = handle;
    MongoConnection *c = batch->owner;
    mongo_clear(c);
    if (batch->executed) {
        mongo_report(c, "Collection bulk already executed");
        return NULL;
    }
    batch->executed = true;
    bson_t reply;
    uint32_t server = mongoc_bulk_operation_execute(batch->operation, &reply, &c->error);
    void *json = mongo_result(c, server != 0, &reply);
    bson_destroy(&reply);
    return json;
}
