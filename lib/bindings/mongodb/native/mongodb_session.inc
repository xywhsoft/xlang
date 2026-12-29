/* Included by mongodb_policy.c. Copy policy objects before handing ownership
 * to another wrapper. No SDK-owned options or timestamps escape a session. */
API void *xl_mongo_tx_options(void *source, void *defaults, void *active)
{
    if (!mongo_initialize()) return NULL;
    if (active) {
        MongoConnection *c = active;
        return c->session ? mongoc_session_opts_get_transaction_opts(c->session) : NULL;
    }
    if (defaults)
        return mongoc_transaction_opts_clone(mongoc_session_opts_get_default_transaction_opts(defaults));
    return source ? mongoc_transaction_opts_clone(source) : mongoc_transaction_opts_new();
}

API void xl_mongo_tx_options_close(void *options)
{
    mongoc_transaction_opts_destroy(options);
}

API int64_t xl_mongo_tx_timeout(void *options)
{
    return mongoc_transaction_opts_get_max_commit_time_ms(options);
}

API void xl_mongo_tx_set_timeout(void *options, int64_t timeout)
{
    mongoc_transaction_opts_set_max_commit_time_ms(options, timeout);
}

API bool xl_mongo_tx_has(void *options, int part)
{
    if (part == 1) return mongoc_transaction_opts_get_read_concern(options) != NULL;
    if (part == 2) return mongoc_transaction_opts_get_write_concern(options) != NULL;
    return part == 3 && mongoc_transaction_opts_get_read_prefs(options) != NULL;
}

API void xl_mongo_tx_set_policy(void *options, void *policy, int part)
{
    MongoPolicy *p = policy;
    if (!part || part == 1) mongoc_transaction_opts_set_read_concern(options, p->read);
    if (!part || part == 2) mongoc_transaction_opts_set_write_concern(options, p->write);
    if (!part || part == 3) mongoc_transaction_opts_set_read_prefs(options, p->prefs);
}

API void *xl_mongo_tx_policy(void *options)
{
    MongoPolicy *p = calloc(1, sizeof(*p));
    if (!p) return NULL;
    const mongoc_read_concern_t *read = mongoc_transaction_opts_get_read_concern(options);
    const mongoc_write_concern_t *write = mongoc_transaction_opts_get_write_concern(options);
    const mongoc_read_prefs_t *prefs = mongoc_transaction_opts_get_read_prefs(options);
    p->read = read ? mongoc_read_concern_copy(read) : mongoc_read_concern_new();
    p->write = write ? mongoc_write_concern_copy(write) : mongoc_write_concern_new();
    p->prefs = prefs ? mongoc_read_prefs_copy(prefs) : mongoc_read_prefs_new(MONGOC_READ_PRIMARY);
    if (!p->read || !p->write || !p->prefs) {
        xl_mongo_policy_destroy(p);
        return NULL;
    }
    return p;
}

API void *xl_mongo_session_options(void *source, void *active)
{
    if (!mongo_initialize()) return NULL;
    if (active) {
        MongoConnection *c = active;
        return c->session ? mongoc_session_opts_clone(mongoc_client_session_get_opts(c->session)) : NULL;
    }
    return source ? mongoc_session_opts_clone(source) : mongoc_session_opts_new();
}

API void xl_mongo_session_options_close(void *options)
{
    mongoc_session_opts_destroy(options);
}

API bool xl_mongo_session_causal(void *options)
{
    return mongoc_session_opts_get_causal_consistency(options);
}

API void xl_mongo_session_set_causal(void *options, bool enabled)
{
    mongoc_session_opts_set_causal_consistency(options, enabled);
}

API bool xl_mongo_session_snapshot(void *options)
{
    return mongoc_session_opts_get_snapshot(options);
}

API void xl_mongo_session_set_snapshot(void *options, bool enabled)
{
    mongoc_session_opts_set_snapshot(options, enabled);
}

API void xl_mongo_session_set_time(void *options, unsigned int timestamp, unsigned int increment)
{
    mongoc_session_opts_set_snapshot_time(options, timestamp, increment);
}

API int xl_mongo_session_options_time(void *options, unsigned int *timestamp, unsigned int *increment)
{
    *timestamp = *increment = 0;
    return mongoc_session_opts_get_snapshot_time(options, timestamp, increment);
}

API void xl_mongo_session_set_defaults(void *options, void *transaction)
{
    mongoc_session_opts_set_default_transaction_opts(options, transaction);
}

API bool xl_mongo_is_session(void *connection)
{
    MongoConnection *c = connection;
    return c->session && mongoc_client_session_get_client(c->session) == c->client;
}

API int xl_mongo_transaction_state(void *connection)
{
    MongoConnection *c = connection;
    return (int)mongoc_client_session_get_transaction_state(c->session);
}

API bool xl_mongo_session_dirty(void *connection)
{
    MongoConnection *c = connection;
    return mongoc_client_session_get_dirty(c->session);
}

API unsigned int xl_mongo_session_server(void *connection)
{
    MongoConnection *c = connection;
    return mongoc_client_session_get_server_id(c->session);
}

API void xl_mongo_operation_time(void *connection, unsigned int *timestamp, unsigned int *increment)
{
    MongoConnection *c = connection;
    mongoc_client_session_get_operation_time(c->session, timestamp, increment);
}

API void xl_mongo_advance_operation_time(void *connection, unsigned int timestamp, unsigned int increment)
{
    MongoConnection *c = connection;
    mongoc_client_session_advance_operation_time(c->session, timestamp, increment);
}

API int xl_mongo_snapshot_time(void *connection, unsigned int *timestamp, unsigned int *increment)
{
    MongoConnection *c = connection;
    mongo_clear(c);
    *timestamp = *increment = 0;
    if (mongoc_client_session_get_snapshot_time(c->session, timestamp, increment, &c->error)) return 1;
    return c->error.code ? -1 : 0;
}

API xbytesview xl_mongo_cluster_time(void *connection)
{
    MongoConnection *c = connection;
    const bson_t *time = mongoc_client_session_get_cluster_time(c->session);
    return time ? xl_bson_wire(time) : (xbytesview){NULL, 0};
}

API bool xl_mongo_advance_cluster_time(void *connection, void *document)
{
    MongoConnection *c = connection;
    bson_iter_t iter;
    if (!bson_iter_init_find(&iter, document, "clusterTime") || !BSON_ITER_HOLDS_TIMESTAMP(&iter)) return false;
    mongoc_client_session_advance_cluster_time(c->session, document);
    return true;
}

/* The driver may invoke the body repeatedly. Never retain the callback or
 * its xlang closure beyond this synchronous invocation. */
typedef struct {
    MongoConnection *connection;
    XlTransactionBody body;
    void *user;
} MongoTransaction;

typedef struct {
    bson_t **reply;
    bson_error_t *error;
} MongoAttempt;

/* Use the explicitly returned operation, even if the caller has run another
 * command on a different handle since then. libmongoc destroys *reply. */
API void xl_mongo_transaction_reply(void *handle, unsigned int domain, unsigned int code,
                                    const char *message, const char *document)
{
    MongoAttempt *attempt = handle;
    if (document && *document)
        *attempt->reply = bson_new_from_json((const uint8_t *)document, -1, NULL);
    if (code) bson_set_error(attempt->error, domain, code, "%s", message);
}

static bool BSON_CALL transaction_body(mongoc_client_session_t *session, void *data,
                                       bson_t **reply, bson_error_t *error)
{
    MongoTransaction *txn = data;
    MongoAttempt attempt = {reply, error};
    BSON_ASSERT(session == txn->connection->session);
    mongo_clear(txn->connection);
    memset(error, 0, sizeof(*error));
    if (txn->body(txn->user, &attempt)) return true;
    if (!error->code) bson_set_error(error, 0, 1, "Transaction callback interrupted");
    return false;
}

API void *xl_mongo_with_transaction(void *handle, void *options, XlTransactionBody body, void *user)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    if (!c->session || !body) {
        mongo_report(c, "Expected a session and a transaction callback");
        return NULL;
    }

    /* A body may close the original options before a retry. Keep the SDK
     * error independent of c->error, which every nested operation may clear. */
    mongoc_transaction_opt_t *copy = options ? mongoc_transaction_opts_clone(options) : NULL;
    if (options && !copy) {
        mongo_report(c, "Unable to copy transaction options");
        return NULL;
    }
    ++c->references;
    MongoTransaction txn = {c, body, user};
    bson_error_t error = {0};
    bson_t reply;
    MongoConnection *root = mongo_root_client(c);
    ++root->transaction_callbacks;
    bool ok = mongoc_client_session_with_transaction(c->session, transaction_body, copy, &txn, &reply, &error);
    --root->transaction_callbacks;
    mongoc_transaction_opts_destroy(copy);
    mongo_clear(c);
    if (!ok) c->error = error;
    void *result = mongo_result(c, ok, &reply);
    bson_destroy(&reply);
    xl_mongo_close(c);
    return result;
}
