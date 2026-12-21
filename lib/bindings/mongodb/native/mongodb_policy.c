#include "mongodb_internal.h"
#include "../include/mongodb_binding_abi.h"
#include <limits.h>

typedef struct MongoPolicy {
    mongoc_read_prefs_t *prefs;
    mongoc_read_concern_t *read;
    mongoc_write_concern_t *write;
} MongoPolicy;

API void xl_mongo_policy_destroy(void *handle)
{
    MongoPolicy *p = handle;
    if (!p) return;
    mongoc_read_prefs_destroy(p->prefs);
    mongoc_read_concern_destroy(p->read);
    mongoc_write_concern_destroy(p->write);
    free(p);
}

API void *xl_mongo_policy_new(void *connection, void *source)
{
    MongoConnection *c = connection;
    MongoPolicy *other = source;
    if (!mongo_initialize()) return NULL;
    MongoPolicy *p = calloc(1, sizeof(*p));
    if (!p) return NULL;
    if (c && c->database) {
        p->prefs = mongoc_read_prefs_copy(mongoc_database_get_read_prefs(c->database));
        p->read = mongoc_read_concern_copy(mongoc_database_get_read_concern(c->database));
        p->write = mongoc_write_concern_copy(mongoc_database_get_write_concern(c->database));
    } else if (c && c->collection) {
        p->prefs = mongoc_read_prefs_copy(mongoc_collection_get_read_prefs(c->collection));
        p->read = mongoc_read_concern_copy(mongoc_collection_get_read_concern(c->collection));
        p->write = mongoc_write_concern_copy(mongoc_collection_get_write_concern(c->collection));
    } else if (c) {
        p->prefs = mongoc_read_prefs_copy(mongoc_client_get_read_prefs(c->client));
        p->read = mongoc_read_concern_copy(mongoc_client_get_read_concern(c->client));
        p->write = mongoc_write_concern_copy(mongoc_client_get_write_concern(c->client));
    } else if (other) {
        p->prefs = mongoc_read_prefs_copy(other->prefs);
        p->read = mongoc_read_concern_copy(other->read);
        p->write = mongoc_write_concern_copy(other->write);
    } else {
        p->prefs = mongoc_read_prefs_new(MONGOC_READ_PRIMARY);
        p->read = mongoc_read_concern_new();
        p->write = mongoc_write_concern_new();
    }
    if (!p->prefs || !p->read || !p->write) {
        xl_mongo_policy_destroy(p);
        return NULL;
    }
    return p;
}

API void *xl_mongo_uri_policy(void *handle)
{
    MongoPolicy *p = calloc(1, sizeof(*p));
    if (!p) return NULL;
    p->prefs = mongoc_read_prefs_copy(mongoc_uri_get_read_prefs_t(handle));
    p->read = mongoc_read_concern_copy(mongoc_uri_get_read_concern(handle));
    p->write = mongoc_write_concern_copy(mongoc_uri_get_write_concern(handle));
    if (!p->prefs || !p->read || !p->write) {
        xl_mongo_policy_destroy(p);
        return NULL;
    }
    return p;
}

static void install_policy(mongoc_client_t *client, MongoPolicy *p)
{
    mongoc_client_set_read_prefs(client, p->prefs);
    mongoc_client_set_read_concern(client, p->read);
    mongoc_client_set_write_concern(client, p->write);
}

/* The pool returns the same client on a later checkout. Restore the original
 * URI defaults only once the last cursor/session has let go of this lease. */
void mongo_restore_policy(MongoConnection *c)
{
    if (c->pool_defaults) {
        install_policy(c->client, c->pool_defaults);
        xl_mongo_policy_destroy(c->pool_defaults);
        c->pool_defaults = NULL;
    }
}

API bool xl_mongo_policy_valid(void *handle)
{
    MongoPolicy *p = handle;
    return mongoc_read_prefs_is_valid(p->prefs) && mongoc_write_concern_is_valid(p->write);
}

API bool xl_mongo_uri_apply_policy(void *handle, void *policy)
{
    MongoPolicy *p = policy;
    if (!xl_mongo_policy_valid(p)) return false;
    mongoc_uri_set_read_prefs_t(handle, p->prefs);
    mongoc_uri_set_read_concern(handle, p->read);
    mongoc_uri_set_write_concern(handle, p->write);
    return true;
}

API bool xl_mongo_policy_apply(void *connection, void *handle)
{
    MongoConnection *c = connection;
    mongo_clear(c);
    if ((c->session && !c->collection && !c->database) || c->references != 1) {
        mongo_report(c, "Apply MongoDB policies before creating sessions, cursors or bulk writers");
        return false;
    }
    if (!xl_mongo_policy_valid(handle)) {
        mongo_report(c, "Invalid MongoDB read preference or write concern");
        return false;
    }
    MongoPolicy *policy = handle;
    if (c->database) {
        mongoc_database_set_read_prefs(c->database, policy->prefs);
        mongoc_database_set_read_concern(c->database, policy->read);
        mongoc_database_set_write_concern(c->database, policy->write);
        return true;
    }
    if (c->collection) {
        mongoc_collection_set_read_prefs(c->collection, policy->prefs);
        mongoc_collection_set_read_concern(c->collection, policy->read);
        mongoc_collection_set_write_concern(c->collection, policy->write);
        return true;
    }
    if (c->pool && !c->pool_defaults) {
        c->pool_defaults = xl_mongo_policy_new(c, NULL);
        if (!c->pool_defaults) {
            mongo_report(c, "Unable to preserve MongoDB pool policy");
            return false;
        }
    }
    install_policy(c->client, handle);
    return true;
}

API int xl_mongo_policy_mode(void *handle)
{
    return (int)mongoc_read_prefs_get_mode(((MongoPolicy *)handle)->prefs);
}

API bool xl_mongo_policy_set_mode(void *handle, int mode)
{
    switch (mode) {
    case MONGOC_READ_PRIMARY:
    case MONGOC_READ_PRIMARY_PREFERRED:
    case MONGOC_READ_SECONDARY:
    case MONGOC_READ_SECONDARY_PREFERRED:
    case MONGOC_READ_NEAREST:
        mongoc_read_prefs_set_mode(((MongoPolicy *)handle)->prefs, (mongoc_read_mode_t)mode);
        return true;
    default:
        return false;
    }
}

API void xl_mongo_policy_add_tag(void *handle, void *tag)
{
    mongoc_read_prefs_add_tag(((MongoPolicy *)handle)->prefs, tag);
}

API void xl_mongo_policy_clear_tags(void *handle)
{
    mongoc_read_prefs_set_tags(((MongoPolicy *)handle)->prefs, NULL);
}

API void *xl_mongo_policy_tags(void *handle)
{
    const bson_t *tags = mongoc_read_prefs_get_tags(((MongoPolicy *)handle)->prefs);
    return bson_array_as_canonical_extended_json(tags, NULL);
}

/* 2.5.10 still exports these for older clusters. MongoDB 8.0 deprecates
 * hedged reads. Do not apply a hedge implicitly. */
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
API void xl_mongo_policy_set_hedge(void *handle, void *document)
{
    mongoc_read_prefs_set_hedge(((MongoPolicy *)handle)->prefs, document);
}

API void *xl_mongo_policy_hedge(void *handle)
{
    const bson_t *doc = mongoc_read_prefs_get_hedge(((MongoPolicy *)handle)->prefs);
    return bson_as_canonical_extended_json(doc, NULL);
}

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

API void xl_mongo_policy_set_staleness(void *handle, int64_t seconds)
{
    mongoc_read_prefs_set_max_staleness_seconds(((MongoPolicy *)handle)->prefs, seconds);
}

API int64_t xl_mongo_policy_staleness(void *handle)
{
    return mongoc_read_prefs_get_max_staleness_seconds(((MongoPolicy *)handle)->prefs);
}

API const char *xl_mongo_policy_level(void *handle)
{
    return mongoc_read_concern_get_level(((MongoPolicy *)handle)->read);
}

API bool xl_mongo_policy_set_level(void *handle, const char *level)
{
    return mongoc_read_concern_set_level(((MongoPolicy *)handle)->read, *level ? level : NULL);
}

API bool xl_mongo_policy_default_read(void *handle)
{
    return mongoc_read_concern_is_default(((MongoPolicy *)handle)->read);
}

API bool xl_mongo_policy_default_write(void *handle)
{
    return mongoc_write_concern_is_default(((MongoPolicy *)handle)->write);
}

API void xl_mongo_policy_reset_write(void *handle)
{
    MongoPolicy *p = handle;
    mongoc_write_concern_destroy(p->write);
    p->write = mongoc_write_concern_new();
}

API int xl_mongo_policy_w(void *handle)
{
    return mongoc_write_concern_get_w(((MongoPolicy *)handle)->write);
}

API void xl_mongo_policy_set_w(void *handle, int w)
{
    mongoc_write_concern_set_w(((MongoPolicy *)handle)->write, w);
}

API void xl_mongo_policy_set_majority(void *handle, int timeout)
{
    mongoc_write_concern_set_wmajority(((MongoPolicy *)handle)->write, timeout);
}

API bool xl_mongo_policy_majority(void *handle)
{
    return mongoc_write_concern_get_wmajority(((MongoPolicy *)handle)->write);
}

API const char *xl_mongo_policy_write_tag(void *handle)
{
    return mongoc_write_concern_get_wtag(((MongoPolicy *)handle)->write);
}

API void xl_mongo_policy_set_write_tag(void *handle, const char *tag)
{
    mongoc_write_concern_set_wtag(((MongoPolicy *)handle)->write, tag);
}

API int xl_mongo_policy_journal(void *handle)
{
    mongoc_write_concern_t *w = ((MongoPolicy *)handle)->write;
    return mongoc_write_concern_journal_is_set(w) ? (int)mongoc_write_concern_get_journal(w) : -1;
}

API void xl_mongo_policy_set_journal(void *handle, bool journal)
{
    mongoc_write_concern_set_journal(((MongoPolicy *)handle)->write, journal);
}

API void xl_mongo_policy_set_timeout(void *handle, int64_t ms)
{
    mongoc_write_concern_t *w = ((MongoPolicy *)handle)->write;
    if (ms <= INT32_MAX) mongoc_write_concern_set_wtimeout(w, (int32_t)ms);
    else mongoc_write_concern_set_wtimeout_int64(w, ms);
}

API int xl_mongo_policy_timeout32(void *handle)
{
    return mongoc_write_concern_get_wtimeout(((MongoPolicy *)handle)->write);
}

API int64_t xl_mongo_policy_timeout(void *handle)
{
    return mongoc_write_concern_get_wtimeout_int64(((MongoPolicy *)handle)->write);
}

const mongoc_read_prefs_t *mongo_policy_prefs(void *policy)
{
    return policy ? ((MongoPolicy *)policy)->prefs : NULL;
}

const mongoc_write_concern_t *mongo_policy_write(void *policy)
{
    return policy ? ((MongoPolicy *)policy)->write : NULL;
}

API bool xl_mongo_policy_acknowledged(void *handle)
{
    return mongoc_write_concern_is_acknowledged(((MongoPolicy *)handle)->write);
}

API bool xl_mongo_policy_append(void *handle, void *document, bool write)
{
    MongoPolicy *p = handle;
    if (write)
        return mongoc_write_concern_is_valid(p->write) && mongoc_write_concern_append(p->write, document);
    return mongoc_read_concern_append(p->read, document);
}

typedef struct {
    mongoc_server_description_t **entries;
    size_t count;
} MongoServers;

API void *xl_mongo_servers(void *connection)
{
    MongoConnection *c = connection;
    MongoServers *list = calloc(1, sizeof(*list));
    if (list) list->entries = mongoc_client_get_server_descriptions(c->client, &list->count);
    return list;
}

API void xl_mongo_servers_destroy(void *handle)
{
    MongoServers *list = handle;
    if (!list) return;
    mongoc_server_descriptions_destroy_all(list->entries, list->count);
    free(list);
}

API int64_t xl_mongo_servers_count(void *handle)
{
    return (int64_t)((MongoServers *)handle)->count;
}

API void *xl_mongo_servers_copy(void *handle, int64_t index)
{
    MongoServers *list = handle;
    if (index < 0 || (size_t)index >= list->count) return NULL;
    return mongoc_server_description_new_copy(list->entries[index]);
}

API void *xl_mongo_handshake(void *handle, unsigned int id)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    // The pinned driver ignores the options parameter. It may establish a
    // connection to this server and returns a separately owned description.
    mongoc_server_description_t *server =
        mongoc_client_get_handshake_description(c->client, id, NULL, &c->error);
    if (!server && !c->error.code) mongo_report(c, "No MongoDB handshake description");
    return server;
}

API void *xl_mongo_server_by_id(void *connection, unsigned int id)
{
    return mongoc_client_get_server_description(((MongoConnection *)connection)->client, id);
}

API void *xl_mongo_server_select(void *connection, bool write, void *policy)
{
    MongoConnection *c = connection;
    MongoPolicy *p = policy;
    mongo_clear(c);
    const mongoc_read_prefs_t *prefs = p ? p->prefs : write ? NULL : mongoc_client_get_read_prefs(c->client);
    return mongoc_client_select_server(c->client, write, prefs, &c->error);
}

API void xl_mongo_server_destroy(void *handle)
{
    mongoc_server_description_destroy(handle);
}

API unsigned int xl_mongo_server_id(void *handle)
{
    return mongoc_server_description_id(handle);
}

API const char *xl_mongo_server_type(void *handle)
{
    return mongoc_server_description_type(handle);
}

API const char *xl_mongo_server_host(void *handle)
{
    return mongoc_server_description_host(handle)->host;
}

API const char *xl_mongo_server_address(void *handle)
{
    return mongoc_server_description_host(handle)->host_and_port;
}

API int xl_mongo_server_port(void *handle)
{
    return mongoc_server_description_host(handle)->port;
}

API int xl_mongo_server_family(void *handle)
{
    return mongoc_server_description_host(handle)->family;
}

API int64_t xl_mongo_server_update(void *handle)
{
    return mongoc_server_description_last_update_time(handle);
}

API int64_t xl_mongo_server_rtt(void *handle)
{
    return mongoc_server_description_round_trip_time(handle);
}

API int xl_mongo_server_compressor(void *handle)
{
    return mongoc_server_description_compressor_id(handle);
}

API void *xl_mongo_server_hello(void *handle)
{
    const bson_t *doc = mongoc_server_description_hello_response(handle);
    return doc ? bson_as_canonical_extended_json(doc, NULL) : NULL;
}

#include "mongodb_session.inc"
