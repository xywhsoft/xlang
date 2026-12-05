#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/time.h>
#endif
#include <rabbitmq-c/amqp.h>
#include <rabbitmq-c/ssl_socket.h>

#include "../native/rabbitmq_tls.h"

static void fixture_path(char *out, size_t capacity, const char *directory, const char *name)
{
    int written = snprintf(out, capacity, "%s/%s", directory, name);
    assert(written > 0 && (size_t)written < capacity);
}

int main(void)
{
    const char *directory = getenv("XLANG_RABBIT_TLS_FIXTURE");
    const char *port = getenv("XLANG_RABBIT_TLS_PORT");
    const char *password = getenv("XLANG_RABBIT_TLS_KEY_PASSWORD");
    assert(directory && port && password);
    char ca[4096], cert[4096], pem_path[4096];
    fixture_path(ca, sizeof(ca), directory, "ca.pem");
    fixture_path(cert, sizeof(cert), directory, "client.pem");
    fixture_path(pem_path, sizeof(pem_path), directory, "client.key");
    FILE *pem = fopen(pem_path, "rb");
    assert(pem && fseek(pem, 0, SEEK_END) == 0);
    long length = ftell(pem);
    assert(length > 0 && fseek(pem, 0, SEEK_SET) == 0);
    char *key = malloc((size_t)length);
    char *temporary_password = malloc(strlen(password) + 1);
    assert(key && temporary_password);
    strcpy(temporary_password, password);
    assert(fread(key, 1, (size_t)length, pem) == (size_t)length);
    assert(fclose(pem) == 0);

    amqp_connection_state_t connection = amqp_new_connection();
    assert(connection);
    amqp_socket_t *socket = amqp_ssl_socket_new(connection);
    assert(socket);
    const xl_rabbit_tls_options options = {
        .enabled = 1, .verify_peer = 1, .verify_hostname = 1,
        .minimum_version = AMQP_TLSv1_2, .maximum_version = AMQP_TLSv1_2,
        .ca_file = ca, .certificate_file = cert, .key_password = temporary_password,
    };
    const char *operation = NULL;
    assert(xl_rabbit_configure_tls(socket, &options, key, (size_t)length, &operation) == AMQP_STATUS_OK);
    free(key);
    free(temporary_password);
    const struct timeval timeout = {12, 0};
    assert(amqp_socket_open_noblock(socket, "localhost", atoi(port), &timeout) == AMQP_STATUS_OK);
    amqp_rpc_reply_t reply = amqp_login(connection, "/", 0, 131072, 0, AMQP_SASL_METHOD_EXTERNAL, "");
    assert(reply.reply_type == AMQP_RESPONSE_NORMAL);
    assert(amqp_connection_close(connection, AMQP_REPLY_SUCCESS).reply_type == AMQP_RESPONSE_NORMAL);
    amqp_destroy_connection(connection);
    puts("RabbitMQ TLS native encrypted key buffer and password lifetime ok");
    return 0;
}
