#include <limits.h>
#include <string.h>

#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <rabbitmq-c/ssl_socket.h>

#include "rabbitmq_tls.h"

static int key_password(char *out, int capacity, int writing, void *data)
{
    (void)writing;
    const char *password = data;
    size_t length = password ? strlen(password) : 0;
    if (!length || capacity <= 0 || length >= (size_t)capacity) return 0;
    memcpy(out, password, length);
    return (int)length;
}

static int set_key_buffer(SSL_CTX *ctx, const char *certificate, const char *key, size_t key_length,
                          const char *password)
{
    if (key_length > INT_MAX) return AMQP_STATUS_INVALID_PARAMETER;
    if (SSL_CTX_use_certificate_chain_file(ctx, certificate) != 1) return AMQP_STATUS_SSL_ERROR;
    BIO *input = BIO_new_mem_buf(key, (int)key_length);
    if (!input) return AMQP_STATUS_NO_MEMORY;
    EVP_PKEY *private_key = PEM_read_bio_PrivateKey(input, NULL, key_password, (void *)password);
    BIO_free(input);
    if (!private_key) return AMQP_STATUS_SSL_ERROR;
    int loaded = SSL_CTX_use_PrivateKey(ctx, private_key);
    EVP_PKEY_free(private_key);
    return loaded == 1 ? AMQP_STATUS_OK : AMQP_STATUS_SSL_ERROR;
}

int xl_rabbit_configure_tls(amqp_socket_t *socket, const xl_rabbit_tls_options *options,
                            const char *key, size_t key_length, const char **operation)
{
    *operation = "TLS client certificate or key";
    if (!!options->certificate_file != (options->key_file || key_length) ||
        (key_length && (!key || options->key_file)) ||
        (options->key_password && !options->certificate_file)) return AMQP_STATUS_INVALID_PARAMETER;
    amqp_ssl_socket_set_verify_peer(socket, options->verify_peer);
    amqp_ssl_socket_set_verify_hostname(socket, options->verify_hostname);
    *operation = "TLS protocol versions";
    int status = amqp_ssl_socket_set_ssl_versions(socket, (amqp_tls_version_t)options->minimum_version,
                                                  (amqp_tls_version_t)options->maximum_version);
    if (status != AMQP_STATUS_OK) return status;
    if (options->default_verify_paths) {
        *operation = "TLS default trust paths";
        status = amqp_ssl_socket_enable_default_verify_paths(socket);
        if (status != AMQP_STATUS_OK) return status;
    }
    if (options->ca_file) {
        *operation = "TLS CA certificate";
        status = amqp_ssl_socket_set_cacert(socket, options->ca_file);
        if (status != AMQP_STATUS_OK) return status;
    }
    if (!options->certificate_file) return AMQP_STATUS_OK;
    *operation = "TLS client certificate or key";
    SSL_CTX *ctx = amqp_ssl_socket_get_context(socket);
    if (options->key_file) {
        SSL_CTX_set_default_passwd_cb(ctx, key_password);
        amqp_ssl_socket_set_key_passwd(socket, options->key_password);
        status = amqp_ssl_socket_set_key(socket, options->certificate_file, options->key_file);
        amqp_ssl_socket_set_key_passwd(socket, NULL);
        SSL_CTX_set_default_passwd_cb(ctx, NULL);
    } else {
        status = set_key_buffer(ctx, options->certificate_file, key, key_length, options->key_password);
    }
    if (status == AMQP_STATUS_OK && SSL_CTX_check_private_key(ctx) != 1) return AMQP_STATUS_SSL_ERROR;
    return status;
}
