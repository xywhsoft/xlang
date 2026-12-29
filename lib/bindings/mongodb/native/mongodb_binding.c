#ifndef _WIN32
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#else
#include <winsock2.h>
#include <windows.h>
#endif

#include "mongodb_internal.h"
#include "../include/mongodb_binding_abi.h"

static int process_driver_ready;

/* libmongoc cannot be reinitialized after cleanup. Keep this provider and its
 * dependencies resident across embedded xlang module retirement. */
#ifdef _WIN32
static INIT_ONCE init_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK initialize(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
    (void)once;
    (void)parameter;
    (void)context;
    HMODULE module;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            (LPCSTR)&process_driver_ready, &module)) return TRUE;
    if (atexit(mongoc_cleanup)) return TRUE;
    mongoc_init();
    process_driver_ready = 1;
    return TRUE;
}

static void ensure_process_driver(void)
{
    (void)InitOnceExecuteOnce(&init_once, initialize, NULL, NULL);
}
#else
static pthread_once_t init_once = PTHREAD_ONCE_INIT;
static void initialize(void)
{
    Dl_info info;
    if (!dladdr(&process_driver_ready, &info)) return;
    void *library = dlopen(info.dli_fname, RTLD_NOW | RTLD_LOCAL | RTLD_NODELETE);
    if (!library) return;
    dlclose(library);
    if (atexit(mongoc_cleanup)) return;
    mongoc_init();
    process_driver_ready = 1;
}

static void ensure_process_driver(void)
{
    (void)pthread_once(&init_once, initialize);
}
#endif

bool mongo_initialize(void)
{
    ensure_process_driver();
    return process_driver_ready != 0;
}

void mongo_clear(MongoConnection *connection)
{
    connection->error = (bson_error_t){0};
    bson_destroy(connection->failure);
    connection->failure = NULL;
}

void mongo_report(MongoConnection *connection, const char *message)
{
    connection->error.domain = 0;
    connection->error.code = 1;
    snprintf(connection->error.message, sizeof(connection->error.message), "%s", message);
}

static mongoc_uri_t *parse_uri(const char *text, bson_error_t *error)
{
    if (!mongo_initialize()) {
        bson_set_error(error, 0, 1, "Unable to establish process-wide libmongoc lifetime");
        return NULL;
    }
    return mongoc_uri_new_with_error(text, error);
}

static MongoConnection *new_connection(void)
{
    MongoConnection *c = calloc(1, sizeof(*c));
    if (c) c->references = 1;
    return c;
}

API void *xl_mongo_open(const char *text)
{
    MongoConnection *c = new_connection();
    if (!c) return NULL;
    mongoc_uri_t *uri = parse_uri(text, &c->error);
    if (uri) {
        c->client = mongoc_client_new_from_uri_with_error(uri, &c->error);
        mongoc_uri_destroy(uri);
    }
    return c;
}

static bool accepts_oidc(const mongoc_uri_t *uri)
{
    const char *method = mongoc_uri_get_auth_mechanism(uri);
    if (!method || strcasecmp(method, "MONGODB-OIDC") != 0) return false;
    bson_t properties;
    if (!mongoc_uri_get_mechanism_properties(uri, &properties)) return true;
    bson_iter_t it;
    bool allowed = !bson_iter_init_find_case(&it, &properties, "ENVIRONMENT");
    bson_destroy(&properties);
    return allowed;
}

static void initialize_pool(MongoPool *pool, const mongoc_uri_t *uri)
{
    /* Read the same option as mongoc_client_pool_pop before releasing
     * the URI. The driver takes its own snapshot at pool construction. */
    int32_t ms = mongoc_uri_get_option_as_int32(uri, MONGOC_URI_WAITQUEUETIMEOUTMS, -1);
    pool->wait_ms = ms > 0 ? ms : 0;
    pool->accepts_oidc = accepts_oidc(uri);
    pool->pool = mongoc_client_pool_new_with_error(uri, &pool->error);
}

API void *xl_mongo_pool_open(const char *text)
{
    MongoPool *pool = calloc(1, sizeof(*pool));
    if (!pool) return NULL;
    pool->references = 1;
    mongoc_uri_t *uri = parse_uri(text, &pool->error);
    if (uri) {
        initialize_pool(pool, uri);
        mongoc_uri_destroy(uri);
    }
    return pool;
}

API void *xl_mongo_server_api_new(const char *text, void *source)
{
    if (source) return mongoc_server_api_copy(source);
    mongoc_server_api_version_t version;
    if (!mongoc_server_api_version_from_string(text, &version)) return NULL;
    return mongoc_server_api_new(version);
}

API void xl_mongo_server_api_close(void *handle)
{
    mongoc_server_api_destroy(handle);
}

API const char *xl_mongo_server_api_version(void *handle)
{
    return mongoc_server_api_version_to_string(mongoc_server_api_get_version(handle));
}

API int xl_mongo_server_api_flag(void *handle, bool strict)
{
    const mongoc_optional_t *option = strict ? mongoc_server_api_get_strict(handle)
                                           : mongoc_server_api_get_deprecation_errors(handle);
    return mongoc_optional_is_set(option) ? (int)mongoc_optional_value(option) : -1;
}

API void xl_mongo_server_api_set_flag(void *handle, bool strict, bool value)
{
    if (strict) mongoc_server_api_strict(handle, value);
    else mongoc_server_api_deprecation_errors(handle, value);
}

/* -2 keeps the source flag, -1 removes it and 0/1 set explicit values.
 * A fresh destination is needed because the driver has no unset operation. */
static void derive_flag(mongoc_optional_t *out, const mongoc_optional_t *base, int state)
{
    mongoc_optional_init(out);
    if (state == -2) mongoc_optional_copy(base, out);
    else if (state >= 0) mongoc_optional_set_value(out, state == 1);
}

API bool xl_mongo_server_api_derive(void *target, void *source, int strict, int deprecated)
{
    if (!target || !source || target == source || strict < -2 || strict > 1 ||
        deprecated < -2 || deprecated > 1 ||
        mongoc_server_api_get_version(target) != mongoc_server_api_get_version(source) ||
        mongoc_optional_is_set(mongoc_server_api_get_strict(target)) ||
        mongoc_optional_is_set(mongoc_server_api_get_deprecation_errors(target))) return false;

    mongoc_optional_t a, b;
    derive_flag(&a, mongoc_server_api_get_strict(source), strict);
    derive_flag(&b, mongoc_server_api_get_deprecation_errors(source), deprecated);
    if (mongoc_optional_is_set(&a)) mongoc_server_api_strict(target, mongoc_optional_value(&a));
    if (mongoc_optional_is_set(&b)) mongoc_server_api_deprecation_errors(target, mongoc_optional_value(&b));
    return true;
}

static MongoConnection *configure_api(MongoConnection *c, void *api)
{
    if (api && c && c->client && !mongoc_client_set_server_api(c->client, api, &c->error)) {
        mongoc_client_destroy(c->client);
        c->client = NULL;
    }
    return c;
}

static MongoPool *configure_pool_api(MongoPool *pool, void *api)
{
    if (api && pool && pool->pool && !mongoc_client_pool_set_server_api(pool->pool, api, &pool->error)) {
        mongoc_client_pool_destroy(pool->pool);
        pool->pool = NULL;
    }
    return pool;
}

API void *xl_mongo_open_api(const char *text, void *api)
{
    return configure_api(xl_mongo_open(text), api);
}

API void *xl_mongo_pool_open_api(const char *text, void *api)
{
    return configure_pool_api(xl_mongo_pool_open(text), api);
}

#include "mongodb_uri.inc"

API const char *xl_mongo_library_version(bool bson)
{
    return bson ? bson_get_version() : mongoc_get_version();
}

API int xl_mongo_library_components(bool bson, unsigned int *minor, unsigned int *micro)
{
    *minor = bson ? bson_get_minor_version() : mongoc_get_minor_version();
    *micro = bson ? bson_get_micro_version() : mongoc_get_micro_version();
    return bson ? bson_get_major_version() : mongoc_get_major_version();
}

API bool xl_mongo_library_check(bool bson, int major, int minor, int micro)
{
    return bson ? bson_check_version(major, minor, micro) : mongoc_check_version(major, minor, micro);
}

_Static_assert(MONGOC_ERROR_API_VERSION_LEGACY == 1 && MONGOC_ERROR_API_VERSION_2 == 2,
               "Update DriverOptions error API constants");
_Static_assert(MONGOC_ERROR_QUERY == 5 && MONGOC_ERROR_SERVER == 17,
               "Update reply domain constants");
_Static_assert(MONGOC_HANDSHAKE_APPNAME_MAX == 128, "Update the application name byte limit");

/* Configure a new owner only. Never mutate a checked-out client, a session,
 * a namespace, or a pool whose monitoring threads may already be running. */
static bool new_owner(MongoConnection *c, MongoPool *pool)
{
    if (pool) return !c && pool->pool && !pool->used;
    return c && c->client && !c->pool && !c->parent && !c->session && !c->database && !c->collection;
}

API int xl_mongo_driver_setup(void *connection, void *pool_handle, const char *app, int errors)
{
    MongoConnection *c = connection;
    MongoPool *pool = pool_handle;
    if (!new_owner(c, pool) || !app) return 0;
    if (errors && errors != MONGOC_ERROR_API_VERSION_LEGACY && errors != MONGOC_ERROR_API_VERSION_2) return 0;
    if (errors && !(pool ? mongoc_client_pool_set_error_api(pool->pool, errors)
                         : mongoc_client_set_error_api(c->client, errors))) return 0;
    /* Appending metadata can eagerly cache the handshake. Set the name first. */
    if (!*app) return 1;
    return pool ? mongoc_client_pool_set_appname(pool->pool, app) : mongoc_client_set_appname(c->client, app);
}

API int xl_mongo_driver_layer(void *connection, void *pool_handle, const char *name,
                              const char *version, const char *platform)
{
    MongoConnection *c = connection;
    MongoPool *pool = pool_handle;
    if (!new_owner(c, pool) || !name || !*name) return 0;
    if (version && !*version) version = NULL;
    if (platform && !*platform) platform = NULL;
    return pool ? mongoc_client_pool_append_metadata(pool->pool, name, version, platform)
                : mongoc_client_append_metadata(c->client, name, version, platform);
}

API const char *xl_mongo_pool_error(void *handle)
{
    MongoPool *pool = handle;
    if (!pool) return "Unable to allocate MongoDB pool";
    if (pool->pool) return NULL;
    return pool->error.message;
}

API void xl_mongo_pool_close(void *handle)
{
    MongoPool *pool = handle;
    if (!pool || --pool->references) return;
    if (pool->pool) mongoc_client_pool_destroy(pool->pool);
    mongo_monitor_detach(pool->monitor);
    mongo_monitor_detach(pool->logs);
    free(pool);
}

API int xl_mongo_pool_wait_ms(void *handle)
{
    MongoPool *pool = handle;
    return pool && pool->pool ? pool->wait_ms : 0;
}

static MongoConnection *checkout_client(MongoPool *pool, bool wait)
{
    /* Zero and missing timeouts would block forever on the single owner. */
    if (!pool || !pool->pool || (wait && !pool->wait_ms)) return NULL;
    MongoConnection *c = new_connection();
    if (!c) return NULL;
    pool->used = true;
    c->client = wait ? mongoc_client_pool_pop(pool->pool) : mongoc_client_pool_try_pop(pool->pool);
    if (c->client) {
        ++pool->references;
        c->pool = pool;
    }
    return c;
}

API void *xl_mongo_try_pop(void *handle)
{
    return checkout_client(handle, false);
}

API void *xl_mongo_pop(void *handle)
{
    return checkout_client(handle, true);
}

API void xl_mongo_pool_max_size(void *handle, unsigned int size)
{
    mongoc_client_pool_max_size(((MongoPool *)handle)->pool, size);
}

API void *xl_mongo_session(void *handle)
{
    return xl_mongo_session_with(handle, NULL);
}

API void *xl_mongo_session_with(void *handle, void *options)
{
    MongoConnection *owner = handle;
    MongoConnection *c = new_connection();
    if (!c) return NULL;
    if (owner->session) {
        mongo_report(c, "Cannot create a session from another session");
        return c;
    }
    c->session = mongoc_client_start_session(owner->client, options, &c->error);
    if (c->session) {
        ++owner->references;
        c->generation = mongo_root_client(owner)->generation;
        c->parent = owner;
        c->client = owner->client;
    }
    return c;
}

API int xl_mongo_ready(void *handle)
{
    return mongo_connection_current(handle);
}

/* The pinned driver owns synchronization, copies these strings and freezes
 * its process-wide handshake after the first successful call. */
API bool xl_mongo_append_handshake(const char *name, const char *version, const char *platform)
{
    if (!mongo_initialize()) return false;
    return mongoc_handshake_data_append(name && *name ? name : NULL,
                                        version && *version ? version : NULL,
                                        platform && *platform ? platform : NULL);
}

/* The sleep callback belongs to a topology. A checked-out pooled client
 * shares it with other threads, so only a standalone client may install it.
 * Keep the callback data alive for as long as any child retains the root. */
static bool own_topology(const MongoConnection *c)
{
    return c && c->client && !c->parent && !c->session && !c->pool && !c->database && !c->collection;
}

#include "mongodb_oidc.inc"

/* In the child, drop the inherited session registry without ending the
 * parent's sessions. Never send a reset into an active transaction callback
 * or to the shared topology of a pooled client. */
API bool xl_mongo_reset_after_fork(void *handle)
{
    MongoConnection *c = handle;
    if (!own_topology(c) || c->stream_scope || c->oidc.active || c->transaction_callbacks || c->generation == UINT32_MAX) return false;
    mongoc_client_reset(c->client);
    ++c->generation;
    mongo_clear(c);
    return true;
}

/* libmongoc installs the same hook on the client and its topology scanner.
 * Both call synchronously on standalone clients. Never let either keep a VM
 * callback, stack request or user context once the body returns. */
typedef struct {
    MongoConnection *client;
    XlStreamDispatch invoke;
    void *user;
    bool cancelled;
} MongoStreamScope;

typedef struct {
    const mongoc_host_list_t *host;
    int timeout_ms;
    mongoc_stream_t *stream;
} MongoStreamRequest;

API void *xl_mongo_stream_host(void *request)
{
    return (void *)((MongoStreamRequest *)request)->host;
}

API int xl_mongo_stream_timeout(void *request)
{
    return ((MongoStreamRequest *)request)->timeout_ms;
}

API bool xl_mongo_stream_take(void *request, void *stream)
{
    MongoStreamRequest *r = request;
    if (!r || r->stream || !stream) return false;
    r->stream = stream;
    return true;
}

static mongoc_stream_t *BSON_CALL mongo_initiate_stream(const mongoc_uri_t *uri, const mongoc_host_list_t *host,
                                                       void *data, bson_error_t *error)
{
    MongoStreamScope *scope = data;
    MongoConnection *c = scope->client;
    if (!scope->cancelled && !c->in_initiator && !mongoc_uri_get_tls(uri)) {
        MongoStreamRequest request = {
            host, mongoc_uri_get_option_as_int32(uri, MONGOC_URI_CONNECTTIMEOUTMS, MONGOC_DEFAULT_CONNECTTIMEOUTMS), NULL};
        c->in_initiator = true;
        int rc = scope->invoke(scope->user, &request);
        c->in_initiator = false;
        if (rc == 1 && request.stream) return request.stream;
        if (request.stream) mongoc_stream_destroy(request.stream);
        if (rc < 0) scope->cancelled = true;
    }
    bson_set_error(error, MONGOC_ERROR_STREAM, MONGOC_ERROR_STREAM_CONNECT, "MongoDB stream initiator declined connection");
    return NULL;
}

API bool xl_mongo_stream_dialing(void *connection)
{
    return connection && mongo_root_client(connection)->in_initiator;
}

API bool xl_mongo_stream_scope(void *connection)
{
    MongoConnection *c = connection;
    return c && c->stream_scope;
}

API int xl_mongo_with_initiator(void *connection, XlStreamDispatch invoke, void *user)
{
    MongoConnection *c = connection;
    if (!own_topology(c) || !invoke || c->stream_scope || c->oidc.active || c->transaction_callbacks ||
        mongoc_uri_get_tls(mongoc_client_get_uri(c->client))) return 0;
    MongoStreamScope scope = {c, invoke, user, false};
    ++c->references;
    c->stream_scope = true;
    mongoc_client_set_stream_initiator(c->client, mongo_initiate_stream, &scope);
    int rc = invoke(user, NULL);
    mongoc_client_set_stream_initiator(c->client, NULL, NULL);
    c->stream_scope = false;
    xl_mongo_close(c);
    return rc == 1 && !scope.cancelled ? 1 : -1;
}

static int64_t mongo_wait_sum(int64_t current, int64_t amount)
{
    if (amount <= 0) return current;
    return INT64_MAX - current < amount ? INT64_MAX : current + amount;
}

static void BSON_CALL observe_driver_wait(int64_t usec, void *context)
{
    MongoWaitStats *stats = context;
    struct timeval tv;
    int64_t wall = bson_gettimeofday(&tv) == 0 ? (int64_t)tv.tv_sec * 1000000 + tv.tv_usec : -1;
    int64_t start = bson_get_monotonic_time();
    mongoc_usleep_default_impl(usec, NULL);
    int64_t end = bson_get_monotonic_time();
    int64_t elapsed = end > start ? end - start : 0;
    stats->calls = mongo_wait_sum(stats->calls, 1);
    stats->requested = mongo_wait_sum(stats->requested, usec);
    stats->elapsed = mongo_wait_sum(stats->elapsed, elapsed);
    stats->last_requested = usec;
    stats->last_elapsed = elapsed;
    stats->last_start = wall;
    if (elapsed > stats->longest) stats->longest = elapsed;
}

API bool xl_mongo_watch_waits(void *connection, bool enabled)
{
    MongoConnection *c = connection;
    if (!own_topology(c)) return false;
    if (c->watch_waits != enabled) {
        mongoc_client_set_usleep_impl(c->client, enabled ? observe_driver_wait : mongoc_usleep_default_impl,
                                      enabled ? &c->waits : NULL);
        c->watch_waits = enabled;
    }
    return true;
}

API int xl_mongo_driver_waits(void *connection, bool reset, int64_t *calls, int64_t *requested, int64_t *elapsed,
                              int64_t *longest, int64_t *last_requested, int64_t *last_elapsed, int64_t *last_start)
{
    MongoConnection *c = connection;
    *calls = *requested = *elapsed = *longest = *last_requested = *last_elapsed = *last_start = 0;
    if (!own_topology(c)) return -1;
    *calls = c->waits.calls;
    *requested = c->waits.requested;
    *elapsed = c->waits.elapsed;
    *longest = c->waits.longest;
    *last_requested = c->waits.last_requested;
    *last_elapsed = c->waits.last_elapsed;
    *last_start = c->waits.last_start;
    if (reset) c->waits = (MongoWaitStats){0};
    return c->watch_waits ? 1 : 0;
}

API bool xl_mongo_set_socket_timeout(void *handle, int milliseconds)
{
    MongoConnection *c = handle;
    /* The SDK stores the override on the actual client, including for
     * future operations on child objects. A session only borrows it. */
    if (!c || !c->client || milliseconds < 0) return false;
    if (c->parent || c->session || c->database || c->collection) return false;
    mongoc_client_set_sockettimeoutms(c->client, milliseconds);
    /* mongoc_client_pool_push restores the configured timeout. */
    return true;
}

API void xl_mongo_close(void *handle)
{
    MongoConnection *c = handle;
    if (!c || --c->references) return;
    if (c->database || c->collection) {
        if (c->database) mongoc_database_destroy(c->database);
        if (c->collection) mongoc_collection_destroy(c->collection);
        xl_mongo_close(c->parent);
    } else if (c->session) {
        mongoc_client_session_destroy(c->session);
        xl_mongo_close(c->parent);
    } else if (c->pool) {
        mongo_restore_policy(c);
        mongoc_client_pool_push(c->pool->pool, c->client);
        xl_mongo_pool_close(c->pool);
    } else if (c->client) {
        if (c->watch_waits) xl_mongo_watch_waits(c, false);
        mongoc_client_destroy(c->client);
        mongo_monitor_detach(c->monitor);
        mongo_monitor_detach(c->logs);
    }
    bson_destroy(c->failure);
    free(c);
}

API const char *xl_mongo_message(void *handle)
{
    MongoConnection *c = handle;
    return c ? c->error.message : "Unable to allocate MongoDB connection";
}

API unsigned int xl_mongo_error_code(void *handle) { return ((MongoConnection *)handle)->error.code; }
API unsigned int xl_mongo_error_domain(void *handle) { return ((MongoConnection *)handle)->error.domain; }

API void *xl_mongo_error_document(void *handle)
{
    MongoConnection *c = handle;
    return c->failure ? bson_as_canonical_extended_json(c->failure, NULL) : NULL;
}

bson_t *mongo_parse(MongoConnection *c, const char *text)
{
    return bson_new_from_json((const uint8_t *)text, -1, &c->error);
}

static bool attach_session(MongoConnection *c, bson_t *opts)
{
    /* Never allow a user-supplied numeric index into the driver's session registry. */
    if (bson_has_field(opts, "sessionId")) {
        mongo_report(c, "Use startSession() to bind a session");
        return false;
    }
    return !c->session || mongoc_client_session_append(c->session, opts, &c->error);
}

bson_t *mongo_options(MongoConnection *c, const char *text)
{
    bson_t *opts = strcmp(text, "{}") == 0 ? bson_new() : mongo_parse(c, text);
    /* The cursor driver checks positivity but narrows int64 to uint32.
     * Reject overflow before server 2^32 + N can be routed to server N.
     * Other invalid types and non-positive IDs keep the SDK's diagnostics. */
    bson_iter_t target;
    if (opts && bson_iter_init_find(&target, opts, "serverId") &&
        BSON_ITER_HOLDS_INT64(&target) && bson_iter_int64(&target) > UINT32_MAX) {
        bson_destroy(opts);
        mongo_report(c, "MongoDB serverId exceeds 4294967295");
        return NULL;
    }
    if (opts && !attach_session(c, opts)) {
        bson_destroy(opts);
        return NULL;
    }
    return opts;
}

mongoc_collection_t *mongo_collection(MongoConnection *c, const char *db, const char *name)
{
    mongoc_collection_t *collection = c->collection
        ? mongoc_collection_copy(c->collection)
        : mongoc_client_get_collection(c->client, db, name);
    if (!collection) mongo_report(c, "Unable to allocate MongoDB collection");
    return collection;
}

void *mongo_json(MongoConnection *c, const bson_t *document)
{
    char *json = bson_as_canonical_extended_json(document, NULL);
    if (!json) mongo_report(c, "Unable to encode MongoDB response as Extended JSON");
    return json;
}

void *mongo_result(MongoConnection *c, bool ok, const bson_t *reply)
{
    if (ok) return mongo_json(c, reply);
    if (reply && !bson_empty(reply)) c->failure = bson_copy(reply);
    if (!c->error.code) mongo_report(c, "MongoDB operation failed without a driver code");
    return NULL;
}

API void *xl_mongo_client_command(void *handle, int mode, const char *database, const char *text,
                                  const char *options, void *policy, uint32_t server_id)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    if (mode < 0 || mode > 5 || (mode == 5) != (server_id != 0) ||
        ((mode == 2 || mode == 3) && policy)) {
        mongo_report(c, "Invalid MongoDB command mode or server selection");
        return NULL;
    }
    // The simple APIs cannot carry a session or an options document.
    if (mode >= 4 && (c->session || strcmp(options, "{}") != 0)) {
        mongo_report(c, "Use command with a session or options");
        return NULL;
    }
    const mongoc_read_prefs_t *prefs = mongo_policy_prefs(policy);
    bson_t *command = mongo_parse(c, text);
    if (!command) return NULL;
    bson_t *opts = mongo_options(c, options);
    void *json = NULL;
    if (opts) {
        bson_t reply = BSON_INITIALIZER;
        bool ok = false;
        switch (mode) {
        case 0:
            ok = mongoc_client_command_with_opts(c->client, database, command, prefs, opts, &reply, &c->error);
            break;
        case 1:
            ok = mongoc_client_read_command_with_opts(c->client, database, command, prefs, opts, &reply, &c->error);
            break;
        case 2:
            ok = mongoc_client_write_command_with_opts(c->client, database, command, opts, &reply, &c->error);
            break;
        case 3:
            ok = mongoc_client_read_write_command_with_opts(c->client, database, command, NULL, opts, &reply, &c->error);
            break;
        case 4:
            ok = mongoc_client_command_simple(c->client, database, command, prefs, &reply, &c->error);
            break;
        case 5:
            ok = mongoc_client_command_simple_with_server_id(c->client, database, command, prefs,
                                                              server_id, &reply, &c->error);
            break;
        }
        json = mongo_result(c, ok, &reply);
        bson_destroy(&reply);
        bson_destroy(opts);
    }
    bson_destroy(command);
    return json;
}

API void *xl_mongo_command_opts(void *handle, const char *database, const char *text, const char *options)
{
    return xl_mongo_client_command(handle, 0, database, text, options, NULL, 0);
}

/* Keep the original entry points for standalone clients built with 2.0. */
API void *xl_mongo_command(void *handle, const char *database, const char *text)
{
    return xl_mongo_command_opts(handle, database, text, "{}");
}

API void *xl_mongo_find(void *handle, const char *database, const char *name, const char *text)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    bson_t *filter = mongo_parse(c, text);
    if (!filter) return NULL;
    mongoc_collection_t *collection = mongo_collection(c, database, name);
    bson_t options = BSON_INITIALIZER;
    void *json = NULL;
    if (collection && attach_session(c, &options) && BSON_APPEND_INT32(&options, "limit", 1)) {
        mongoc_cursor_t *cursor = mongoc_collection_find_with_opts(collection, filter, &options, NULL);
        if (cursor) {
            const bson_t *document = NULL;
            if (mongoc_cursor_next(cursor, &document)) json = mongo_json(c, document);
            else if (mongoc_cursor_error_document(cursor, &c->error, &document)) mongo_result(c, false, document);
            mongoc_cursor_destroy(cursor);
        } else {
            mongo_report(c, "Unable to allocate MongoDB cursor");
        }
    } else if (!c->error.code) {
        mongo_report(c, "Unable to initialize MongoDB query");
    }
    bson_destroy(&options);
    if (collection) mongoc_collection_destroy(collection);
    bson_destroy(filter);
    return json;
}

API void xl_mongo_free(void *output) { bson_free(output); }
