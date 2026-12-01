#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/time.h>
#endif

#include <rabbitmq-c/amqp.h>
#include <rabbitmq-c/framing.h>
#include <rabbitmq-c/tcp_socket.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) && defined(XL_SERVICE_BUILD_DLL)
#define API __declspec(dllexport)
#else
#define API
#endif

enum { CHANNEL = 1 };

typedef struct {
    amqp_connection_state_t connection;
    int ready;
    char error[256];
} RabbitConnection;

typedef struct {
    amqp_message_t content;
    uint64_t tag;
    int found;
} RabbitDelivery;

static int report(RabbitConnection *client, amqp_rpc_reply_t reply)
{
    if (reply.reply_type == AMQP_RESPONSE_NORMAL) return 1;
    client->ready = 0;
    if (reply.reply_type == AMQP_RESPONSE_LIBRARY_EXCEPTION) {
        snprintf(client->error, sizeof(client->error), "%s", amqp_error_string2(reply.library_error));
    } else if (reply.reply_type == AMQP_RESPONSE_SERVER_EXCEPTION && reply.reply.id == AMQP_CHANNEL_CLOSE_METHOD) {
        const amqp_channel_close_t *closed = reply.reply.decoded;
        int used = (int)(closed->reply_text.len < 180 ? closed->reply_text.len : 180);
        snprintf(client->error, sizeof(client->error), "AMQP channel error %u: %.*s",
                 (unsigned)closed->reply_code, used, (const char *)closed->reply_text.bytes);
    } else if (reply.reply_type == AMQP_RESPONSE_SERVER_EXCEPTION && reply.reply.id == AMQP_CONNECTION_CLOSE_METHOD) {
        const amqp_connection_close_t *closed = reply.reply.decoded;
        int used = (int)(closed->reply_text.len < 180 ? closed->reply_text.len : 180);
        snprintf(client->error, sizeof(client->error), "AMQP connection error %u: %.*s",
                 (unsigned)closed->reply_code, used, (const char *)closed->reply_text.bytes);
    } else {
        snprintf(client->error, sizeof(client->error), "AMQP method failed (%d)", (int)reply.reply_type);
    }
    return 0;
}

API void *xl_rabbit_open(const char *host, int port, const char *user, const char *password,
                         const char *vhost, int timeout_ms)
{
    RabbitConnection *client = calloc(1, sizeof(*client));
    if (!client) return NULL;
    client->connection = amqp_new_connection();
    if (!client->connection) return client;
    amqp_socket_t *socket = amqp_tcp_socket_new(client->connection);
    if (!socket) return client;
    struct timeval timeout = { timeout_ms / 1000, (timeout_ms % 1000) * 1000 };
    int rc = amqp_socket_open_noblock(socket, host, port, &timeout);
    if (rc) {
        snprintf(client->error, sizeof(client->error), "%s", amqp_error_string2(rc));
        return client;
    }
    rc = amqp_set_rpc_timeout(client->connection, &timeout);
    if (rc) {
        snprintf(client->error, sizeof(client->error), "%s", amqp_error_string2(rc));
        return client;
    }
    if (!report(client, amqp_login(client->connection, vhost, 0, 131072, 0,
                                  AMQP_SASL_METHOD_PLAIN, user, password))) return client;
    amqp_channel_open(client->connection, CHANNEL);
    client->ready = report(client, amqp_get_rpc_reply(client->connection));
    return client;
}

API void xl_rabbit_close(void *handle)
{
    RabbitConnection *client = handle;
    if (!client) return;
    if (client->connection) amqp_destroy_connection(client->connection);
    free(client);
}

API int xl_rabbit_ready(void *handle)
{
    RabbitConnection *client = handle;
    return client && client->ready;
}

API const char *xl_rabbit_error(void *handle)
{
    RabbitConnection *client = handle;
    return client && client->error[0] ? client->error : "Unable to allocate RabbitMQ operation";
}

API int xl_rabbit_declare(void *handle, const char *name)
{
    RabbitConnection *client = handle;
    amqp_queue_declare(client->connection, CHANNEL, amqp_cstring_bytes(name), 0, 0, 1, 1, amqp_empty_table);
    return report(client, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_publish(void *handle, const char *queue, const char *data, size_t length)
{
    RabbitConnection *client = handle;
    amqp_bytes_t payload = { length, (void *)data };
    int rc = amqp_basic_publish(client->connection, CHANNEL, amqp_empty_bytes,
                                amqp_cstring_bytes(queue), 0, 0, NULL, payload);
    if (!rc) return 1;
    client->ready = 0;
    snprintf(client->error, sizeof(client->error), "%s", amqp_error_string2(rc));
    return 0;
}

API void *xl_rabbit_get(void *handle, const char *queue)
{
    RabbitConnection *client = handle;
    RabbitDelivery *delivery = calloc(1, sizeof(*delivery));
    if (!delivery) return NULL;
    amqp_maybe_release_buffers(client->connection);
    amqp_rpc_reply_t reply = amqp_basic_get(client->connection, CHANNEL, amqp_cstring_bytes(queue), 0);
    if (!report(client, reply)) {
        free(delivery);
        return NULL;
    }
    if (reply.reply.id == AMQP_BASIC_GET_EMPTY_METHOD) return delivery;
    if (reply.reply.id != AMQP_BASIC_GET_OK_METHOD) {
        client->ready = 0;
        snprintf(client->error, sizeof(client->error), "Unexpected AMQP basic.get reply");
        free(delivery);
        return NULL;
    }
    delivery->tag = ((const amqp_basic_get_ok_t *)reply.reply.decoded)->delivery_tag;
    if (!report(client, amqp_read_message(client->connection, CHANNEL, &delivery->content, 0))) {
        free(delivery);
        return NULL;
    }
    delivery->found = 1;
    return delivery;
}

API int xl_rabbit_found(void *handle)
{
    return ((RabbitDelivery *)handle)->found;
}

API uint64_t xl_rabbit_tag(void *handle)
{
    return ((RabbitDelivery *)handle)->tag;
}

API size_t xl_rabbit_length(void *handle)
{
    return ((RabbitDelivery *)handle)->content.body.len;
}

API void *xl_rabbit_copy_body(void *handle)
{
    amqp_bytes_t data = ((RabbitDelivery *)handle)->content.body;
    void *copy = malloc(data.len ? data.len : 1);
    if (copy && data.len) memcpy(copy, data.bytes, data.len);
    return copy;
}

API void xl_rabbit_dispose(void *handle)
{
    RabbitDelivery *delivery = handle;
    if (delivery->found) amqp_destroy_message(&delivery->content);
    free(delivery);
}

API int xl_rabbit_ack(void *handle, uint64_t tag)
{
    RabbitConnection *client = handle;
    int rc = amqp_basic_ack(client->connection, CHANNEL, tag, 0);
    if (!rc) return 1;
    client->ready = 0;
    snprintf(client->error, sizeof(client->error), "%s", amqp_error_string2(rc));
    return 0;
}

API void xl_rabbit_free(void *data)
{
    free(data);
}
