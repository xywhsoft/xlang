#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#else
#include <pthread.h>
#endif

#include "mongodb_internal.h"

// libmongoc can invoke callbacks on a monitoring thread. Retain only owned
// BSON, never SDK views or xlang closures. There are two independent owners,
// the driver (until it has finished dispatching) and the xlang reader.
typedef struct MongoMonitor {
#ifdef _WIN32
    SRWLOCK lock;
#else
    pthread_mutex_t lock;
#endif
    bson_t **events;
    size_t capacity, start, count, bytes, limit;
    int64_t dropped;
    bool documents, attached, reading;
    mongoc_read_prefs_t *topology_prefs;
} Monitor;

static void monitor_lock(Monitor *m)
{
#ifdef _WIN32
    AcquireSRWLockExclusive(&m->lock);
#else
    pthread_mutex_lock(&m->lock);
#endif
}

static void monitor_unlock(Monitor *m)
{
#ifdef _WIN32
    ReleaseSRWLockExclusive(&m->lock);
#else
    pthread_mutex_unlock(&m->lock);
#endif
}

static Monitor *monitor_create(int capacity, int limit, bool documents)
{
    if (capacity < 1 || capacity > 65536 || limit < 1) return NULL;
    Monitor *m = calloc(1, sizeof(*m));
    if (!m) return NULL;
    m->events = calloc((size_t)capacity, sizeof(*m->events));
    if (!m->events) {
        free(m);
        return NULL;
    }
#ifdef _WIN32
    InitializeSRWLock(&m->lock);
#else
    if (pthread_mutex_init(&m->lock, NULL) != 0) {
        free(m->events);
        free(m);
        return NULL;
    }
#endif
    m->capacity = (size_t)capacity;
    m->limit = (size_t)limit;
    m->documents = documents;
    m->attached = true;
    m->reading = true;
    return m;
}

static void monitor_release(Monitor *m, bool driver)
{
    if (!m) return;
    monitor_lock(m);
    if (driver) {
        m->attached = false;
    } else {
        m->reading = false;
        for (size_t i = 0; i < m->count; ++i)
            bson_destroy(m->events[(m->start + i) % m->capacity]);
        free(m->events);
        m->events = NULL;
        m->count = m->bytes = 0;
    }
    bool done = !m->attached && !m->reading;
    monitor_unlock(m);
    if (done) {
        if (m->topology_prefs) mongoc_read_prefs_destroy(m->topology_prefs);
#ifndef _WIN32
        pthread_mutex_destroy(&m->lock);
#endif
        free(m);
    }
}

void mongo_monitor_detach(struct MongoMonitor *m) { monitor_release(m, true); }
API bool xl_mongo_classic_stop(void *handle);

API void xl_mongo_monitor_close(void *m)
{
    if (m) xl_mongo_classic_stop(m);
    monitor_release(m, false);
}

API int64_t xl_mongo_monitor_stat(void *handle, int field)
{
    Monitor *m = handle;
    monitor_lock(m);
    int64_t value = field == 0 ? (int64_t)m->count : field == 1 ? m->dropped :
                    field == 2 ? (int64_t)m->bytes : (int64_t)m->attached;
    monitor_unlock(m);
    return value;
}

API int xl_mongo_monitor_next(void *handle, void *out)
{
    Monitor *m = handle;
    monitor_lock(m);
    if (!m->count) {
        monitor_unlock(m);
        return 0;
    }
    bson_t *event = m->events[m->start];
    m->start = (m->start + 1) % m->capacity;
    m->count--;
    m->bytes -= event->len;
    monitor_unlock(m);
    bool ok = bson_concat(out, event);
    bson_destroy(event);
    return ok ? 1 : -1;
}

static bool monitor_listening(Monitor *m)
{
    monitor_lock(m);
    bool listening = m->reading;
    monitor_unlock(m);
    return listening;
}

// Never evict the start of an operation to make room for its reply. Count
// every incomplete record, including a single event larger than the limit.
static void monitor_send(Monitor *m, bson_t *event, bool complete)
{
    monitor_lock(m);
    if (m->reading) {
        if (complete && m->count < m->capacity && event->len <= m->limit - m->bytes) {
            m->events[(m->start + m->count) % m->capacity] = bson_copy(event);
            m->count++;
            m->bytes += event->len;
        } else if (m->dropped < INT64_MAX) {
            m->dropped++;
        }
    }
    monitor_unlock(m);
    bson_destroy(event);
}

static bool event_payload(const Monitor *m, bson_t *event, const char *key, const bson_t *value)
{
    if (!m->documents || !value) return true;
    return value->len <= m->limit && BSON_APPEND_DOCUMENT(event, key, value);
}

static bool event_error(const Monitor *m, bson_t *event, const bson_error_t *error)
{
    return BSON_APPEND_INT64(event, "errorDomain", error->domain) &&
           BSON_APPEND_INT64(event, "errorCode", error->code) &&
           (!m->documents || BSON_APPEND_UTF8(event, "errorMessage", error->message));
}

static bool event_host(bson_t *doc, const mongoc_host_list_t *host)
{
    return !host || (BSON_APPEND_UTF8(doc, "host", host->host) &&
                     BSON_APPEND_INT32(doc, "port", host->port) &&
                     BSON_APPEND_INT32(doc, "family", host->family) &&
                     BSON_APPEND_UTF8(doc, "address", host->host_and_port));
}

static bool event_command(bson_t *doc, const char *kind, const char *name, const char *database,
                          int64_t request, int64_t operation, const mongoc_host_list_t *host,
                          uint32_t server, const bson_oid_t *service, int64_t connection)
{
    return BSON_APPEND_UTF8(doc, "kind", kind) &&
           BSON_APPEND_UTF8(doc, "commandName", name) &&
           (!database || BSON_APPEND_UTF8(doc, "database", database)) &&
           BSON_APPEND_INT64(doc, "requestId", request) &&
           BSON_APPEND_INT64(doc, "operationId", operation) && event_host(doc, host) &&
           BSON_APPEND_INT64(doc, "serverId", server) &&
           (!service || BSON_APPEND_OID(doc, "serviceId", service)) &&
           BSON_APPEND_INT64(doc, "serverConnectionId", connection);
}

#define COMMAND_FIELDS(prefix, event) \
    prefix##_get_command_name(event), prefix##_get_database_name(event), \
    prefix##_get_request_id(event), prefix##_get_operation_id(event), prefix##_get_host(event), \
    prefix##_get_server_id(event), prefix##_get_service_id(event), prefix##_get_server_connection_id_int64(event)

static void command_started(const mongoc_apm_command_started_t *e)
{
    Monitor *m = mongoc_apm_command_started_get_context(e);
    if (!monitor_listening(m)) return;
    bson_t doc = BSON_INITIALIZER;
    bool ok = event_command(&doc, "commandStarted", COMMAND_FIELDS(mongoc_apm_command_started, e)) &&
              event_payload(m, &doc, "command", mongoc_apm_command_started_get_command(e));
    monitor_send(m, &doc, ok);
}

static void command_succeeded(const mongoc_apm_command_succeeded_t *e)
{
    Monitor *m = mongoc_apm_command_succeeded_get_context(e);
    if (!monitor_listening(m)) return;
    bson_t doc = BSON_INITIALIZER;
    bool ok = event_command(&doc, "commandSucceeded", COMMAND_FIELDS(mongoc_apm_command_succeeded, e)) &&
              BSON_APPEND_INT64(&doc, "durationUs", mongoc_apm_command_succeeded_get_duration(e)) &&
              event_payload(m, &doc, "reply", mongoc_apm_command_succeeded_get_reply(e));
    monitor_send(m, &doc, ok);
}

static void command_failed(const mongoc_apm_command_failed_t *e)
{
    Monitor *m = mongoc_apm_command_failed_get_context(e);
    if (!monitor_listening(m)) return;
    bson_t doc = BSON_INITIALIZER;
    bson_error_t error = {0};
    mongoc_apm_command_failed_get_error(e, &error);
    bool ok = event_command(&doc, "commandFailed", COMMAND_FIELDS(mongoc_apm_command_failed, e)) &&
              BSON_APPEND_INT64(&doc, "durationUs", mongoc_apm_command_failed_get_duration(e)) &&
              event_error(m, &doc, &error) &&
              event_payload(m, &doc, "reply", mongoc_apm_command_failed_get_reply(e));
    monitor_send(m, &doc, ok);
}
#undef COMMAND_FIELDS

static bool event_server(const Monitor *m, bson_t *parent, const char *key, const mongoc_server_description_t *sd)
{
    if (!sd) return BSON_APPEND_NULL(parent, key);
    bson_t server = BSON_INITIALIZER;
    bool ok = BSON_APPEND_UTF8(&server, "type", mongoc_server_description_type(sd)) &&
              BSON_APPEND_INT64(&server, "id", mongoc_server_description_id(sd)) &&
              event_host(&server, mongoc_server_description_host(sd)) &&
              BSON_APPEND_INT64(&server, "lastUpdateUs", mongoc_server_description_last_update_time(sd)) &&
              BSON_APPEND_INT64(&server, "roundTripMs", mongoc_server_description_round_trip_time(sd)) &&
              BSON_APPEND_INT32(&server, "compressorId", mongoc_server_description_compressor_id(sd)) &&
              event_payload(m, &server, "hello", mongoc_server_description_hello_response(sd)) &&
              BSON_APPEND_DOCUMENT(parent, key, &server);
    bson_destroy(&server);
    return ok;
}

// The driver restricts these queries to the monitoring callback. Selection
// can advance the topology RNG, so query a private copy, then queue just BSON.
static bool event_availability(const Monitor *m, bson_t *snapshot, const mongoc_topology_description_t *td)
{
    if (!m->topology_prefs) return true;
    mongoc_topology_description_t *copy = mongoc_topology_description_new_copy(td);
    if (!copy) return false;
    bool readable = mongoc_topology_description_has_readable_server(copy, m->topology_prefs);
    bool writable = mongoc_topology_description_has_writable_server(copy);
    mongoc_topology_description_destroy(copy);
    return BSON_APPEND_INT32(snapshot, "readMode", (int32_t)mongoc_read_prefs_get_mode(m->topology_prefs)) &&
           BSON_APPEND_BOOL(snapshot, "readable", readable) &&
           BSON_APPEND_BOOL(snapshot, "writable", writable);
}

static bool event_topology(const Monitor *m, bson_t *parent, const char *key, const mongoc_topology_description_t *td)
{
    if (!td) return BSON_APPEND_NULL(parent, key);
    bson_t snapshot = BSON_INITIALIZER;
    bson_t list = BSON_INITIALIZER;
    size_t count = 0;
    mongoc_server_description_t **servers = mongoc_topology_description_get_servers(td, &count);
    bool ok = true;
    for (size_t i = 0; ok && i < count; ++i) {
        char buffer[32];
        const char *index;
        bson_uint32_to_string((uint32_t)i, &index, buffer, sizeof(buffer));
        ok = event_server(m, &list, index, servers[i]) && list.len <= m->limit;
    }
    mongoc_server_descriptions_destroy_all(servers, count);
    ok = ok && BSON_APPEND_UTF8(&snapshot, "type", mongoc_topology_description_type(td)) &&
         BSON_APPEND_ARRAY(&snapshot, "servers", &list) &&
         event_availability(m, &snapshot, td) &&
         BSON_APPEND_DOCUMENT(parent, key, &snapshot);
    bson_destroy(&list);
    bson_destroy(&snapshot);
    return ok;
}

static void server_changed(const mongoc_apm_server_changed_t *e)
{
    Monitor *m = mongoc_apm_server_changed_get_context(e);
    if (!monitor_listening(m)) return;
    bson_oid_t id;
    mongoc_apm_server_changed_get_topology_id(e, &id);
    bson_t doc = BSON_INITIALIZER;
    bool ok = BSON_APPEND_UTF8(&doc, "kind", "serverChanged") && BSON_APPEND_OID(&doc, "topologyId", &id) &&
              event_host(&doc, mongoc_apm_server_changed_get_host(e)) &&
              event_server(m, &doc, "previous", mongoc_apm_server_changed_get_previous_description(e)) &&
              event_server(m, &doc, "current", mongoc_apm_server_changed_get_new_description(e));
    monitor_send(m, &doc, ok);
}

static void topology_changed(const mongoc_apm_topology_changed_t *e)
{
    Monitor *m = mongoc_apm_topology_changed_get_context(e);
    if (!monitor_listening(m)) return;
    bson_oid_t id;
    mongoc_apm_topology_changed_get_topology_id(e, &id);
    bson_t doc = BSON_INITIALIZER;
    bool ok = BSON_APPEND_UTF8(&doc, "kind", "topologyChanged") && BSON_APPEND_OID(&doc, "topologyId", &id) &&
              event_topology(m, &doc, "previous", mongoc_apm_topology_changed_get_previous_description(e)) &&
              event_topology(m, &doc, "current", mongoc_apm_topology_changed_get_new_description(e));
    monitor_send(m, &doc, ok);
}

static void server_opening(const mongoc_apm_server_opening_t *e)
{
    Monitor *m = mongoc_apm_server_opening_get_context(e);
    if (!monitor_listening(m)) return;
    bson_oid_t id;
    mongoc_apm_server_opening_get_topology_id(e, &id);
    bson_t doc = BSON_INITIALIZER;
    bool ok = BSON_APPEND_UTF8(&doc, "kind", "serverOpening") && BSON_APPEND_OID(&doc, "topologyId", &id) &&
              event_host(&doc, mongoc_apm_server_opening_get_host(e));
    monitor_send(m, &doc, ok);
}

static void server_closed(const mongoc_apm_server_closed_t *e)
{
    Monitor *m = mongoc_apm_server_closed_get_context(e);
    if (!monitor_listening(m)) return;
    bson_oid_t id;
    mongoc_apm_server_closed_get_topology_id(e, &id);
    bson_t doc = BSON_INITIALIZER;
    bool ok = BSON_APPEND_UTF8(&doc, "kind", "serverClosed") && BSON_APPEND_OID(&doc, "topologyId", &id) &&
              event_host(&doc, mongoc_apm_server_closed_get_host(e));
    monitor_send(m, &doc, ok);
}

static void topology_opening(const mongoc_apm_topology_opening_t *e)
{
    Monitor *m = mongoc_apm_topology_opening_get_context(e);
    if (!monitor_listening(m)) return;
    bson_oid_t id;
    mongoc_apm_topology_opening_get_topology_id(e, &id);
    bson_t doc = BSON_INITIALIZER;
    bool ok = BSON_APPEND_UTF8(&doc, "kind", "topologyOpening") && BSON_APPEND_OID(&doc, "topologyId", &id);
    monitor_send(m, &doc, ok);
}

static void topology_closed(const mongoc_apm_topology_closed_t *e)
{
    Monitor *m = mongoc_apm_topology_closed_get_context(e);
    if (!monitor_listening(m)) return;
    bson_oid_t id;
    mongoc_apm_topology_closed_get_topology_id(e, &id);
    bson_t doc = BSON_INITIALIZER;
    bool ok = BSON_APPEND_UTF8(&doc, "kind", "topologyClosed") && BSON_APPEND_OID(&doc, "topologyId", &id);
    monitor_send(m, &doc, ok);
}

static void server_heartbeat_started(const mongoc_apm_server_heartbeat_started_t *e)
{
    Monitor *m = mongoc_apm_server_heartbeat_started_get_context(e);
    if (!monitor_listening(m)) return;
    bson_t doc = BSON_INITIALIZER;
    bool ok = BSON_APPEND_UTF8(&doc, "kind", "heartbeatStarted") &&
              event_host(&doc, mongoc_apm_server_heartbeat_started_get_host(e)) &&
              BSON_APPEND_BOOL(&doc, "awaited", mongoc_apm_server_heartbeat_started_get_awaited(e));
    monitor_send(m, &doc, ok);
}

static void server_heartbeat_succeeded(const mongoc_apm_server_heartbeat_succeeded_t *e)
{
    Monitor *m = mongoc_apm_server_heartbeat_succeeded_get_context(e);
    if (!monitor_listening(m)) return;
    bson_t doc = BSON_INITIALIZER;
    bool ok = BSON_APPEND_UTF8(&doc, "kind", "heartbeatSucceeded") &&
              event_host(&doc, mongoc_apm_server_heartbeat_succeeded_get_host(e)) &&
              BSON_APPEND_BOOL(&doc, "awaited", mongoc_apm_server_heartbeat_succeeded_get_awaited(e)) &&
              BSON_APPEND_INT64(&doc, "durationUs", mongoc_apm_server_heartbeat_succeeded_get_duration(e)) &&
              event_payload(m, &doc, "reply", mongoc_apm_server_heartbeat_succeeded_get_reply(e));
    monitor_send(m, &doc, ok);
}

static void server_heartbeat_failed(const mongoc_apm_server_heartbeat_failed_t *e)
{
    Monitor *m = mongoc_apm_server_heartbeat_failed_get_context(e);
    if (!monitor_listening(m)) return;
    bson_t doc = BSON_INITIALIZER;
    bson_error_t error = {0};
    mongoc_apm_server_heartbeat_failed_get_error(e, &error);
    bool ok = BSON_APPEND_UTF8(&doc, "kind", "heartbeatFailed") &&
              event_host(&doc, mongoc_apm_server_heartbeat_failed_get_host(e)) &&
              BSON_APPEND_BOOL(&doc, "awaited", mongoc_apm_server_heartbeat_failed_get_awaited(e)) &&
              BSON_APPEND_INT64(&doc, "durationUs", mongoc_apm_server_heartbeat_failed_get_duration(e)) &&
              event_error(m, &doc, &error);
    monitor_send(m, &doc, ok);
}

static Monitor *install_monitor(void *client, void *pool_handle, int mask, int capacity, int limit,
                                int documents, const mongoc_read_prefs_t *prefs)
{
    MongoConnection *c = client;
    MongoPool *pool = pool_handle;
    if (mask < 1 || mask > 7 || ((c == NULL) == (pool == NULL))) return NULL;
    if (c && (!c->client || c->pool || c->parent)) return NULL;
    if (pool && (!pool->pool || pool->monitor || pool->used)) return NULL;
    Monitor *m = monitor_create(capacity, limit, documents != 0);
    if (!m) return NULL;
    // The caller may immediately change or destroy its policy.
    if (prefs) m->topology_prefs = mongoc_read_prefs_copy(prefs);
    mongoc_apm_callbacks_t *callbacks = mongoc_apm_callbacks_new();
    if (mask & 1) {
        mongoc_apm_set_command_started_cb(callbacks, command_started);
        mongoc_apm_set_command_succeeded_cb(callbacks, command_succeeded);
        mongoc_apm_set_command_failed_cb(callbacks, command_failed);
    }
    if (mask & 2) {
        mongoc_apm_set_server_opening_cb(callbacks, server_opening);
        mongoc_apm_set_server_changed_cb(callbacks, server_changed);
        mongoc_apm_set_server_closed_cb(callbacks, server_closed);
        mongoc_apm_set_topology_opening_cb(callbacks, topology_opening);
        mongoc_apm_set_topology_changed_cb(callbacks, topology_changed);
        mongoc_apm_set_topology_closed_cb(callbacks, topology_closed);
    }
    if (mask & 4) {
        mongoc_apm_set_server_heartbeat_started_cb(callbacks, server_heartbeat_started);
        mongoc_apm_set_server_heartbeat_succeeded_cb(callbacks, server_heartbeat_succeeded);
        mongoc_apm_set_server_heartbeat_failed_cb(callbacks, server_heartbeat_failed);
    }
    bool installed = pool ? mongoc_client_pool_set_apm_callbacks(pool->pool, callbacks, m) :
                            mongoc_client_set_apm_callbacks(c->client, callbacks, m);
    mongoc_apm_callbacks_destroy(callbacks);
    if (!installed) {
        mongo_monitor_detach(m);
        xl_mongo_monitor_close(m);
        return NULL;
    }
    if (pool) {
        pool->monitor = m;
    } else {
        mongo_monitor_detach(c->monitor);
        c->monitor = m;
    }
    return m;
}

API void *xl_mongo_monitor(void *client, void *pool_handle, int mask, int capacity, int limit, int documents)
{
    return install_monitor(client, pool_handle, mask, capacity, limit, documents, NULL);
}

API void *xl_mongo_monitor_with_policy(void *client, void *pool_handle, int mask, int capacity, int limit,
                                       int documents, void *policy)
{
    const mongoc_read_prefs_t *prefs = mongo_policy_prefs(policy);
    if (!(mask & 2) || !prefs || !mongoc_read_prefs_is_valid(prefs)) return NULL;
    return install_monitor(client, pool_handle, mask, capacity, limit, documents, prefs);
}

#include "mongodb_structured_log.inc"
#include "mongodb_classic_log.inc"
