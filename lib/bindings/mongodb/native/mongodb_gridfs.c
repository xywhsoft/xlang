#include "mongodb_internal.h"
#include <limits.h>
#include "../include/mongodb_binding_abi.h"

typedef struct {
    mongoc_gridfs_bucket_t *bucket;
    mongoc_collection_t *chunks;
    struct GridFile *active;
    MongoConnection *owner;
    size_t references;
} GridBucket;

typedef struct GridFile {
    GridBucket *bucket;
    struct GridFile *next;
    bson_t *active_key;
    bool failed;
    mongoc_stream_t *stream;
    bson_value_t id;
    uint8_t *buffer;
    size_t capacity;
    size_t available;
    bool upload;
    bool ended;
} GridFile;

API void *xl_grid_bucket(void *handle, const char *database, const char *options)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    if (c->session) {
        mongo_report(c, "GridFS requires a client without a session");
        return NULL;
    }
    bson_t *opts = mongo_options(c, options);
    if (!opts) return NULL;
    // The options parser uses the last occurrence, but validation looks at
    // the first. Never check for chunks under a different collection name.
    bson_iter_t name;
    if (bson_iter_init_find(&name, opts, "bucketName") && bson_iter_find(&name, "bucketName")) {
        mongo_report(c, "Repeated GridFS bucketName");
        bson_destroy(opts);
        return NULL;
    }
    GridBucket *bucket = calloc(1, sizeof(*bucket));
    mongoc_database_t *db = mongoc_client_get_database(c->client, database);
    if (bucket && db) bucket->bucket = mongoc_gridfs_bucket_new(db, opts, NULL, &c->error);
    if (bucket && bucket->bucket) {
        // Mirror the pinned driver's default and its validated bucket name.
        bson_iter_t iter;
        const char *prefix = "fs";
        if (bson_iter_init_find(&iter, opts, "bucketName") && BSON_ITER_HOLDS_UTF8(&iter))
            prefix = bson_iter_utf8(&iter, NULL);
        char *chunks = bson_strdup_printf("%s.chunks", prefix);
        bucket->chunks = mongoc_database_get_collection(db, chunks);
        bson_free(chunks);
        if (!bucket->chunks) {
            mongoc_gridfs_bucket_destroy(bucket->bucket);
            bucket->bucket = NULL;
        }
    }
    if (db) mongoc_database_destroy(db);
    bson_destroy(opts);
    if (!bucket || !bucket->bucket) {
        if (!c->error.code) mongo_report(c, "Cannot allocate GridFS bucket");
        free(bucket);
        return NULL;
    }
    bucket->references = 1;
    bucket->owner = c;
    ++c->references;
    return bucket;
}

API void *xl_grid_owner(void *handle) { return ((GridBucket *)handle)->owner; }

API void xl_grid_bucket_close(void *handle)
{
    GridBucket *bucket = handle;
    if (!bucket || --bucket->references) return;
    mongoc_collection_destroy(bucket->chunks);
    mongoc_gridfs_bucket_destroy(bucket->bucket);
    xl_mongo_close(bucket->owner);
    free(bucket);
}

API void *xl_grid_find(void *handle, const char *filter, const char *options)
{
    GridBucket *bucket = handle;
    MongoConnection *c = bucket->owner;
    mongo_clear(c);
    bson_t *query = mongo_parse(c, filter);
    if (!query) return NULL;
    bson_t *opts = mongo_options(c, options);
    void *result = NULL;
    if (opts) result = mongo_cursor(c, mongoc_gridfs_bucket_find(bucket->bucket, query, opts));
    bson_destroy(query);
    bson_destroy(opts);
    return result;
}

static const bson_value_t *file_id(MongoConnection *c, const bson_t *document, bson_iter_t *iter)
{
    if (bson_iter_init_find(iter, document, "_id")) return bson_iter_value(iter);
    mongo_report(c, "Expected a GridFS document containing _id");
    return NULL;
}

API void *xl_grid_delete(void *handle, void *document)
{
    GridBucket *bucket = handle;
    MongoConnection *c = bucket->owner;
    mongo_clear(c);
    bson_iter_t iter;
    const bson_value_t *id = file_id(c, document, &iter);
    if (id && !mongoc_gridfs_bucket_delete_by_id(bucket->bucket, id, &c->error) && !c->error.code)
        mongo_report(c, "GridFS delete failed");
    return NULL;
}

// The driver's abort deletes every chunk with this files_id. Refuse both
// completed files and orphan chunks before opening a caller-named upload.
// This check cannot reserve a name against other clients.
static bool grid_id_unused(GridBucket *bucket, const bson_t *key, bool chunks)
{
    MongoConnection *c = bucket->owner;
    bson_t filter = BSON_INITIALIZER, options = BSON_INITIALIZER, projection = BSON_INITIALIZER;
    bool ok = BSON_APPEND_DOCUMENT(&filter, chunks ? "files_id" : "_id", key) &&
              BSON_APPEND_INT32(&options, "limit", 1) && BSON_APPEND_INT32(&projection, "_id", 1) &&
              BSON_APPEND_DOCUMENT(&options, "projection", &projection);
    mongoc_cursor_t *cursor = NULL;
    if (ok) {
        cursor = chunks ? mongoc_collection_find_with_opts(bucket->chunks, &filter, &options, NULL) :
                          mongoc_gridfs_bucket_find(bucket->bucket, &filter, &options);
    }
    const bson_t *row = NULL;
    if (!cursor) {
        mongo_report(c, "Cannot check GridFS identifier");
        ok = false;
    } else if (mongoc_cursor_next(cursor, &row)) {
        mongo_report(c, chunks ? "GridFS identifier already has chunks" : "GridFS file identifier already exists");
        ok = false;
    } else if (mongoc_cursor_error(cursor, &c->error)) {
        ok = false;
    }
    mongoc_cursor_destroy(cursor);
    bson_destroy(&projection);
    bson_destroy(&options);
    bson_destroy(&filter);
    return ok;
}

static bson_t *grid_prepare_id(GridBucket *bucket, const bson_value_t *id)
{
    bson_t *key = bson_new();
    if (!BSON_APPEND_VALUE(key, "$eq", id)) {
        mongo_report(bucket->owner, "Cannot encode GridFS identifier");
        goto failed;
    }
    for (GridFile *other = bucket->active; other; other = other->next) {
        if (bson_equal(other->active_key, key)) {
            mongo_report(bucket->owner, "GridFS upload identifier already active");
            goto failed;
        }
    }
    if (grid_id_unused(bucket, key, false) && grid_id_unused(bucket, key, true)) return key;
failed:
    bson_destroy(key);
    return NULL;
}

static GridFile *grid_upload(GridBucket *bucket, const char *name, const char *options, const bson_t *document)
{
    MongoConnection *c = bucket->owner;
    mongo_clear(c);
    bson_t *opts = mongo_options(c, options);
    if (!opts) return NULL;
    GridFile *file = calloc(1, sizeof(*file));
    if (file && document) {
        bson_iter_t iter;
        const bson_value_t *id = file_id(c, document, &iter);
        if (id) file->active_key = grid_prepare_id(bucket, id);
        if (file->active_key) {
            file->stream = mongoc_gridfs_bucket_open_upload_stream_with_id(
                bucket->bucket, id, name, opts, &c->error);
            if (file->stream) {
                bson_value_copy(id, &file->id);
                file->next = bucket->active;
                bucket->active = file;
            }
        }
    } else if (file) {
        file->stream = mongoc_gridfs_bucket_open_upload_stream(bucket->bucket, name, opts, &file->id, &c->error);
    }
    bson_destroy(opts);
    if (!file || !file->stream) {
        if (!c->error.code) mongo_report(c, "Cannot initialize GridFS upload");
        if (file) bson_destroy(file->active_key);
        free(file);
        return NULL;
    }
    file->upload = true;
    file->bucket = bucket;
    ++bucket->references;
    return file;
}

API void *xl_grid_upload(void *handle, const char *name, const char *options)
{
    return grid_upload(handle, name, options, NULL);
}

API void *xl_grid_upload_id(void *handle, void *document, const char *name, const char *options)
{
    if (!document) {
        GridBucket *bucket = handle;
        mongo_clear(bucket->owner);
        mongo_report(bucket->owner, "Missing GridFS identifier");
        return NULL;
    }
    return grid_upload(handle, name, options, document);
}

API void *xl_grid_download(void *handle, void *document)
{
    GridBucket *bucket = handle;
    MongoConnection *c = bucket->owner;
    mongo_clear(c);
    bson_iter_t iter;
    const bson_value_t *id = file_id(c, document, &iter);
    if (!id) return NULL;
    GridFile *file = calloc(1, sizeof(*file));
    if (file) file->stream = mongoc_gridfs_bucket_open_download_stream(bucket->bucket, id, &c->error);
    if (!file || !file->stream) {
        if (!c->error.code) mongo_report(c, "Cannot initialize GridFS download");
        free(file);
        return NULL;
    }
    file->bucket = bucket;
    ++bucket->references;
    return file;
}

API void *xl_grid_client(void *handle) { return ((GridFile *)handle)->bucket->owner; }

static void stream_error(GridFile *file)
{
    MongoConnection *c = file->bucket->owner;
    if (!mongoc_gridfs_bucket_stream_error(file->stream, &c->error)) mongo_report(c, "GridFS stream failed");
}

API int64_t xl_grid_write(void *handle, xbytesview bytes)
{
    GridFile *file = handle;
    MongoConnection *c = file->bucket->owner;
    mongo_clear(c);
    if (!file->upload || file->ended) {
        mongo_report(c, "Expected an active upload");
        return -1;
    }
    if (file->failed) {
        stream_error(file);
        return -1;
    }
    if (!bytes.Size) return 0;
    ssize_t n = mongoc_stream_write(file->stream, (void *)bytes.Data, bytes.Size, 0);
    if (n < 0) {
        // A failed custom write can mean another client already owns chunk
        // zero. Never follow this error with a delete-by-ID abort.
        if (file->active_key) file->failed = true;
        stream_error(file);
    }
    return n;
}

API int64_t xl_grid_read(void *handle, unsigned int size)
{
    GridFile *file = handle;
    MongoConnection *c = file->bucket->owner;
    mongo_clear(c);
    file->available = 0;
    if (file->upload || !size || file->ended) {
        mongo_report(c, "Expected an active download and a positive read size");
        return -1;
    }
    if (size > file->capacity) {
        uint8_t *data = realloc(file->buffer, size);
        if (!data) {
            mongo_report(c, "Cannot allocate GridFS read buffer");
            return -1;
        }
        file->buffer = data;
        file->capacity = size;
    }
    ssize_t n = mongoc_stream_read(file->stream, file->buffer, size, 1, 0);
    if (n < 0) stream_error(file);
    else file->available = (size_t)n;
    return n;
}

API xbytesview xl_grid_buffer(void *handle)
{
    GridFile *file = handle;
    return (xbytesview){file->buffer, file->available};
}

static void *grid_reply_id(MongoConnection *c, const bson_value_t *id)
{
    bson_t result = BSON_INITIALIZER;
    void *json = NULL;
    if (BSON_APPEND_VALUE(&result, "_id", id)) json = mongo_json(c, &result);
    else mongo_report(c, "Cannot encode GridFS file ID");
    bson_destroy(&result);
    return json;
}

// libmongoc 2.5.10 borrows this adapter synchronously. Its bucket helpers
// perform one-buffer reads and writes and never close the caller's stream.
typedef struct {
    mongoc_stream_t stream;
    XlBsonRead read;
    XlGridWrite write;
    void *user;
} GridTransfer;

static ssize_t BSON_CALL grid_input(mongoc_stream_t *stream, mongoc_iovec_t *iov, size_t count,
                                    size_t minimum, int32_t timeout)
{
    (void)timeout;
    GridTransfer *t = (GridTransfer *)stream;
    if (!iov || count != 1 || minimum > 1 || iov->iov_len > INT_MAX || !t->read) return -1;
    int capacity = (int)iov->iov_len;
    int n = t->read(t->user, iov->iov_base, capacity);
    return n >= 0 && n <= capacity ? n : -1;
}

static ssize_t BSON_CALL grid_output(mongoc_stream_t *stream, mongoc_iovec_t *iov,
                                     size_t count, int32_t timeout)
{
    (void)timeout;
    GridTransfer *t = (GridTransfer *)stream;
    if (!iov || count != 1 || iov->iov_len > INT_MAX || !t->write) return -1;
    int size = (int)iov->iov_len;
    int n = t->write(t->user, (const uint8_t *)iov->iov_base, size);
    // The driver only checks for negative writes. Do not silently drop a suffix.
    return n == size ? n : -1;
}

// A callback may run another operation on the client. Keep the transfer's
// result independent of that operation's error and optional reply document.
static void grid_transfer_result(MongoConnection *c, bool ok, const bson_error_t *error)
{
    mongo_clear(c);
    if (!ok) {
        if (error->code) c->error = *error;
        else mongo_report(c, "GridFS transfer failed");
    }
}

API void *xl_grid_upload_from(void *handle, void *document, const char *name, const char *options,
                              XlBsonRead read, void *user)
{
    GridBucket *bucket = handle;
    MongoConnection *c = bucket->owner;
    mongo_clear(c);
    if (!read) {
        mongo_report(c, "Missing GridFS input");
        return NULL;
    }
    bson_t *opts = mongo_options(c, options);
    if (!opts) return NULL;
    GridTransfer t = {0};
    t.stream.readv = grid_input;
    t.read = read;
    t.user = user;
    bson_value_t saved = {0};
    bson_error_t error = {0};
    bool ok;
    if (document) {
        bson_iter_t iter;
        const bson_value_t *id = file_id(c, document, &iter);
        bson_t *key = id ? grid_prepare_id(bucket, id) : NULL;
        if (!key) {
            bson_destroy(opts);
            return NULL;
        }
        bson_destroy(key);
        // The callback may close or modify the caller's document.
        bson_value_copy(id, &saved);
        ok = mongoc_gridfs_bucket_upload_from_stream_with_id(
            bucket->bucket, &saved, name, &t.stream, opts, &error);
    } else {
        ok = mongoc_gridfs_bucket_upload_from_stream(
            bucket->bucket, name, &t.stream, opts, &saved, &error);
    }
    bson_destroy(opts);
    grid_transfer_result(c, ok, &error);
    void *json = ok ? grid_reply_id(c, &saved) : NULL;
    if (saved.value_type != BSON_TYPE_EOD) bson_value_destroy(&saved);
    return json;
}

API void xl_grid_download_to(void *handle, void *document, XlGridWrite write, void *user)
{
    GridBucket *bucket = handle;
    MongoConnection *c = bucket->owner;
    mongo_clear(c);
    if (!write || !document) {
        mongo_report(c, "Missing GridFS output or identifier");
        return;
    }
    bson_iter_t iter;
    const bson_value_t *id = file_id(c, document, &iter);
    if (!id) return;
    GridTransfer t = {0};
    t.stream.writev = grid_output;
    t.write = write;
    t.user = user;
    bson_value_t saved;
    bson_value_copy(id, &saved);
    bson_error_t error = {0};
    bool ok = mongoc_gridfs_bucket_download_to_stream(bucket->bucket, &saved, &t.stream, &error);
    bson_value_destroy(&saved);
    grid_transfer_result(c, ok, &error);
}

API void *xl_grid_finish(void *handle)
{
    GridFile *file = handle;
    MongoConnection *c = file->bucket->owner;
    mongo_clear(c);
    file->ended = true;
    if (mongoc_stream_close(file->stream)) {
        stream_error(file);
        return NULL;
    }
    if (!file->upload) return NULL;
    return grid_reply_id(c, &file->id);
}

API void *xl_grid_abort(void *handle)
{
    GridFile *file = handle;
    MongoConnection *c = file->bucket->owner;
    mongo_clear(c);
    if (!file->upload) mongo_report(c, "Only an upload can be aborted");
    else if (file->failed) stream_error(file);
    else {
        file->ended = true;
        if (!mongoc_gridfs_bucket_abort_upload(file->stream)) stream_error(file);
    }
    return NULL;
}

API void xl_grid_close(void *handle)
{
    GridFile *file = handle;
    if (!file) return;
    if (file->upload) {
        if (file->active_key) {
            GridFile **at = &file->bucket->active;
            while (*at && *at != file) at = &(*at)->next;
            if (*at) *at = file->next;
            bson_destroy(file->active_key);
        }
        if (!file->ended && !file->failed) mongoc_gridfs_bucket_abort_upload(file->stream);
        bson_value_destroy(&file->id);
    }
    mongoc_stream_destroy(file->stream);
    free(file->buffer);
    xl_grid_bucket_close(file->bucket);
    free(file);
}

#include "mongodb_grid_store.inc"
