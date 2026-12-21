// Random-access GridFS (the pre-bucket driver API). Lists only borrow the
// store and entries returned by next() are separately owned. Each retains
// the store here, even when the public connection has already been closed.
typedef struct GridEntry GridEntry;
typedef struct {
    MongoConnection *owner;
    mongoc_gridfs_t *fs;
    GridEntry *active;
    size_t references;
} GridStore;

struct GridEntry {
    GridStore *store;
    mongoc_gridfs_file_t *file;
    GridEntry *next;
    uint8_t *data;
    size_t capacity, length;
    bool may_set_id, dirty, failed;
};

typedef struct {
    GridStore *store;
    mongoc_gridfs_file_list_t *list;
    bool ended;
} GridMatches;

API void *xl_store_open(void *handle, const char *db, const char *prefix)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    // The pinned SDK asserts that prefix_len + sizeof(".chunks") < 128.
    if (c->session || !*db || !*prefix || strlen(prefix) >= 120) {
        mongo_report(c, "GridFS needs a client without a session, a database and a 1..119 byte prefix");
        return NULL;
    }
    GridStore *s = calloc(1, sizeof(*s));
    if (s) s->fs = mongoc_client_get_gridfs(c->client, db, prefix, &c->error);
    if (!s || !s->fs) {
        if (!c->error.code) mongo_report(c, "Cannot open GridFS store");
        free(s);
        return NULL;
    }
    s->references = 1;
    s->owner = c;
    ++c->references;
    return s;
}

API void *xl_store_owner(void *handle) { return ((GridStore *)handle)->owner; }

API void xl_store_close(void *handle)
{
    GridStore *s = handle;
    if (!s || --s->references) return;
    mongoc_gridfs_destroy(s->fs);
    xl_mongo_close(s->owner);
    free(s);
}

API void *xl_store_collection(void *handle, bool chunks)
{
    GridStore *s = handle;
    mongoc_collection_t *borrowed = chunks ? mongoc_gridfs_get_chunks(s->fs) : mongoc_gridfs_get_files(s->fs);
    return mongo_copy_grid_collection(s->owner, borrowed);
}

API void xl_store_erase(void *handle, bool drop, const char *name)
{
    GridStore *s = handle;
    MongoConnection *c = s->owner;
    mongo_clear(c);
    if (s->references != 1) {
        mongo_report(c, "Close GridFS lists and entries before bulk removal");
        return;
    }
    bool ok = drop ? mongoc_gridfs_drop(s->fs, &c->error) :
                     mongoc_gridfs_remove_by_filename(s->fs, name, &c->error);
    if (!ok && !c->error.code) mongo_report(c, "Cannot remove GridFS records");
}

static GridEntry *grid_attach(GridStore *s, GridEntry *e, mongoc_gridfs_file_t *file)
{
    if (!file) {
        free(e);
        return NULL;
    }
    const bson_value_t *id = mongoc_gridfs_file_get_id(file);
    int32_t size = mongoc_gridfs_file_get_chunk_size(file);
    int64_t length = mongoc_gridfs_file_get_length(file);
    // A projection can omit required fields. In particular, the driver
    // will divide by chunkSize in seek() before it checks the file.
    if (!id || id->value_type == BSON_TYPE_EOD || size <= 0 || size > 16 * 1024 * 1024 ||
        length < 0 || length / size > INT32_MAX) {
        mongo_report(s->owner, "Incomplete or invalid GridFS file record");
        mongoc_gridfs_file_destroy(file);
        free(e);
        return NULL;
    }
    e->file = file;
    e->store = s;
    e->next = s->active;
    s->active = e;
    ++s->references;
    return e;
}

static GridEntry *grid_allocate(GridStore *s)
{
    mongo_clear(s->owner);
    GridEntry *e = calloc(1, sizeof(*e));
    if (!e) mongo_report(s->owner, "Cannot allocate GridFS entry");
    return e;
}

API void *xl_entry_owner(void *handle) { return ((GridEntry *)handle)->store->owner; }

API void xl_entry_close(void *handle)
{
    GridEntry *e = handle;
    if (!e) return;
    GridStore *s = e->store;
    GridEntry **link = &s->active;
    while (*link != e) link = &(*link)->next;
    *link = e->next;
    mongoc_gridfs_file_destroy(e->file);
    free(e->data);
    free(e);
    xl_store_close(s);
}

// The SDK calls mongoc_stream_failed on success. The callback and
// its input buffer live only until create_file_from_stream returns.
static void BSON_CALL grid_release_input(mongoc_stream_t *stream) { (void)stream; }

API void *xl_store_new_file(void *handle, const char *name, unsigned int chunk)
{
    GridStore *s = handle;
    GridEntry *e = grid_allocate(s);
    if (!e) return NULL;
    mongoc_gridfs_file_opt_t opt = {0};
    opt.filename = name;
    opt.chunk_size = chunk;
    e->dirty = e->may_set_id = true;
    mongoc_gridfs_file_t *file = mongoc_gridfs_create_file(s->fs, &opt);
    if (!file) mongo_report(s->owner, "Cannot create GridFS file");
    return grid_attach(s, e, file);
}

// First allocate the outer entry in xlang, so an exception reraised
// after the synchronous read callback cannot lose the returned file.
API void xl_entry_import(void *handle, XlBsonRead read, void *user)
{
    GridEntry *e = handle;
    GridStore *s = e->store;
    mongoc_gridfs_file_opt_t opt = {0};
    opt.filename = mongoc_gridfs_file_get_filename(e->file);
    opt.chunk_size = (uint32_t)mongoc_gridfs_file_get_chunk_size(e->file);
    GridTransfer t = {0};
    t.stream.readv = grid_input;
    t.stream.failed = grid_release_input;
    t.read = read;
    t.user = user;
    e->may_set_id = false;
    mongoc_gridfs_file_t *file = mongoc_gridfs_create_file_from_stream(s->fs, &t.stream, &opt);
    mongo_clear(s->owner);
    if (!file) {
        e->failed = true;
        mongo_report(s->owner, "GridFS stream import failed, check for partially written chunks");
        return;
    }
    mongoc_gridfs_file_destroy(e->file);
    e->file = file;
}

API void *xl_store_one(void *handle, bool by_name, const char *text, const char *options)
{
    GridStore *s = handle;
    MongoConnection *c = s->owner;
    GridEntry *e = grid_allocate(s);
    if (!e) return NULL;
    mongoc_gridfs_file_t *file = NULL;
    if (by_name) {
        file = mongoc_gridfs_find_one_by_filename(s->fs, text, &c->error);
    } else {
        bson_t *filter = mongo_parse(c, text);
        bson_t *opts = filter ? mongo_options(c, options) : NULL;
        if (opts) file = mongoc_gridfs_find_one_with_opts(s->fs, filter, opts, &c->error);
        bson_destroy(filter);
        bson_destroy(opts);
    }
    return grid_attach(s, e, file);
}

API void *xl_store_matches(void *handle, const char *text, const char *options)
{
    GridStore *s = handle;
    MongoConnection *c = s->owner;
    mongo_clear(c);
    bson_t *filter = mongo_parse(c, text);
    bson_t *opts = filter ? mongo_options(c, options) : NULL;
    GridMatches *m = opts ? calloc(1, sizeof(*m)) : NULL;
    if (m) m->list = mongoc_gridfs_find_with_opts(s->fs, filter, opts);
    bson_destroy(filter);
    bson_destroy(opts);
    if (!m || !m->list) {
        if (!c->error.code) mongo_report(c, "Cannot open GridFS file list");
        free(m);
        return NULL;
    }
    m->store = s;
    ++s->references;
    return m;
}

API void *xl_matches_owner(void *handle) { return ((GridMatches *)handle)->store->owner; }

API void xl_matches_close(void *handle)
{
    GridMatches *m = handle;
    if (!m) return;
    mongoc_gridfs_file_list_destroy(m->list);
    xl_store_close(m->store);
    free(m);
}

API void *xl_matches_next(void *handle)
{
    GridMatches *m = handle;
    MongoConnection *c = m->store->owner;
    mongo_clear(c);
    if (m->ended) return NULL;
    GridEntry *e = grid_allocate(m->store);
    if (!e) return NULL;
    mongoc_gridfs_file_t *file = mongoc_gridfs_file_list_next(m->list);
    if (!file) {
        m->ended = true;
        mongoc_gridfs_file_list_error(m->list, &c->error);
    }
    return grid_attach(m->store, e, file);
}

// Export a complete BSON snapshot. Only the temporary native pointers are
// borrowed. A missing optional field stays absent instead of turning into "".
API bool xl_entry_info(void *handle, void *target)
{
    GridEntry *e = handle;
    bson_t *doc = target;
    mongoc_gridfs_file_t *f = e->file;
    const char *name = mongoc_gridfs_file_get_filename(f);
    const char *type = mongoc_gridfs_file_get_content_type(f);
    const char *md5 = mongoc_gridfs_file_get_md5(f);
    const bson_t *aliases = mongoc_gridfs_file_get_aliases(f);
    const bson_t *metadata = mongoc_gridfs_file_get_metadata(f);
    return BSON_APPEND_VALUE(doc, "_id", mongoc_gridfs_file_get_id(f)) &&
           BSON_APPEND_INT64(doc, "length", mongoc_gridfs_file_get_length(f)) &&
           BSON_APPEND_INT32(doc, "chunkSize", mongoc_gridfs_file_get_chunk_size(f)) &&
           BSON_APPEND_DATE_TIME(doc, "uploadDate", mongoc_gridfs_file_get_upload_date(f)) &&
           (!name || BSON_APPEND_UTF8(doc, "filename", name)) &&
           (!type || BSON_APPEND_UTF8(doc, "contentType", type)) &&
           (!md5 || BSON_APPEND_UTF8(doc, "md5", md5)) &&
           (!aliases || BSON_APPEND_ARRAY(doc, "aliases", aliases)) &&
           (!metadata || BSON_APPEND_DOCUMENT(doc, "metadata", metadata));
}

static bool grid_ready(GridEntry *e)
{
    MongoConnection *c = e->store->owner;
    mongo_clear(c);
    if (!e->failed) return true;
    mongo_report(c, "Reopen the GridFS file after a failed write, seek or save");
    return false;
}

static void grid_entry_error(GridEntry *e, bool failed)
{
    MongoConnection *c = e->store->owner;
    if (failed) e->failed = true;
    if (!mongoc_gridfs_file_error(e->file, &c->error)) mongo_report(c, "GridFS file operation failed");
}

// _id is copied by the SDK. Allow replacement of the initial OID once,
// before a write or save could have published data under the old key.
API void xl_entry_id(void *handle, void *document)
{
    GridEntry *e = handle;
    GridStore *s = e->store;
    MongoConnection *c = s->owner;
    if (!grid_ready(e)) return;
    if (!e->may_set_id) {
        mongo_report(c, "Set the GridFS identifier once on a new empty file");
        return;
    }
    bson_iter_t iter;
    const bson_value_t *id = file_id(c, document, &iter);
    if (!id) return;
    if (id->value_type == BSON_TYPE_ARRAY || id->value_type == BSON_TYPE_REGEX ||
        id->value_type == BSON_TYPE_UNDEFINED) {
        mongo_report(c, "Invalid GridFS identifier type");
        return;
    }
    bson_t key = BSON_INITIALIZER;
    if (!BSON_APPEND_VALUE(&key, "$eq", id)) {
        mongo_report(c, "Cannot encode GridFS identifier");
        goto done;
    }
    for (GridEntry *other = s->active; other; other = other->next) {
        if (other == e) continue;
        bson_t item = BSON_INITIALIZER;
        bool ok = BSON_APPEND_VALUE(&item, "$eq", mongoc_gridfs_file_get_id(other->file)) && !bson_equal(&item, &key);
        bson_destroy(&item);
        if (!ok) {
            mongo_report(c, "GridFS identifier already in use");
            goto done;
        }
    }
    // These checks also find orphaned chunks, but cannot reserve an ID
    // against concurrent writes from an independent client.
    for (int chunks = 0; chunks <= 1; ++chunks) {
        mongoc_collection_t *coll = chunks ? mongoc_gridfs_get_chunks(s->fs) : mongoc_gridfs_get_files(s->fs);
        bson_t filter = BSON_INITIALIZER;
        bool ok = BSON_APPEND_DOCUMENT(&filter, chunks ? "files_id" : "_id", &key);
        int64_t count = ok ? mongoc_collection_count_documents(coll, &filter, NULL, NULL, NULL, &c->error) : -1;
        bson_destroy(&filter);
        if (count != 0) {
            if (!c->error.code) mongo_report(c, "GridFS identifier unavailable");
            goto done;
        }
    }
    if (mongoc_gridfs_file_set_id(e->file, id, &c->error)) e->may_set_id = false;
    else if (!c->error.code) mongo_report(c, "Cannot set GridFS identifier");
done:
    bson_destroy(&key);
}

API void xl_entry_string(void *handle, int field, const char *value)
{
    GridEntry *e = handle;
    if (!grid_ready(e)) return;
    if (field == 0) mongoc_gridfs_file_set_filename(e->file, value);
    else if (field == 1) mongoc_gridfs_file_set_content_type(e->file, value);
    else mongoc_gridfs_file_set_md5(e->file, value);
    e->dirty = true;
}

API void xl_entry_document(void *handle, bool aliases, void *doc)
{
    GridEntry *e = handle;
    if (!grid_ready(e)) return;
    if (aliases) {
        bson_iter_t it;
        uint32_t index = 0;
        if (!bson_iter_init(&it, doc)) {
            mongo_report(e->store->owner, "Invalid GridFS aliases");
            return;
        }
        while (bson_iter_next(&it)) {
            char buffer[16];
            const char *key;
            bson_uint32_to_string(index++, &key, buffer, sizeof buffer);
            if (strcmp(key, bson_iter_key(&it)) || !BSON_ITER_HOLDS_UTF8(&it)) {
                mongo_report(e->store->owner, "Expected a BSON array of GridFS alias strings");
                return;
            }
        }
        mongoc_gridfs_file_set_aliases(e->file, doc);
    } else {
        mongoc_gridfs_file_set_metadata(e->file, doc);
    }
    e->dirty = true;
}

API int64_t xl_entry_length(void *handle) { return mongoc_gridfs_file_get_length(((GridEntry *)handle)->file); }
API int64_t xl_entry_tell(void *handle) { return (int64_t)mongoc_gridfs_file_tell(((GridEntry *)handle)->file); }

API void xl_entry_seek(void *handle, int64_t delta, int origin)
{
    GridEntry *e = handle;
    if (!grid_ready(e)) return;
    int64_t base = origin == 0 ? 0 : origin == 1 ? xl_entry_tell(e) : xl_entry_length(e);
    // On a chunk-number overflow the SDK changes pos and *then* fails.
    if (origin < 0 || origin > 2 || delta < -base || delta > INT64_MAX - base ||
        (base + delta) / mongoc_gridfs_file_get_chunk_size(e->file) > INT32_MAX) {
        mongo_report(e->store->owner, "Invalid GridFS seek");
        return;
    }
    int whence = origin == 0 ? SEEK_SET : origin == 1 ? SEEK_CUR : SEEK_END;
    if (mongoc_gridfs_file_seek(e->file, delta, whence) < 0) grid_entry_error(e, true);
}

API int64_t xl_entry_write(void *handle, xbytesview bytes)
{
    GridEntry *e = handle;
    if (!grid_ready(e)) return -1;
    if (!bytes.Size) return 0;
    int64_t position = xl_entry_tell(e);
    if (bytes.Size > INT_MAX || (position + (int64_t)bytes.Size) / mongoc_gridfs_file_get_chunk_size(e->file) > INT32_MAX) {
        mongo_report(e->store->owner, "GridFS write exceeds chunk range");
        return -1;
    }
    e->may_set_id = false;
    e->dirty = true;
    mongoc_iovec_t iov;
    iov.iov_base = (void *)bytes.Data;
    iov.iov_len = (unsigned int)bytes.Size;
    ssize_t n = mongoc_gridfs_file_writev(e->file, &iov, 1, 0);
    if (n < 0) grid_entry_error(e, true);
    return n;
}

API int64_t xl_entry_read(void *handle, unsigned int size, unsigned int minimum)
{
    GridEntry *e = handle;
    e->length = 0;
    if (!grid_ready(e)) return -1;
    if (e->dirty) {
        mongo_report(e->store->owner, "Save the GridFS file before reading it");
        return -1;
    }
    int64_t left = xl_entry_length(e) - xl_entry_tell(e);
    if (left <= 0 || !size) return 0;
    if (size > left) size = (unsigned int)left;
    if (minimum > size) minimum = size;
    if (size > e->capacity) {
        uint8_t *data = realloc(e->data, size);
        if (!data) {
            mongo_report(e->store->owner, "Cannot allocate GridFS read buffer");
            return -1;
        }
        e->data = data;
        e->capacity = size;
    }
    mongoc_iovec_t iov;
    iov.iov_base = (void *)e->data;
    iov.iov_len = size;
    ssize_t n = mongoc_gridfs_file_readv(e->file, &iov, 1, minimum, 0);
    if (n < 0) grid_entry_error(e, false);
    else e->length = (size_t)n;
    return n;
}

API xbytesview xl_entry_buffer(void *handle)
{
    GridEntry *e = handle;
    return (xbytesview){e->data, e->length};
}

API void xl_entry_save(void *handle)
{
    GridEntry *e = handle;
    if (!grid_ready(e)) return;
    e->may_set_id = false;
    // libmongoc clears is_dirty even after a failed files update.
    // Don't report success on a later save that silently skipped it.
    if (!mongoc_gridfs_file_save(e->file)) grid_entry_error(e, true);
    else e->dirty = false;
}

API void xl_entry_remove(void *handle)
{
    GridEntry *e = handle;
    MongoConnection *c = e->store->owner;
    mongo_clear(c);
    if (!mongoc_gridfs_file_remove(e->file, &c->error) && !c->error.code)
        mongo_report(c, "Cannot remove GridFS file");
}

// mongoc_stream_gridfs_new borrows the file, and stream destruction calls
// save. Only allow export of an already saved file, with no pending writes.
API void xl_entry_export(void *handle, unsigned int size, XlGridWrite writer, void *user)
{
    GridEntry *e = handle;
    MongoConnection *c = e->store->owner;
    if (!grid_ready(e)) return;
    if (e->dirty || !writer || !size || size > INT_MAX) {
        mongo_report(c, "Save the GridFS file before exporting");
        return;
    }
    uint8_t *buffer = malloc(size);
    mongoc_stream_t *stream = buffer ? mongoc_stream_gridfs_new(e->file) : NULL;
    if (!stream) {
        free(buffer);
        mongo_report(c, "Cannot allocate GridFS stream");
        return;
    }
    mongo_clear(c);
    while (xl_entry_tell(e) < xl_entry_length(e)) {
        ssize_t n = mongoc_stream_read(stream, buffer, size, 1, 0);
        if (n <= 0) {
            grid_entry_error(e, false);
            break;
        }
        int consumed = writer(user, buffer, (int)n);
        mongo_clear(c);
        if (consumed != n) {
            mongo_report(c, "Short write to GridFS output");
            break;
        }
    }
    mongoc_stream_destroy(stream);
    free(buffer);
}
