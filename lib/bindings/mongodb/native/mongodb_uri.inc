// Included from mongodb_binding.c so the text and URI paths share the same
// driver lifetime, error handling and Stable API configuration.
API void xl_mongo_uri_parse(const char *text, void **uri, unsigned int *domain, unsigned int *code)
{
    bson_error_t error = {0};
    *uri = parse_uri(text, &error);
    *domain = error.domain;
    *code = error.code;
}

API void *xl_mongo_uri_default(void)
{
    return mongo_initialize() ? mongoc_uri_new(NULL) : NULL;
}

API void *xl_mongo_uri_host(const char *host, int port)
{
    if (port <= 0 || port > UINT16_MAX || !mongo_initialize()) return NULL;
    return mongoc_uri_new_for_host_port(host, (uint16_t)port);
}

API void *xl_mongo_uri_copy(void *handle)
{
    return mongoc_uri_copy(handle);
}

API void xl_mongo_uri_destroy(void *handle)
{
    if (handle) mongoc_uri_destroy(handle);
}

API void *xl_mongo_uri_unescape(const char *text)
{
    return mongo_initialize() ? mongoc_uri_unescape(text) : NULL;
}

API void *xl_mongo_uri_connect(void *handle, void *api)
{
    MongoConnection *c = new_connection();
    if (c) c->client = mongoc_client_new_from_uri_with_error(handle, &c->error);
    return configure_api(c, api);
}

API void *xl_mongo_uri_pool(void *handle, void *api)
{
    MongoPool *pool = calloc(1, sizeof(*pool));
    if (!pool) return NULL;
    pool->references = 1;
    initialize_pool(pool, handle);
    return configure_pool_api(pool, api);
}

/* The Schannel backend in 2.5.10 installs file-based trust material in
 * machine stores. Only offer file options for the per-context OpenSSL path. */
#if defined(MONGOC_ENABLE_SSL_OPENSSL) && !defined(_WIN32)
#include <sys/stat.h>
#include <unistd.h>

static bool mongo_tls_path(const char *path, bool directory)
{
    if (!*path) return true;
    struct stat info;
    return path[0] == '/' && stat(path, &info) == 0 &&
           (directory ? S_ISDIR(info.st_mode) : S_ISREG(info.st_mode)) &&
           access(path, directory ? R_OK | X_OK : R_OK) == 0;
}
#endif

API bool xl_mongo_tls_files(void)
{
#if defined(MONGOC_ENABLE_SSL_OPENSSL) && !defined(_WIN32)
    return true;
#else
    return false;
#endif
}

API bool xl_mongo_client_uses_tls(void *handle)
{
    if (!mongo_connection_current(handle)) return false;
    MongoConnection *client = mongo_root_client(handle);
    return client && client->client && mongoc_uri_get_tls(mongoc_client_get_uri(client->client));
}

static bool mongo_tls_compatible(mongoc_uri_t *uri)
{
    if (mongoc_uri_has_option(uri, MONGOC_URI_TLS) && !mongoc_uri_get_tls(uri)) return false;
    const char *file_options[] = {
        MONGOC_URI_TLSCAFILE, MONGOC_URI_TLSCERTIFICATEKEYFILE, MONGOC_URI_TLSCERTIFICATEKEYFILEPASSWORD
    };
    const char *overrides[] = {
        MONGOC_URI_TLSALLOWINVALIDCERTIFICATES, MONGOC_URI_TLSALLOWINVALIDHOSTNAMES,
        MONGOC_URI_TLSINSECURE, MONGOC_URI_TLSDISABLECERTIFICATEREVOCATIONCHECK,
        MONGOC_URI_TLSDISABLEOCSPENDPOINTCHECK
    };
    for (size_t i = 0; i < sizeof(file_options) / sizeof(*file_options); ++i)
        if (mongoc_uri_has_option(uri, file_options[i])) return false;
    for (size_t i = 0; i < sizeof(overrides) / sizeof(*overrides); ++i)
        if (mongoc_uri_get_option_as_bool(uri, overrides[i], false)) return false;
    for (const mongoc_host_list_t *h = mongoc_uri_get_hosts(uri); h; h = h->next)
        if (h->host[0] == '/') return false;
    return true;
}

/* Apply the snapshot before any I/O, monitor startup or checkout. Never
 * modify settings supplied by the caller or change an existing pool. */
API int xl_mongo_uri_tls_open(void *handle, void *api, bool pooled, const char *ca_file,
                              const char *ca_directory, const char *revocations, void **result)
{
    if (!result) return 0;
    *result = NULL;
    if (!handle || !ca_file || !ca_directory || !revocations) return 0;
    if (!mongo_tls_compatible(handle)) return -1;
    mongoc_ssl_opt_t options = *mongoc_ssl_opt_get_default();
#if defined(MONGOC_ENABLE_SSL_OPENSSL) && !defined(_WIN32)
    if (!mongo_tls_path(ca_file, false) || !mongo_tls_path(ca_directory, true) ||
        !mongo_tls_path(revocations, false)) return -3;
    if (*ca_file) options.ca_file = ca_file;
    if (*ca_directory) options.ca_dir = ca_directory;
    if (*revocations) options.crl_file = revocations;
#else
    if (*ca_file || *ca_directory || *revocations) return -2;
#endif
    mongoc_uri_t *uri = mongoc_uri_copy(handle);
    if (!uri) return 0;
    if (!mongoc_uri_set_option_as_bool(uri, MONGOC_URI_TLS, true) || !mongoc_uri_get_tls(uri)) {
        mongoc_uri_destroy(uri);
        return 0;
    }
    if (pooled) {
        MongoPool *pool = xl_mongo_uri_pool(uri, api);
        if (pool && pool->pool) mongoc_client_pool_set_ssl_opts(pool->pool, &options);
        *result = pool;
    } else {
        MongoConnection *client = xl_mongo_uri_connect(uri, api);
        if (client && client->client) mongoc_client_set_ssl_opts(client->client, &options);
        *result = client;
    }
    mongoc_uri_destroy(uri);
    return *result != NULL;
}

API void *xl_mongo_uri_hosts(void *handle)
{
    return (void *)mongoc_uri_get_hosts(handle);
}

API void *xl_mongo_uri_host_next(void *item)
{
    return ((const mongoc_host_list_t *)item)->next;
}

API const char *xl_mongo_uri_host_name(void *item)
{
    return ((const mongoc_host_list_t *)item)->host;
}

API const char *xl_mongo_uri_host_address(void *item)
{
    return ((const mongoc_host_list_t *)item)->host_and_port;
}

API int xl_mongo_uri_host_port(void *item)
{
    return ((const mongoc_host_list_t *)item)->port;
}

API int xl_mongo_uri_host_family(void *item)
{
    return ((const mongoc_host_list_t *)item)->family;
}

API const char *xl_mongo_uri_get_database(void *handle)
{
    return mongoc_uri_get_database(handle);
}

API bool xl_mongo_uri_set_database(void *handle, const char *value)
{
    return mongoc_uri_set_database(handle, value);
}

API const char *xl_mongo_uri_get_username(void *handle)
{
    return mongoc_uri_get_username(handle);
}

API bool xl_mongo_uri_set_username(void *handle, const char *value)
{
    return mongoc_uri_set_username(handle, value);
}

API const char *xl_mongo_uri_get_password(void *handle)
{
    return mongoc_uri_get_password(handle);
}

API bool xl_mongo_uri_set_password(void *handle, const char *value)
{
    return mongoc_uri_set_password(handle, value);
}

API const char *xl_mongo_uri_get_auth_source(void *handle)
{
    return mongoc_uri_get_auth_source(handle);
}

API bool xl_mongo_uri_set_auth_source(void *handle, const char *value)
{
    return mongoc_uri_set_auth_source(handle, value);
}

API const char *xl_mongo_uri_get_auth_mechanism(void *handle)
{
    return mongoc_uri_get_auth_mechanism(handle);
}

API bool xl_mongo_uri_set_auth_mechanism(void *handle, const char *value)
{
    return mongoc_uri_set_auth_mechanism(handle, value);
}

API const char *xl_mongo_uri_get_appname(void *handle)
{
    return mongoc_uri_get_appname(handle);
}

API bool xl_mongo_uri_set_appname(void *handle, const char *value)
{
    return mongoc_uri_set_appname(handle, value);
}

API const char *xl_mongo_uri_get_server_monitoring_mode(void *handle)
{
    return mongoc_uri_get_server_monitoring_mode(handle);
}

API bool xl_mongo_uri_set_server_monitoring_mode(void *handle, const char *value)
{
    return mongoc_uri_set_server_monitoring_mode(handle, value);
}

API const char *xl_mongo_uri_get_replica_set(void *handle)
{
    return mongoc_uri_get_replica_set(handle);
}

API const char *xl_mongo_uri_get_srv_hostname(void *handle)
{
    return mongoc_uri_get_srv_hostname(handle);
}

API const char *xl_mongo_uri_get_srv_service_name(void *handle)
{
    return mongoc_uri_get_srv_service_name(handle);
}

API const char *xl_mongo_uri_get_string(void *handle)
{
    return mongoc_uri_get_string(handle);
}

API bool xl_mongo_uri_set_compressors(void *handle, const char *value)
{
    return mongoc_uri_set_compressors(handle, value);
}

API bool xl_mongo_uri_tls(void *handle)
{
    return mongoc_uri_get_tls(handle);
}

API bool xl_mongo_uri_has(void *handle, const char *key)
{
    return mongoc_uri_has_option(handle, key);
}

API xbytesview xl_mongo_uri_get_options(void *handle)
{
    return xl_bson_wire(mongoc_uri_get_options(handle));
}

API xbytesview xl_mongo_uri_get_credentials(void *handle)
{
    return xl_bson_wire(mongoc_uri_get_credentials(handle));
}

API xbytesview xl_mongo_uri_get_compressors(void *handle)
{
    return xl_bson_wire(mongoc_uri_get_compressors(handle));
}

API xbytesview xl_mongo_uri_properties(void *handle)
{
    bson_t properties;
    if (!mongoc_uri_get_mechanism_properties(handle, &properties)) return (xbytesview){(const unsigned char *)"", 0};
    // The static BSON wraps bytes owned by the URI, copied by @c_result on return.
    return xl_bson_wire(&properties);
}

API bool xl_mongo_uri_set_properties(void *handle, void *data)
{
    return mongoc_uri_set_mechanism_properties(handle, data);
}

API bool xl_mongo_uri_is_int32(const char *key)
{
    return mongoc_uri_option_is_int32(key);
}

API int xl_mongo_uri_get_int32(void *handle, const char *key, int fallback)
{
    return mongoc_uri_get_option_as_int32(handle, key, fallback);
}

API bool xl_mongo_uri_set_int32(void *handle, const char *key, int value)
{
    return mongoc_uri_set_option_as_int32(handle, key, value);
}

API bool xl_mongo_uri_is_int64(const char *key)
{
    return mongoc_uri_option_is_int64(key);
}

API int64_t xl_mongo_uri_get_int64(void *handle, const char *key, int64_t fallback)
{
    return mongoc_uri_get_option_as_int64(handle, key, fallback);
}

API bool xl_mongo_uri_set_int64(void *handle, const char *key, int64_t value)
{
    return mongoc_uri_set_option_as_int64(handle, key, value);
}

API bool xl_mongo_uri_is_bool(const char *key)
{
    return mongoc_uri_option_is_bool(key);
}

API bool xl_mongo_uri_get_bool(void *handle, const char *key, bool fallback)
{
    return mongoc_uri_get_option_as_bool(handle, key, fallback);
}

API bool xl_mongo_uri_set_bool(void *handle, const char *key, bool value)
{
    return mongoc_uri_set_option_as_bool(handle, key, value);
}

API bool xl_mongo_uri_is_utf8(const char *key)
{
    return mongoc_uri_option_is_utf8(key);
}

API const char *xl_mongo_uri_optional_text(void *handle, const char *key)
{
    return mongoc_uri_get_option_as_utf8(handle, key, NULL);
}

API const char *xl_mongo_uri_get_utf8(void *handle, const char *key, const char *fallback)
{
    return mongoc_uri_get_option_as_utf8(handle, key, fallback);
}

API bool xl_mongo_uri_set_utf8(void *handle, const char *key, const char *value)
{
    return mongoc_uri_set_option_as_utf8(handle, key, value);
}
