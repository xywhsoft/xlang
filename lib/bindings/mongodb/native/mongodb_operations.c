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

/* Move only the pointer table on growth. Each bson_t keeps its own address
 * and is initialized in place by bson_copy_to or bson_steal. */
typedef struct {
    const bson_t **items;
    size_t count, allocated, limit;
} DocumentBatch;

API void *xl_bson_batch_new(int limit)
{
    if (limit <= 0) return NULL;
    DocumentBatch *batch = bson_malloc0(sizeof(*batch));
    batch->limit = (size_t)limit;
    return batch;
}

API void xl_bson_batch_clear(void *handle)
{
    DocumentBatch *batch = handle;
    while (batch->count) {
        bson_t *item = (bson_t *)batch->items[--batch->count];
        bson_destroy(item);
        bson_free(item);
    }
}

API void xl_bson_batch_destroy(void *handle)
{
    DocumentBatch *batch = handle;
    if (!batch) return;
    xl_bson_batch_clear(batch);
    bson_free(batch->items);
    bson_free(batch);
}

API int xl_bson_batch_count(void *handle)
{
    return (int)((DocumentBatch *)handle)->count;
}

API int xl_bson_batch_append(void *handle, bson_t *document, bool transfer)
{
    DocumentBatch *batch = handle;
    if (batch->count == batch->limit) return 0;
    if (batch->count == batch->allocated) {
        size_t next = batch->allocated ? batch->allocated * 2 : 8;
        if (next > batch->limit) next = batch->limit;
        const bson_t **items = bson_array_alloc(next, sizeof(*items));
        if (batch->count) memcpy(items, batch->items, batch->count * sizeof(*items));
        bson_free(batch->items);
        batch->items = items;
        batch->allocated = next;
    }
    bson_t *slot = BSON_ALIGNED_ALLOC(bson_t);
    if (transfer) {
        if (!bson_steal(slot, document)) {
            // The pinned driver initializes the destination even on refusal.
            bson_destroy(slot);
            bson_free(slot);
            return -1;
        }
    } else {
        bson_copy_to(document, slot);
    }
    batch->items[batch->count++] = slot;
    return 1;
}

API int xl_bson_batch_copy(void *handle, int index, bson_t *target)
{
    DocumentBatch *batch = handle;
    if (index < 0 || (size_t)index >= batch->count) return -1;
    return xl_bson_copy_to(batch->items[index], target);
}

API void *xl_mongo_insert_batch(void *handle, const char *db, const char *name, void *input, const char *opts)
{
    MongoConnection *c = handle;
    DocumentBatch *batch = input;
    Request r;
    if (!request(&r, c, db, name, NULL, opts)) return NULL;
    if (!batch || !batch->count) {
        mongo_report(c, "insertBatch expects a non-empty BSON batch");
        finish(&r);
        return NULL;
    }
    bson_t reply = BSON_INITIALIZER;
    bool ok = mongoc_collection_insert_many(r.collection, batch->items, batch->count, r.options, &reply, &c->error);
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

static int64_t count_matching(MongoConnection *c, Request *r, const bson_t *filter)
{
    bson_t reply = BSON_INITIALIZER;
    int64_t n = mongoc_collection_count_documents(r->collection, filter, r->options, NULL, &reply, &c->error);
    if (n < 0) mongo_result(c, false, &reply);
    bson_destroy(&reply);
    finish(r);
    return n;
}

API int64_t xl_mongo_count(void *handle, const char *db, const char *name, const char *filter, const char *options)
{
    Request r;
    if (!request(&r, handle, db, name, filter, options)) return -1;
    return count_matching(handle, &r, r.filter);
}

API int64_t xl_mongo_count_matching(void *handle, const char *db, const char *name,
                                    const bson_t *filter, const char *options)
{
    Request r;
    if (!request(&r, handle, db, name, NULL, options)) return -1;
    return count_matching(handle, &r, filter);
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
    mongoc_host_list_t peer;
    uint32_t generation;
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
    view->generation = mongo_root_client(c)->generation;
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
    mongoc_cursor_t *cursor;
    if (c->database) cursor = mongoc_database_find_collections_with_opts(c->database, opts);
    else if (c->collection) cursor = mongoc_collection_find_indexes_with_opts(c->collection, opts);
    // Match the no-options SDK call without its unused error parameter.
    else cursor = mongoc_client_find_databases_with_opts(c->client, bson_empty(opts) ? NULL : opts);
    bson_destroy(opts);
    return retain_cursor(c, cursor, NULL);
}

API void *xl_mongo_client_watch(void *handle, const char *pipeline, const char *options)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    if (c->database || c->collection) {
        mongo_report(c, "Cluster watch requires a client or session");
        return NULL;
    }
    bson_t *filter = mongo_parse(c, pipeline);
    if (!filter) return NULL;
    bson_t *opts = mongo_options(c, options);
    mongoc_change_stream_t *stream = opts ? mongoc_client_watch(c->client, filter, opts) : NULL;
    bson_destroy(filter);
    if (!opts) return NULL;
    bson_destroy(opts);
    return retain_cursor(c, NULL, stream);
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

API int xl_mongo_cursor_regular(void *handle)
{
    return ((MongoCursor *)handle)->cursor != NULL;
}

static bool cursor_is_current(MongoCursor *view)
{
    return view->generation == mongo_root_client(view->owner)->generation;
}

/* Ordinary cursor_next already returns the SDK's invalid-cursor error.
 * Cloning and change stream resume must not construct a fresh cursor
 * based on the inherited state. */
static void stale_cursor_error(MongoCursor *view)
{
    bson_set_error(&view->owner->error, MONGOC_ERROR_CURSOR, MONGOC_ERROR_CURSOR_INVALID_CURSOR,
                   "Cannot advance cursor after client reset");
}

API void *xl_mongo_cursor_clone(void *handle)
{
    MongoCursor *view = handle;
    MongoConnection *c = view->owner;
    mongo_clear(c);
    if (!view->cursor) {
        mongo_report(c, "Cannot clone a MongoDB change stream");
        return NULL;
    }
    if (!cursor_is_current(view)) {
        stale_cursor_error(view);
        return NULL;
    }
    if (mongoc_cursor_error(view->cursor, &c->error)) return NULL;
    return mongo_cursor(c, mongoc_cursor_clone(view->cursor));
}

API void *xl_mongo_cursor_from_reply(void *handle, void *reply, const char *options)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    bson_t *opts = mongo_options(c, options);
    if (!opts) return NULL;
    // The driver consumes the reply, including its heap-allocated BSON header.
    bson_t *owned = bson_copy(reply);
    if (!owned) {
        bson_destroy(opts);
        mongo_report(c, "Unable to copy MongoDB cursor reply");
        return NULL;
    }
    mongoc_cursor_t *cursor = mongoc_cursor_new_from_command_reply_with_opts(c->client, owned, opts);
    bson_destroy(opts);
    return mongo_cursor(c, cursor);
}

API void *xl_mongo_cursor_current(void *handle)
{
    MongoCursor *view = handle;
    mongo_clear(view->owner);
    const bson_t *current = view->cursor ? mongoc_cursor_current(view->cursor) : NULL;
    return current ? mongo_json(view->owner, current) : NULL;
}

API void xl_mongo_cursor_error(void *handle)
{
    MongoCursor *view = handle;
    MongoConnection *c = view->owner;
    mongo_clear(c);
    const bson_t *reply = NULL;
    if (!cursor_is_current(view)) {
        stale_cursor_error(view);
        return;
    }
    bool failed = view->stream ? mongoc_change_stream_error_document(view->stream, &c->error, &reply)
                               : mongoc_cursor_error_document(view->cursor, &c->error, &reply);
    if (failed) mongo_result(c, false, reply);
}

API bool xl_mongo_cursor_more(void *handle)
{
    MongoCursor *view = handle;
    return view->cursor && cursor_is_current(view) && mongoc_cursor_more(view->cursor);
}

API const char *xl_mongo_cursor_host(void *handle)
{
    MongoCursor *view = handle;
    if (!view->cursor || !mongoc_cursor_get_server_id(view->cursor)) return NULL;
    mongoc_cursor_get_host(view->cursor, &view->peer);
    return *view->peer.host_and_port ? view->peer.host_and_port : NULL;
}

API unsigned int xl_mongo_cursor_batch_size(void *handle)
{
    MongoCursor *view = handle;
    return view->cursor ? mongoc_cursor_get_batch_size(view->cursor) : 0;
}

API void xl_mongo_cursor_set_batch_size(void *handle, unsigned int size)
{
    MongoCursor *view = handle;
    if (view->cursor) mongoc_cursor_set_batch_size(view->cursor, size);
}

API int64_t xl_mongo_cursor_limit(void *handle)
{
    MongoCursor *view = handle;
    return view->cursor ? mongoc_cursor_get_limit(view->cursor) : 0;
}

API bool xl_mongo_cursor_set_limit(void *handle, int64_t limit)
{
    MongoCursor *view = handle;
    // A negative limit requests a single batch. The driver negates it.
    return view->cursor && limit != INT64_MIN && mongoc_cursor_set_limit(view->cursor, limit);
}

API unsigned int xl_mongo_cursor_server_id(void *handle)
{
    MongoCursor *view = handle;
    return view->cursor ? mongoc_cursor_get_server_id(view->cursor) : 0;
}

API bool xl_mongo_cursor_set_server_id(void *handle, unsigned int id)
{
    MongoCursor *view = handle;
    if (!view->cursor || !id || mongoc_cursor_get_server_id(view->cursor)) return false;
    return mongoc_cursor_set_server_id(view->cursor, id);
}

API unsigned int xl_mongo_cursor_max_await(void *handle)
{
    MongoCursor *view = handle;
    return view->cursor ? mongoc_cursor_get_max_await_time_ms(view->cursor) : 0;
}

API void xl_mongo_cursor_set_max_await(void *handle, unsigned int milliseconds)
{
    MongoCursor *view = handle;
    if (view->cursor) mongoc_cursor_set_max_await_time_ms(view->cursor, milliseconds);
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
    if ((view->stream || view->exhausted) && !cursor_is_current(view)) {
        stale_cursor_error(view);
        view->exhausted = true;
        return NULL;
    }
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
