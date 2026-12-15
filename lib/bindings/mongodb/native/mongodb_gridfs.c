#include "mongodb_internal.h"
#include "../include/mongodb_binding_abi.h"

typedef struct {
    mongoc_gridfs_bucket_t *bucket;
    MongoConnection *owner;
    size_t references;
} GridBucket;

typedef struct {
    GridBucket *bucket;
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
    GridBucket *bucket = calloc(1, sizeof(*bucket));
    mongoc_database_t *db = mongoc_client_get_database(c->client, database);
    if (bucket && db) bucket->bucket = mongoc_gridfs_bucket_new(db, opts, NULL, &c->error);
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

API void *xl_grid_upload(void *handle, const char *name, const char *options)
{
    GridBucket *bucket = handle;
    MongoConnection *c = bucket->owner;
    mongo_clear(c);
    bson_t *opts = mongo_options(c, options);
    if (!opts) return NULL;
    GridFile *file = calloc(1, sizeof(*file));
    if (file) file->stream = mongoc_gridfs_bucket_open_upload_stream(bucket->bucket, name, opts, &file->id, &c->error);
    bson_destroy(opts);
    if (!file || !file->stream) {
        if (!c->error.code) mongo_report(c, "Cannot initialize GridFS upload");
        free(file);
        return NULL;
    }
    file->upload = true;
    file->bucket = bucket;
    ++bucket->references;
    return file;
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
    if (!bytes.Size) return 0;
    ssize_t n = mongoc_stream_write(file->stream, (void *)bytes.Data, bytes.Size, 0);
    if (n < 0) stream_error(file);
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
    bson_t result = BSON_INITIALIZER;
    void *json = NULL;
    if (BSON_APPEND_VALUE(&result, "_id", &file->id)) json = mongo_json(c, &result);
    else mongo_report(c, "Cannot encode GridFS file ID");
    bson_destroy(&result);
    return json;
}

API void *xl_grid_abort(void *handle)
{
    GridFile *file = handle;
    MongoConnection *c = file->bucket->owner;
    mongo_clear(c);
    if (!file->upload) mongo_report(c, "Only an upload can be aborted");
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
        if (!file->ended) mongoc_gridfs_bucket_abort_upload(file->stream);
        bson_value_destroy(&file->id);
    }
    mongoc_stream_destroy(file->stream);
    free(file->buffer);
    xl_grid_bucket_close(file->bucket);
    free(file);
}
