/* Included by mongodb_monitor.c. Each installation owns a queue distinct
 * from the APM callbacks, including when both are active on a single pool. */

API const char *xl_mongo_log_name(int component, int value)
{
    const char *name = component ? mongoc_structured_log_get_component_name((mongoc_structured_log_component_t)value)
                                 : mongoc_structured_log_get_level_name((mongoc_structured_log_level_t)value);
    return name ? name : "";
}

API int xl_mongo_log_parse(int component, const char *name)
{
    if (component) {
        mongoc_structured_log_component_t value;
        return mongoc_structured_log_get_named_component(name, &value) ? (int)value : -1;
    }
    mongoc_structured_log_level_t value;
    return mongoc_structured_log_get_named_level(name, &value) ? (int)value : -1;
}

API void *xl_mongo_log_options(void)
{
    return mongo_initialize() ? mongoc_structured_log_opts_new() : NULL;
}

API void xl_mongo_log_destroy(void *options)
{
    mongoc_structured_log_opts_destroy(options);
}

API int xl_mongo_log_level(void *options, int component)
{
    return (int)mongoc_structured_log_opts_get_max_level_for_component(
        options, (mongoc_structured_log_component_t)component);
}

API bool xl_mongo_log_set_level(void *options, int component, int level)
{
    return mongoc_structured_log_opts_set_max_level_for_component(
        options, (mongoc_structured_log_component_t)component, (mongoc_structured_log_level_t)level);
}

API bool xl_mongo_log_set_all(void *options, int level)
{
    return mongoc_structured_log_opts_set_max_level_for_all_components(options, (mongoc_structured_log_level_t)level);
}

API int64_t xl_mongo_log_length(void *options)
{
    return (int64_t)mongoc_structured_log_opts_get_max_document_length(options);
}

API bool xl_mongo_log_set_length(void *options, int64_t limit)
{
    return limit >= 0 && mongoc_structured_log_opts_set_max_document_length(options, (size_t)limit);
}

API bool xl_mongo_log_environment(void *options, int length)
{
    return length ? mongoc_structured_log_opts_set_max_document_length_from_env(options)
                  : mongoc_structured_log_opts_set_max_levels_from_env(options);
}

static void BSON_CALL capture_log(const mongoc_structured_log_entry_t *entry, void *user)
{
    Monitor *m = user;
    if (!monitor_listening(m)) return;
    bson_t event = BSON_INITIALIZER;
    const char *message = mongoc_structured_log_entry_get_message_string(entry);
    bool ok = BSON_APPEND_INT32(&event, "level", (int32_t)mongoc_structured_log_entry_get_level(entry)) &&
              BSON_APPEND_INT32(&event, "component", (int32_t)mongoc_structured_log_entry_get_component(entry)) &&
              BSON_APPEND_UTF8(&event, "message", message ? message : "");
    if (ok && m->documents) {
        bson_t *fields = mongoc_structured_log_entry_message_as_bson(entry);
        ok = fields && event_payload(m, &event, "fields", fields);
        bson_destroy(fields);
    }
    monitor_send(m, &event, ok);
}

API void *xl_mongo_logs(void *client, void *pool_handle, void *options, int capacity, int limit, int documents)
{
    MongoConnection *c = client;
    MongoPool *pool = pool_handle;
    if (!options || ((c == NULL) == (pool == NULL))) return NULL;
    if (c && (!c->client || c->pool || c->parent)) return NULL;
    if (pool && (!pool->pool || pool->logs || pool->used)) return NULL;
    Monitor *m = monitor_create(capacity, limit, documents != 0);
    if (!m) return NULL;

    // The driver snapshots options. Never leave a queue pointer in a reusable options object.
    mongoc_structured_log_opts_set_handler(options, capture_log, m);
    bool installed = pool ? mongoc_client_pool_set_structured_log_opts(pool->pool, options) :
                            mongoc_client_set_structured_log_opts(c->client, options);
    mongoc_structured_log_opts_set_handler(options, NULL, NULL);
    if (!installed) {
        mongo_monitor_detach(m);
        xl_mongo_monitor_close(m);
        return NULL;
    }
    if (pool) {
        pool->logs = m;
    } else {
        mongo_monitor_detach(c->logs);
        c->logs = m;
    }
    return m;
}

API bool xl_mongo_disable_logs(void *client)
{
    MongoConnection *c = client;
    if (!c || !c->client || c->pool || c->parent ||
        !mongoc_client_set_structured_log_opts(c->client, NULL)) return false;
    mongo_monitor_detach(c->logs);
    c->logs = NULL;
    return true;
}
