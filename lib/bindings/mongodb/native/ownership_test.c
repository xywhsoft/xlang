/* Linux-only sanitizer fixture. Build as a separate shared object and a
 * small executable so process initialization follows the normal loader path. */
#ifdef XL_MONGO_TEST_MAIN
int mongo_test_ownership(void);
int main(void) { return mongo_test_ownership(); }
#else
#define _GNU_SOURCE
#include <assert.h>
#include <stdlib.h>

static int fail_next;
static void *test_calloc(size_t n, size_t size)
{
    if (!fail_next) return calloc(n, size);
    fail_next = 0;
    return NULL;
}

#define calloc test_calloc
#include "mongodb_binding.c"
#include "mongodb_operations.c"
#include "mongodb_bson.c"
#include "mongodb_gridfs.c"
#undef calloc

int mongo_test_ownership(void)
{
    const char *uri = getenv("XLANG_MONGODB_URI");
    const char *db = getenv("XLANG_MONGODB_TEST_DB");
    assert(uri && db && *db);
    fail_next = 1;
    assert(!xl_mongo_open(uri));
    fail_next = 1;
    assert(!xl_mongo_pool_open(uri));
    MongoPool *pool = xl_mongo_pool_open(uri);
    assert(pool && !xl_mongo_pool_error(pool));
    xl_mongo_pool_max_size(pool, 1);
    fail_next = 1;
    assert(!xl_mongo_try_pop(pool) && pool->references == 1);

    for (int i = 0; i < 20; i++) {
        MongoConnection *c = xl_mongo_try_pop(pool);
        assert(xl_mongo_ready(c) && pool->references == 2);
        fail_next = 1;
        assert(!xl_mongo_session(c) && c->references == 1);
        fail_next = 1;
        assert(!xl_mongo_query(c, db, "lifetime", "{}", "{}") && c->references == 1);
        fail_next = 1;
        assert(!xl_grid_bucket(c, db, "{}") && c->references == 1);
        GridBucket *bucket = xl_grid_bucket(c, db, "{}");
        assert(bucket && c->references == 2);
        fail_next = 1;
        assert(!xl_grid_upload(bucket, "unused", "{}") && bucket->references == 1);
        bson_t file = BSON_INITIALIZER;
        assert(BSON_APPEND_INT32(&file, "_id", 1));
        fail_next = 1;
        assert(!xl_grid_download(bucket, &file) && bucket->references == 1);
        bson_destroy(&file);
        xl_grid_bucket_close(bucket);

        MongoConnection *session = xl_mongo_session(c);
        assert(xl_mongo_ready(session) && c->references == 2);
        MongoCursor *cursor = xl_mongo_query(session, db, "lifetime", "{}", "{\"limit\":1}");
        assert(cursor && session->references == 2);
        xl_mongo_close(c);
        xl_mongo_close(session);
        MongoConnection *unavailable = xl_mongo_try_pop(pool);
        assert(unavailable && !xl_mongo_ready(unavailable));
        xl_mongo_close(unavailable);
        void *json = xl_mongo_next(cursor);
        assert(!xl_mongo_error_code(xl_mongo_cursor_owner(cursor)));
        xl_mongo_free(json);
        xl_mongo_cursor_close(cursor);
        assert(pool->references == 1);

        bson_t *doc = xl_bson_parse("{\"x\":1}", 7);
        assert(doc);
        bson_iter_t *iter = xl_bson_fields(doc);
        bson_destroy(doc);
        assert(iter && bson_iter_next(iter) && bson_iter_int32(iter) == 1);
        xl_bson_fields_destroy(iter);
    }
    MongoConnection *last = xl_mongo_try_pop(pool);
    assert(xl_mongo_ready(last));
    xl_mongo_pool_close(pool);
    void *json = xl_mongo_command(last, "admin", "{\"ping\":1}");
    assert(json);
    xl_mongo_free(json);
    xl_mongo_close(last);
    puts("MongoDB native ownership ok");
    return 0;
}
#endif
