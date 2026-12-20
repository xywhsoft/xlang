/* Compile alone against the pinned SDK and OpenSSL. Only ENGINE selection and
 * key lookup are simulated. Keep the SDK socket and certificate checks real. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/time.h>
#endif
#include <rabbitmq-c/amqp.h>
#include <rabbitmq-c/ssl_socket.h>

static unsigned int loads;

static int choose_engine(const char *name)
{
    if (!name || !strcmp(name, "fixture")) return AMQP_STATUS_OK;
    return AMQP_STATUS_SSL_SET_ENGINE_FAILED;
}

static int load_key(amqp_socket_t *socket, const char *certificate, const char *id)
{
    assert(socket && !strcmp(certificate, "test.pem") && !strcmp(id, "fixture-key"));
    ++loads;
    /* Even a successful engine return must not bypass SSL_CTX_check_private_key. */
    return AMQP_STATUS_OK;
}

#define amqp_set_ssl_engine choose_engine
#define amqp_ssl_socket_set_key_engine load_key
#include "../native/rabbitmq_tls.c"

static int configure(amqp_socket_t *socket, const xl_rabbit_tls_options *options)
{
    const char *operation = NULL;
    int status = xl_rabbit_configure_tls_ex(socket, options, NULL, 0, "fixture-key", &operation);
    assert(operation);
    if (status != AMQP_STATUS_INVALID_PARAMETER) assert(!strcmp(operation, "TLS engine key"));
    return status;
}

int main(void)
{
#ifdef _WIN32
    WSADATA wsa;
    assert(!WSAStartup(MAKEWORD(2, 2), &wsa));
#endif
    amqp_connection_state_t connection = amqp_new_connection();
    assert(connection);
    amqp_socket_t *socket = amqp_ssl_socket_new(connection);
    assert(socket);
    xl_rabbit_tls_options options = {
        .enabled = 1, .verify_peer = 1, .verify_hostname = 1,
        .minimum_version = AMQP_TLSv1_2, .maximum_version = AMQP_TLSv1_2,
        .certificate_file = "test.pem",
    };
    assert(configure(socket, &options) == AMQP_STATUS_SSL_SET_ENGINE_FAILED);
    assert(xl_rabbit_select_engine("fixture") == AMQP_STATUS_OK);
    options.key_file = "conflict";
    assert(configure(socket, &options) == AMQP_STATUS_INVALID_PARAMETER);
    options.key_file = NULL;
    options.key_password = "conflict";
    assert(configure(socket, &options) == AMQP_STATUS_INVALID_PARAMETER);
    options.key_password = NULL;
    const char *operation;
    assert(xl_rabbit_configure_tls_ex(socket, &options, "x", 1, "fixture-key", &operation)
           == AMQP_STATUS_INVALID_PARAMETER);
    assert(xl_rabbit_configure_tls_ex(socket, &options, NULL, 0, "", &operation)
           == AMQP_STATUS_INVALID_PARAMETER);
    assert(loads == 0);
    assert(configure(socket, &options) == AMQP_STATUS_SSL_ERROR);
    assert(loads == 1);
    assert(xl_rabbit_select_engine("missing") == AMQP_STATUS_SSL_SET_ENGINE_FAILED);
    assert(configure(socket, &options) == AMQP_STATUS_SSL_SET_ENGINE_FAILED);
    assert(xl_rabbit_select_engine("fixture") == AMQP_STATUS_OK);
    assert(xl_rabbit_select_engine(NULL) == AMQP_STATUS_OK);
    assert(configure(socket, &options) == AMQP_STATUS_SSL_SET_ENGINE_FAILED);
    assert(loads == 1);
    assert(amqp_destroy_connection(connection) == AMQP_STATUS_OK);
#ifdef _WIN32
    WSACleanup();
#endif
    puts("RabbitMQ TLS engine selection, reset and missing key checks ok");
    return 0;
}
