#include "mongodb_internal.h"
#include "../include/mongodb_binding_abi.h"

typedef struct {
    bson_t *filter;
    bson_t *options;
    mongoc_collection_t *collection;
} Request;

static void finish(Request *r)
{
    if (r->collection) mongoc_collection_destroy(r->collection);
    bson_destroy(r->options);
    bson_destroy(r->filter);
}

static bool request(Request *r, MongoConnection *c, const char *db, const char *name,
                    const char *filter, const char *options)
{
    mongo_clear(c);
    *r = (Request){0};
    if (filter && !(r->filter = mongo_parse(c, filter))) return false;
    r->options = mongo_options(c, options);
    if (r->options) r->collection = mongo_collection(c, db, name);
    if (!r->collection) finish(r);
    return r->collection != NULL;
}

static void *complete(Request *r, MongoConnection *c, bool ok, bson_t *reply)
{
    void *json = mongo_result(c, ok, reply);
    bson_destroy(reply);
    finish(r);
    return json;
}

static void *insert(MongoConnection *c, const char *db, const char *name, const bson_t *document, const char *options)
{
    Request r;
    if (!request(&r, c, db, name, NULL, options)) return NULL;
    bson_t reply = BSON_INITIALIZER;
    bool ok = mongoc_collection_insert_one(r.collection, document, r.options, &reply, &c->error);
    return complete(&r, c, ok, &reply);
}

API void *xl_mongo_insert_document(void *handle, const char *db, const char *name, void *document, const char *opts)
{
    return insert(handle, db, name, document, opts);
}

API void *xl_mongo_insert_opts(void *handle, const char *db, const char *name, const char *text, const char *opts)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    bson_t *document = mongo_parse(c, text);
    if (!document) return NULL;
    void *result = insert(c, db, name, document, opts);
    bson_destroy(document);
    return result;
}

API void *xl_mongo_insert(void *handle, const char *db, const char *name, const char *text)
{
    return xl_mongo_insert_opts(handle, db, name, text, "{}");
}

API void *xl_mongo_insert_many(void *handle, const char *db, const char *name, const char *text, const char *opts)
{
    MongoConnection *c = handle;
    Request r;
    if (!request(&r, c, db, name, text, opts)) return NULL;
    size_t count = bson_count_keys(r.filter);
    if (!count || text[strspn(text, " \t\r\n")] != '[') {
        mongo_report(c, "insertMany expects a non-empty JSON array of documents");
        finish(&r);
        return NULL;
    }
    /* Borrow each document's bytes from the one parsed array until the call completes. */
    bson_t *views = bson_aligned_alloc(BSON_ALIGNOF(bson_t), count * sizeof(*views));
    const bson_t **documents = bson_malloc(count * sizeof(*documents));
    bson_iter_t iter;
    size_t used = 0;
    bool ok = bson_iter_init(&iter, r.filter);
    while (ok && bson_iter_next(&iter)) {
        if (!BSON_ITER_HOLDS_DOCUMENT(&iter)) {
            ok = false;
            break;
        }
        const uint8_t *bytes;
        uint32_t length;
        bson_iter_document(&iter, &length, &bytes);
        ok = bson_init_static(&views[used], bytes, length);
        if (ok) {
            documents[used] = &views[used];
            ++used;
        }
    }
    bson_t reply = BSON_INITIALIZER;
    if (ok && used == count) {
        ok = mongoc_collection_insert_many(r.collection, documents, count, r.options, &reply, &c->error);
    } else {
        ok = false;
        mongo_report(c, "insertMany array contains a non-document value");
    }
    while (used) bson_destroy(&views[--used]);
    bson_free(documents);
    bson_free(views);
    return complete(&r, c, ok, &reply);
}

#define DEFINE_UPDATE(operation) \
    API void *xl_mongo_##operation(void *handle, const char *db, const char *name, const char *filter, \
                                   const char *document, const char *options) \
    { \
        MongoConnection *c = handle; \
        Request r; \
        if (!request(&r, c, db, name, filter, options)) return NULL; \
        bson_t *value = mongo_parse(c, document); \
        bson_t reply = BSON_INITIALIZER; \
        bool ok = value && mongoc_collection_##operation(r.collection, r.filter, value, r.options, &reply, &c->error); \
        bson_destroy(value); \
        return complete(&r, c, ok, &reply); \
    }

DEFINE_UPDATE(update_one)
DEFINE_UPDATE(update_many)
DEFINE_UPDATE(replace_one)

#define DEFINE_DELETE(operation) \
    API void *xl_mongo_##operation(void *handle, const char *db, const char *name, const char *filter, \
                                   const char *options) \
    { \
        MongoConnection *c = handle; \
        Request r; \
        if (!request(&r, c, db, name, filter, options)) return NULL; \
        bson_t reply = BSON_INITIALIZER; \
        bool ok = mongoc_collection_##operation(r.collection, r.filter, r.options, &reply, &c->error); \
        return complete(&r, c, ok, &reply); \
    }

DEFINE_DELETE(delete_one)
DEFINE_DELETE(delete_many)

API int64_t xl_mongo_count(void *handle, const char *db, const char *name, const char *filter, const char *options)
{
    MongoConnection *c = handle;
    Request r;
    if (!request(&r, c, db, name, filter, options)) return -1;
    bson_t reply = BSON_INITIALIZER;
    int64_t n = mongoc_collection_count_documents(r.collection, r.filter, r.options, NULL, &reply, &c->error);
    if (n < 0) mongo_result(c, false, &reply);
    bson_destroy(&reply);
    finish(&r);
    return n;
}

API int64_t xl_mongo_estimate(void *handle, const char *db, const char *name, const char *options)
{
    MongoConnection *c = handle;
    Request r;
    if (!request(&r, c, db, name, NULL, options)) return -1;
    bson_t reply = BSON_INITIALIZER;
    int64_t n = mongoc_collection_estimated_document_count(r.collection, r.options, NULL, &reply, &c->error);
    if (n < 0) mongo_result(c, false, &reply);
    bson_destroy(&reply);
    finish(&r);
    return n;
}

typedef struct {
    MongoConnection *owner;
    mongoc_cursor_t *cursor;
    mongoc_change_stream_t *stream;
    bool exhausted;
} MongoCursor;

static MongoCursor *retain_cursor(MongoConnection *c, mongoc_cursor_t *cursor, mongoc_change_stream_t *stream)
{
    if (!cursor && !stream) {
        mongo_report(c, "Unable to open MongoDB cursor");
        return NULL;
    }
    MongoCursor *view = calloc(1, sizeof(*view));
    if (!view) {
        if (cursor) mongoc_cursor_destroy(cursor);
        if (stream) mongoc_change_stream_destroy(stream);
        mongo_report(c, "Unable to allocate MongoDB cursor");
        return NULL;
    }
    view->cursor = cursor;
    view->stream = stream;
    view->owner = c;
    ++c->references;
    return view;
}

void *mongo_cursor(MongoConnection *connection, mongoc_cursor_t *cursor)
{
    return retain_cursor(connection, cursor, NULL);
}

API void *xl_mongo_query(void *handle, const char *db, const char *name, const char *filter, const char *options)
{
    Request r;
    if (!request(&r, handle, db, name, filter, options)) return NULL;
    mongoc_cursor_t *cursor = mongoc_collection_find_with_opts(r.collection, r.filter, r.options, NULL);
    finish(&r);
    return retain_cursor(handle, cursor, NULL);
}

API void *xl_mongo_query_document(void *handle, const char *db, const char *name, void *filter, const char *options)
{
    Request r;
    if (!request(&r, handle, db, name, NULL, options)) return NULL;
    mongoc_cursor_t *cursor = mongoc_collection_find_with_opts(r.collection, filter, r.options, NULL);
    finish(&r);
    return retain_cursor(handle, cursor, NULL);
}

API void *xl_mongo_aggregate(void *handle, const char *db, const char *name, const char *pipeline, const char *options)
{
    Request r;
    if (!request(&r, handle, db, name, pipeline, options)) return NULL;
    mongoc_cursor_t *cursor = mongoc_collection_aggregate(r.collection, MONGOC_QUERY_NONE, r.filter, r.options, NULL);
    finish(&r);
    return retain_cursor(handle, cursor, NULL);
}

API void *xl_mongo_watch(void *handle, const char *db, const char *name, const char *pipeline, const char *options)
{
    Request r;
    if (!request(&r, handle, db, name, pipeline, options)) return NULL;
    mongoc_change_stream_t *stream = mongoc_collection_watch(r.collection, r.filter, r.options);
    finish(&r);
    return retain_cursor(handle, NULL, stream);
}

API void *xl_mongo_scope_list(void *handle, const char *options)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    bson_t *opts = mongo_options(c, options);
    if (!opts) return NULL;
    mongoc_cursor_t *cursor = c->database
        ? mongoc_database_find_collections_with_opts(c->database, opts)
        : mongoc_collection_find_indexes_with_opts(c->collection, opts);
    bson_destroy(opts);
    return retain_cursor(c, cursor, NULL);
}

API void *xl_mongo_database_pipeline(void *handle, const char *pipeline, const char *options, bool watch)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    bson_t *filter = mongo_parse(c, pipeline);
    if (!filter) return NULL;
    bson_t *opts = mongo_options(c, options);
    void *view = NULL;
    if (opts) {
        if (watch) {
            mongoc_change_stream_t *stream = mongoc_database_watch(c->database, filter, opts);
            view = retain_cursor(c, NULL, stream);
        } else {
            mongoc_cursor_t *cursor = mongoc_database_aggregate(c->database, filter, opts, NULL);
            view = retain_cursor(c, cursor, NULL);
        }
        bson_destroy(opts);
    }
    bson_destroy(filter);
    return view;
}

API void xl_mongo_cursor_close(void *handle)
{
    MongoCursor *view = handle;
    if (!view) return;
    if (view->stream) mongoc_change_stream_destroy(view->stream);
    if (view->cursor) mongoc_cursor_destroy(view->cursor);
    xl_mongo_close(view->owner);
    free(view);
}

API void *xl_mongo_cursor_owner(void *handle) { return ((MongoCursor *)handle)->owner; }
API int xl_mongo_exhausted(void *handle) { return ((MongoCursor *)handle)->exhausted; }

API int64_t xl_mongo_cursor_id(void *handle)
{
    MongoCursor *view = handle;
    return view->cursor ? mongoc_cursor_get_id(view->cursor) : 0;
}

API void *xl_mongo_resume_token(void *handle)
{
    MongoCursor *view = handle;
    mongo_clear(view->owner);
    if (!view->stream) {
        mongo_report(view->owner, "Resume tokens require a change stream");
        return NULL;
    }
    const bson_t *token = mongoc_change_stream_get_resume_token(view->stream);
    return token ? mongo_json(view->owner, token) : NULL;
}

static const bson_t *advance(MongoCursor *view)
{
    MongoConnection *c = view->owner;
    mongo_clear(c);
    if (view->exhausted) return NULL;
    const bson_t *doc = NULL;
    bool failed;
    if (view->stream) {
        if (mongoc_change_stream_next(view->stream, &doc)) return doc;
        failed = mongoc_change_stream_error_document(view->stream, &c->error, &doc);
    } else {
        if (mongoc_cursor_next(view->cursor, &doc)) return doc;
        failed = mongoc_cursor_error_document(view->cursor, &c->error, &doc);
        if (!failed) view->exhausted = !mongoc_cursor_more(view->cursor);
    }
    if (failed) {
        view->exhausted = true;
        mongo_result(c, false, doc);
    }
    return NULL;
}

API void *xl_mongo_next(void *handle)
{
    MongoCursor *view = handle;
    const bson_t *doc = advance(view);
    return doc ? mongo_json(view->owner, doc) : NULL;
}

API int64_t xl_mongo_read_into(void *handle, void *target)
{
    MongoCursor *view = handle;
    const bson_t *doc = advance(view);
    if (!doc) return view->owner->error.code ? -1 : 0;
    bson_reinit(target);
    if (bson_concat(target, doc)) return 1;
    mongo_report(view->owner, "Unable to copy MongoDB cursor document");
    return -1;
}

static bool session_ready(MongoConnection *c)
{
    mongo_clear(c);
    if (c->session) return true;
    mongo_report(c, "Call startSession() before transaction operations");
    return false;
}

API void *xl_mongo_session_id(void *handle)
{
    MongoConnection *c = handle;
    return session_ready(c) ? mongo_json(c, mongoc_client_session_get_lsid(c->session)) : NULL;
}

API int xl_mongo_in_transaction(void *handle)
{
    MongoConnection *c = handle;
    return c->session && mongoc_client_session_in_transaction(c->session);
}

API void *xl_mongo_begin(void *handle)
{
    return xl_mongo_begin_with(handle, NULL);
}

API void *xl_mongo_begin_with(void *handle, void *options)
{
    MongoConnection *c = handle;
    if (!session_ready(c)) return NULL;
    if (!mongoc_client_session_start_transaction(c->session, options, &c->error) && !c->error.code)
        mongo_report(c, "Unable to start MongoDB transaction");
    return NULL;
}

API void *xl_mongo_commit(void *handle)
{
    MongoConnection *c = handle;
    if (!session_ready(c)) return NULL;
    bson_t reply = BSON_INITIALIZER;
    bool ok = mongoc_client_session_commit_transaction(c->session, &reply, &c->error);
    void *json = mongo_result(c, ok, &reply);
    bson_destroy(&reply);
    return json;
}

API void *xl_mongo_abort(void *handle)
{
    MongoConnection *c = handle;
    if (!session_ready(c)) return NULL;
    if (!mongoc_client_session_abort_transaction(c->session, &c->error) && !c->error.code)
        mongo_report(c, "Unable to abort MongoDB transaction");
    return NULL;
}
