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

#include "../include/rabbitmq_binding_abi.h"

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

static amqp_queue_declare_ok_t *declare_queue(RabbitConnection *client, const char *name,
                                             int passive, int durable, int exclusive, int auto_delete)
{
    amqp_maybe_release_buffers(client->connection);
    amqp_queue_declare_ok_t *result = amqp_queue_declare(client->connection, CHANNEL,
        amqp_cstring_bytes(name), passive, durable, exclusive, auto_delete, amqp_empty_table);
    return report(client, amqp_get_rpc_reply(client->connection)) ? result : NULL;
}

API int xl_rabbit_declare(void *handle, const char *name)
{
    return declare_queue(handle, name, 0, 0, 1, 1) != NULL;
}

API void xl_rabbit_declare_queue(void *handle, const char *name, int passive, int durable,
                               int exclusive, int auto_delete, xstrview *declared_name,
                               unsigned int *message_count, unsigned int *consumer_count)
{
    *declared_name = (xstrview){0};
    *message_count = 0;
    *consumer_count = 0;
    const amqp_queue_declare_ok_t *result = declare_queue(handle, name, passive, durable, exclusive, auto_delete);
    if (!result) return;
    *declared_name = (xstrview){result->queue.bytes, result->queue.len};
    *message_count = result->message_count;
    *consumer_count = result->consumer_count;
}

API int xl_rabbit_purge_queue(void *handle, const char *queue, unsigned int *message_count)
{
    RabbitConnection *client = handle;
    *message_count = 0;
    amqp_maybe_release_buffers(client->connection);
    const amqp_queue_purge_ok_t *result = amqp_queue_purge(client->connection, CHANNEL, amqp_cstring_bytes(queue));
    if (!report(client, amqp_get_rpc_reply(client->connection))) return 0;
    *message_count = result->message_count;
    return 1;
}

API int xl_rabbit_delete_queue(void *handle, const char *queue, int if_unused, int if_empty,
                              unsigned int *message_count)
{
    RabbitConnection *client = handle;
    *message_count = 0;
    amqp_maybe_release_buffers(client->connection);
    const amqp_queue_delete_ok_t *result = amqp_queue_delete(client->connection, CHANNEL,
        amqp_cstring_bytes(queue), if_unused, if_empty);
    if (!report(client, amqp_get_rpc_reply(client->connection))) return 0;
    *message_count = result->message_count;
    return 1;
}

API int xl_rabbit_declare_exchange(void *handle, const char *exchange, const char *kind,
                                 int passive, int durable, int auto_delete, int internal)
{
    RabbitConnection *client = handle;
    amqp_maybe_release_buffers(client->connection);
    amqp_exchange_declare(client->connection, CHANNEL, amqp_cstring_bytes(exchange), amqp_cstring_bytes(kind),
                          passive, durable, auto_delete, internal, amqp_empty_table);
    return report(client, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_delete_exchange(void *handle, const char *exchange, int if_unused)
{
    RabbitConnection *client = handle;
    amqp_maybe_release_buffers(client->connection);
    amqp_exchange_delete(client->connection, CHANNEL, amqp_cstring_bytes(exchange), if_unused);
    return report(client, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_bind_queue(void *handle, const char *queue, const char *exchange, const char *routing_key)
{
    RabbitConnection *client = handle;
    amqp_maybe_release_buffers(client->connection);
    amqp_queue_bind(client->connection, CHANNEL, amqp_cstring_bytes(queue),
                    amqp_cstring_bytes(exchange), amqp_cstring_bytes(routing_key), amqp_empty_table);
    return report(client, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_unbind_queue(void *handle, const char *queue, const char *exchange, const char *routing_key)
{
    RabbitConnection *client = handle;
    amqp_maybe_release_buffers(client->connection);
    amqp_queue_unbind(client->connection, CHANNEL, amqp_cstring_bytes(queue),
                      amqp_cstring_bytes(exchange), amqp_cstring_bytes(routing_key), amqp_empty_table);
    return report(client, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_bind_exchange(void *handle, const char *destination, const char *source, const char *routing_key)
{
    RabbitConnection *client = handle;
    amqp_maybe_release_buffers(client->connection);
    amqp_exchange_bind(client->connection, CHANNEL, amqp_cstring_bytes(destination),
                       amqp_cstring_bytes(source), amqp_cstring_bytes(routing_key), amqp_empty_table);
    return report(client, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_unbind_exchange(void *handle, const char *destination, const char *source, const char *routing_key)
{
    RabbitConnection *client = handle;
    amqp_maybe_release_buffers(client->connection);
    amqp_exchange_unbind(client->connection, CHANNEL, amqp_cstring_bytes(destination),
                         amqp_cstring_bytes(source), amqp_cstring_bytes(routing_key), amqp_empty_table);
    return report(client, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_publish_to(void *handle, const char *exchange, const char *routing_key,
                            const char *data, size_t length)
{
    RabbitConnection *client = handle;
    amqp_bytes_t payload = { length, (void *)data };
    int rc = amqp_basic_publish(client->connection, CHANNEL, amqp_cstring_bytes(exchange),
                                amqp_cstring_bytes(routing_key), 0, 0, NULL, payload);
    if (!rc) return 1;
    client->ready = 0;
    snprintf(client->error, sizeof(client->error), "%s", amqp_error_string2(rc));
    return 0;
}

API int xl_rabbit_publish(void *handle, const char *queue, const char *data, size_t length)
{
    return xl_rabbit_publish_to(handle, "", queue, data, length);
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
