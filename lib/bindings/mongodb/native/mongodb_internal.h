#ifndef XL_MONGODB_INTERNAL_H
#define XL_MONGODB_INTERNAL_H

#include <bson/bson.h>
#include <mongoc/mongoc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if BSON_MAJOR_VERSION != 2 || BSON_MINOR_VERSION != 5 || BSON_MICRO_VERSION != 10 || \
    MONGOC_MAJOR_VERSION != 2 || MONGOC_MINOR_VERSION != 5 || MONGOC_MICRO_VERSION != 10
#error Expected the pinned MongoDB C driver 2.5.10 headers
#endif

#if defined(_WIN32) && defined(XL_SERVICE_BUILD_DLL)
#define API __declspec(dllexport)
#else
#define API
#endif

typedef struct {
    bool installed, active, calling;
} MongoOidc;

typedef struct {
    mongoc_client_pool_t *pool;
    MongoOidc oidc;
    bool accepts_oidc;
    struct MongoMonitor *monitor, *logs;
    bool used;
    int wait_ms;
    bson_error_t error;
    size_t references;
} MongoPool;

typedef struct {
    int64_t calls, requested, elapsed, longest;
    int64_t last_requested, last_elapsed, last_start;
} MongoWaitStats;

/* Each session owns a reference to the exact client from which it was
 * created. A cursor retains its connection until the cursor is destroyed. */
typedef struct MongoConnection {
    mongoc_client_t *client;
    struct MongoMonitor *monitor, *logs;
    bson_error_t error;
    bson_t *failure;
    size_t references;
    MongoPool *pool;
    struct MongoPolicy *pool_defaults;
    struct MongoConnection *parent;
    mongoc_client_session_t *session;
    /* Scoped handles own their SDK object and retain the root connection
     * or session. The client and optional session are borrowed from it. */
    mongoc_database_t *database;
    mongoc_collection_t *collection;
    /* A root advances this counter on reset. A session records the root
     * generation at creation, and scoped handles retain that session. */
    uint32_t generation;
    size_t transaction_callbacks;
    bool stream_scope, in_initiator;
    MongoOidc oidc;
    bool watch_waits;
    MongoWaitStats waits;
} MongoConnection;

static inline MongoConnection *mongo_root_client(MongoConnection *c)
{
    while (c->parent) c = c->parent;
    return c;
}

static inline MongoOidc *mongo_owning_oidc(MongoConnection *connection)
{
    MongoConnection *root = mongo_root_client(connection);
    return root->pool ? &root->pool->oidc : &root->oidc;
}

static inline bool mongo_connection_current(MongoConnection *c)
{
    if (!c || !c->client || mongo_root_client(c)->in_initiator || mongo_owning_oidc(c)->calling) return false;
    if (!c->session) return true;
    if (c->database || c->collection) c = c->parent;
    return c->generation == mongo_root_client(c)->generation;
}

void *mongo_copy_grid_collection(MongoConnection *owner, mongoc_collection_t *borrowed);
void mongo_monitor_detach(struct MongoMonitor *monitor);
const mongoc_read_prefs_t *mongo_policy_prefs(void *policy);
const mongoc_write_concern_t *mongo_policy_write(void *policy);
void mongo_restore_policy(MongoConnection *connection);
void xl_mongo_close(void *handle);
/* Keep the iovec and its contents local to one call. The VM may release a
 * bytes argument as soon as the individual add call returns. */
typedef struct {
    size_t total;
    int count, added, used;
    bool writing, submitted;
    mongoc_iovec_t vectors[];
} MongoParts;

void mongo_parts_limit(MongoParts *batch, size_t length);
bool mongo_initialize(void);
void *mongo_cursor(MongoConnection *connection, mongoc_cursor_t *cursor);
void mongo_clear(MongoConnection *connection);
void mongo_report(MongoConnection *connection, const char *message);
void *mongo_json(MongoConnection *connection, const bson_t *document);
void *mongo_result(MongoConnection *connection, bool ok, const bson_t *reply);
bson_t *mongo_parse(MongoConnection *connection, const char *text);
bson_t *mongo_options(MongoConnection *connection, const char *text);
mongoc_collection_t *mongo_collection(MongoConnection *connection, const char *db, const char *name);
#endif
