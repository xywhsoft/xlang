/* Included by mongodb_binding.c. The SDK keeps a copy of the callback, but
 * does not own its user pointer. Only the stable client/pool member goes
 * into that copy. No managed closure is stored in the SDK or on a worker. */
typedef struct {
    MongoOidc *owner;
    XlOidcDispatch invoke;
    void *user;
    bool interrupted;
} MongoOidcScope;

typedef struct {
    mongoc_oidc_callback_params_t *params;
    mongoc_oidc_credential_t *reply;
} MongoOidcRequest;

static _Thread_local MongoOidcScope *oidc_scope;

API void *xl_mongo_oidc_credential(const char *text, int64_t milliseconds)
{
    if (!text || !*text || milliseconds < -1) return NULL;
    return milliseconds == -1 ? mongoc_oidc_credential_new(text)
                              : mongoc_oidc_credential_new_with_expires_in(text, milliseconds);
}

API void xl_mongo_oidc_close(void *credential)
{
    mongoc_oidc_credential_destroy(credential);
}

API const char *xl_mongo_oidc_token(void *credential)
{
    return mongoc_oidc_credential_get_access_token(credential);
}

API int64_t xl_mongo_oidc_lifetime(void *credential)
{
    const int64_t *duration = mongoc_oidc_credential_get_expires_in(credential);
    return duration ? *duration : -1;
}

API int xl_mongo_oidc_version(void *handle)
{
    MongoOidcRequest *request = handle;
    return mongoc_oidc_callback_params_get_version(request->params);
}

API int64_t xl_mongo_oidc_deadline(void *handle)
{
    MongoOidcRequest *request = handle;
    const int64_t *deadline = mongoc_oidc_callback_params_get_timeout(request->params);
    return deadline ? *deadline : -1;
}

API const char *xl_mongo_oidc_username(void *handle)
{
    MongoOidcRequest *request = handle;
    return mongoc_oidc_callback_params_get_username(request->params);
}

API int64_t xl_mongo_oidc_remaining(int64_t deadline)
{
    if (deadline < 0) return -1;
    int64_t now = bson_get_monotonic_time();
    return deadline > now ? deadline - now : 0;
}

API bool xl_mongo_oidc_supply(void *handle, void *credential)
{
    MongoOidcRequest *request = handle;
    if (!request || !credential || request->reply) return false;
    /* The driver destroys its own reply. A provider may reuse its copy. */
    request->reply = xl_mongo_oidc_credential(xl_mongo_oidc_token(credential), xl_mongo_oidc_lifetime(credential));
    return request->reply != NULL;
}

static mongoc_oidc_credential_t *MONGOC_CALL mongo_oidc_dispatch(mongoc_oidc_callback_params_t *params)
{
    MongoOidcScope *scope = oidc_scope;
    if (!scope || scope->interrupted || scope->owner != mongoc_oidc_callback_params_get_user_data(params) ||
        scope->owner->calling) return NULL;
    MongoOidcRequest request = {params, NULL};
    if (xl_mongo_oidc_remaining(xl_mongo_oidc_deadline(&request)) == 0)
        return mongoc_oidc_callback_params_cancel_with_timeout(params);
    scope->owner->calling = true;
    int rc = scope->invoke(scope->user, &request);
    scope->owner->calling = false;
    if (rc < 0) scope->interrupted = true;
    if (rc == 2 || xl_mongo_oidc_remaining(xl_mongo_oidc_deadline(&request)) == 0) {
        mongoc_oidc_credential_destroy(request.reply);
        return mongoc_oidc_callback_params_cancel_with_timeout(params);
    }
    if (rc == 1) return request.reply;
    mongoc_oidc_credential_destroy(request.reply);
    return NULL;
}

static bool install_oidc(MongoConnection *client, MongoPool *pool, MongoOidc *owner)
{
    /* A pooled callback is shared by checkouts. Attach and validate the
     * context before the SDK makes its private copy. */
    mongoc_oidc_callback_t *callback = pool
        ? mongoc_oidc_callback_new_with_user_data(mongo_oidc_dispatch, owner)
        : mongoc_oidc_callback_new(mongo_oidc_dispatch);
    if (!callback) return false;
    if (!pool) mongoc_oidc_callback_set_user_data(callback, owner);
    bool ok = mongoc_oidc_callback_get_fn(callback) == mongo_oidc_dispatch &&
              mongoc_oidc_callback_get_user_data(callback) == owner &&
              (pool ? mongoc_client_pool_set_oidc_callback(pool->pool, callback)
                    : mongoc_client_set_oidc_callback(client->client, callback));
    mongoc_oidc_callback_destroy(callback);
    owner->installed = ok;
    return ok;
}

static int with_oidc(MongoConnection *client, MongoPool *pool, XlOidcDispatch invoke, void *user)
{
    if (!invoke || oidc_scope) return 0;
    if (pool) {
        if (!pool->pool || !pool->accepts_oidc || (pool->used && !pool->oidc.installed)) return 0;
    } else if (!own_topology(client) || client->stream_scope || client->transaction_callbacks ||
               !accepts_oidc(mongoc_client_get_uri(client->client))) return 0;
    MongoOidc *owner = pool ? &pool->oidc : &client->oidc;
    if (owner->active || (!owner->installed && !install_oidc(client, pool, owner))) return 0;
    MongoOidcScope scope = {owner, invoke, user, false};
    if (pool) ++pool->references;
    else ++client->references;
    owner->active = true;
    oidc_scope = &scope;
    int rc = invoke(user, NULL);
    oidc_scope = NULL;
    owner->active = false;
    if (pool) xl_mongo_pool_close(pool);
    else xl_mongo_close(client);
    return rc == 1 && !scope.interrupted ? 1 : -1;
}

API int xl_mongo_client_oidc(void *client, XlOidcDispatch invoke, void *user)
{
    return with_oidc(client, NULL, invoke, user);
}

API int xl_mongo_pool_oidc(void *pool, XlOidcDispatch invoke, void *user)
{
    return pool ? with_oidc(NULL, pool, invoke, user) : 0;
}

API bool xl_mongo_oidc_busy(void *handle, bool pool, bool closing)
{
    if (!handle) return false;
    MongoOidc *owner = pool ? &((MongoPool *)handle)->oidc : mongo_owning_oidc(handle);
    if (!pool && !own_topology(handle)) closing = false;
    return owner->calling || (closing && owner->active);
}
