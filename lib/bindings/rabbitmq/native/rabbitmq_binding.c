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

typedef struct RabbitConnection RabbitConnection;

typedef struct RabbitChannel {
    RabbitConnection *client;
    struct RabbitChannel *next;
    amqp_channel_t number;
    int open;
    char error[256];
} RabbitChannel;

struct RabbitConnection {
    RabbitChannel primary;
    amqp_connection_state_t connection;
    RabbitChannel *channels;
    unsigned int references;
    unsigned int maximum;
    char error[256];
};

typedef struct {
    amqp_message_t content;
    uint64_t tag;
    int found;
} RabbitDelivery;

static void disconnect(RabbitConnection *client)
{
    if (!client->connection) return;
    amqp_destroy_connection(client->connection);
    client->connection = NULL;
}

static void release_connection(RabbitConnection *client)
{
    if (--client->references == 0) free(client);
}

static RabbitChannel **channel_slot(RabbitConnection *client, unsigned int number)
{
    RabbitChannel **slot = &client->channels;
    while (*slot && (*slot)->number < number) slot = &(*slot)->next;
    return slot;
}

static void detach(RabbitChannel *channel)
{
    if (!channel->open) return;
    RabbitChannel **slot = channel_slot(channel->client, channel->number);
    *slot = channel->next;
    channel->open = 0;
    channel->next = NULL;
}

static int transport_error(RabbitConnection *client, int status)
{
    snprintf(client->error, sizeof(client->error), "%s", amqp_error_string2(status));
    disconnect(client);
    return 0;
}

static int report(RabbitConnection *client, RabbitChannel *channel, amqp_rpc_reply_t reply)
{
    if (reply.reply_type == AMQP_RESPONSE_NORMAL) return 1;
    if (reply.reply_type == AMQP_RESPONSE_LIBRARY_EXCEPTION) {
        return transport_error(client, reply.library_error);
    }
    if (reply.reply_type == AMQP_RESPONSE_SERVER_EXCEPTION && reply.reply.id == AMQP_CHANNEL_CLOSE_METHOD && channel) {
        const amqp_channel_close_t *closed = reply.reply.decoded;
        int used = (int)(closed->reply_text.len < 180 ? closed->reply_text.len : 180);
        const char *text = used ? closed->reply_text.bytes : "";
        snprintf(channel->error, sizeof(channel->error), "AMQP channel error %u: %.*s",
                 (unsigned)closed->reply_code, used, text);
        detach(channel);
        amqp_channel_close_ok_t acknowledged = {0};
        int status = amqp_send_method(client->connection, channel->number, AMQP_CHANNEL_CLOSE_OK_METHOD, &acknowledged);
        if (status != AMQP_STATUS_OK) transport_error(client, status);
        return 0;
    } else if (reply.reply_type == AMQP_RESPONSE_SERVER_EXCEPTION && reply.reply.id == AMQP_CONNECTION_CLOSE_METHOD) {
        const amqp_connection_close_t *closed = reply.reply.decoded;
        int used = (int)(closed->reply_text.len < 180 ? closed->reply_text.len : 180);
        const char *text = used ? closed->reply_text.bytes : "";
        snprintf(client->error, sizeof(client->error), "AMQP connection error %u: %.*s",
                 (unsigned)closed->reply_code, used, text);
        amqp_connection_close_ok_t acknowledged = {0};
        amqp_send_method(client->connection, 0, AMQP_CONNECTION_CLOSE_OK_METHOD, &acknowledged);
    } else {
        snprintf(client->error, sizeof(client->error), "AMQP method failed (%d)", (int)reply.reply_type);
    }
    disconnect(client);
    return 0;
}

static int drain_pending(RabbitConnection *client)
{
    /* Synchronous calls can queue channel.close frames for other channels.
       This binding does not yet start asynchronous delivery or return streams. */
    while (client->connection && amqp_frames_enqueued(client->connection)) {
        amqp_frame_t frame;
        struct timeval immediate = {0};
        int status = amqp_simple_wait_frame_noblock(client->connection, &frame, &immediate);
        if (status != AMQP_STATUS_OK) return transport_error(client, status);
        if (frame.frame_type != AMQP_FRAME_METHOD) return transport_error(client, AMQP_STATUS_UNEXPECTED_STATE);
        amqp_rpc_reply_t reply = {0};
        reply.reply_type = AMQP_RESPONSE_SERVER_EXCEPTION;
        reply.reply = frame.payload.method;
        if (frame.channel == 0 && reply.reply.id == AMQP_CONNECTION_CLOSE_METHOD) {
            return report(client, NULL, reply);
        }
        if (reply.reply.id != AMQP_CHANNEL_CLOSE_METHOD) return transport_error(client, AMQP_STATUS_UNEXPECTED_STATE);
        RabbitChannel *channel = *channel_slot(client, frame.channel);
        if (!channel || channel->number != frame.channel) return transport_error(client, AMQP_STATUS_UNEXPECTED_STATE);
        report(client, channel, reply);
    }
    return client->connection != NULL;
}

static int open_channel(RabbitChannel *channel)
{
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_channel_open(client->connection, channel->number);
    if (!report(client, channel, amqp_get_rpc_reply(client->connection))) return 0;
    RabbitChannel **slot = channel_slot(client, channel->number);
    channel->next = *slot;
    *slot = channel;
    channel->open = 1;
    return 1;
}

API void *xl_rabbit_open(const char *host, int port, const char *user, const char *password,
                         const char *vhost, int timeout_ms)
{
    RabbitConnection *client = calloc(1, sizeof(*client));
    if (!client) return NULL;
    client->references = 1;
    RabbitChannel *primary = &client->primary;
    primary->client = client;
    primary->number = 1;
    client->connection = amqp_new_connection();
    if (!client->connection) {
        transport_error(client, AMQP_STATUS_NO_MEMORY);
        return primary;
    }
    amqp_socket_t *socket = amqp_tcp_socket_new(client->connection);
    if (!socket) {
        transport_error(client, AMQP_STATUS_NO_MEMORY);
        return primary;
    }
    struct timeval timeout = { timeout_ms / 1000, (timeout_ms % 1000) * 1000 };
    int rc = amqp_socket_open_noblock(socket, host, port, &timeout);
    if (rc) {
        transport_error(client, rc);
        return primary;
    }
    rc = amqp_set_rpc_timeout(client->connection, &timeout);
    if (rc) {
        transport_error(client, rc);
        return primary;
    }
    if (!report(client, NULL, amqp_login(client->connection, vhost, 0, 131072, 0,
                                        AMQP_SASL_METHOD_PLAIN, user, password))) return primary;
    int maximum = amqp_get_channel_max(client->connection);
    client->maximum = maximum > 0 ? (unsigned int)maximum : UINT16_MAX;
    open_channel(primary);
    return primary;
}

API void xl_rabbit_close(void *handle)
{
    RabbitChannel *primary = handle;
    if (!primary) return;
    RabbitConnection *client = primary->client;
    disconnect(client);
    detach(primary);
    release_connection(client);
}

API int xl_rabbit_ready(void *handle)
{
    RabbitChannel *channel = handle;
    if (!channel || !drain_pending(channel->client) || !channel->open) return 0;
    channel->error[0] = '\0';
    return 1;
}

API const char *xl_rabbit_error(void *handle)
{
    RabbitChannel *channel = handle;
    if (!channel) return "Unable to allocate RabbitMQ operation";
    if (channel->error[0]) return channel->error;
    if (channel->client->connection) return "RabbitMQ channel is closed";
    return channel->client->error[0] ? channel->client->error : "RabbitMQ connection is closed";
}

API const char *xl_rabbit_connection_error(void *handle)
{
    RabbitConnection *client = ((RabbitChannel *)handle)->client;
    return client->error[0] ? client->error : "RabbitMQ connection is closed";
}

API void *xl_rabbit_channel_open(void *handle, unsigned int requested)
{
    RabbitConnection *client = ((RabbitChannel *)handle)->client;
    if (!drain_pending(client)) return NULL;
    unsigned int number = requested;
    if (number == 0) {
        number = 1;
        for (RabbitChannel *item = client->channels; item && item->number == number; item = item->next) ++number;
    }
    if (number > client->maximum) {
        snprintf(client->error, sizeof(client->error), "RabbitMQ channel limit is %u", client->maximum);
        return NULL;
    }
    RabbitChannel *existing = *channel_slot(client, number);
    if (existing && existing->number == number) {
        snprintf(client->error, sizeof(client->error), "RabbitMQ channel %u is already open", number);
        return NULL;
    }
    RabbitChannel *channel = calloc(1, sizeof(*channel));
    if (!channel) {
        snprintf(client->error, sizeof(client->error), "Unable to allocate RabbitMQ channel");
        return NULL;
    }
    channel->client = client;
    channel->number = (amqp_channel_t)number;
    client->error[0] = '\0';
    if (!open_channel(channel)) {
        if (channel->error[0]) snprintf(client->error, sizeof(client->error), "%s", channel->error);
        free(channel);
        return NULL;
    }
    ++client->references;
    return channel;
}

API unsigned int xl_rabbit_channel_number(void *handle)
{
    return ((RabbitChannel *)handle)->number;
}

API unsigned int xl_rabbit_channel_max(void *handle)
{
    return ((RabbitChannel *)handle)->client->maximum;
}

API int xl_rabbit_channel_close(void *handle)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    int status = 1;
    if (drain_pending(client) && channel->open) {
        status = report(client, channel, amqp_channel_close(client->connection, channel->number, AMQP_REPLY_SUCCESS));
    }
    detach(channel);
    return status;
}

API void xl_rabbit_channel_free(void *handle)
{
    RabbitChannel *channel = handle;
    if (!channel) return;
    if (channel->open) xl_rabbit_channel_close(channel);
    RabbitConnection *client = channel->client;
    free(channel);
    release_connection(client);
}

static amqp_queue_declare_ok_t *declare_queue(RabbitChannel *channel, const char *name,
                                             int passive, int durable, int exclusive, int auto_delete)
{
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_queue_declare_ok_t *result = amqp_queue_declare(client->connection, channel->number,
        amqp_cstring_bytes(name), passive, durable, exclusive, auto_delete, amqp_empty_table);
    return report(client, channel, amqp_get_rpc_reply(client->connection)) ? result : NULL;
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
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    *message_count = 0;
    amqp_maybe_release_buffers(client->connection);
    const amqp_queue_purge_ok_t *result = amqp_queue_purge(client->connection, channel->number, amqp_cstring_bytes(queue));
    if (!report(client, channel, amqp_get_rpc_reply(client->connection))) return 0;
    *message_count = result->message_count;
    return 1;
}

API int xl_rabbit_delete_queue(void *handle, const char *queue, int if_unused, int if_empty,
                              unsigned int *message_count)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    *message_count = 0;
    amqp_maybe_release_buffers(client->connection);
    const amqp_queue_delete_ok_t *result = amqp_queue_delete(client->connection, channel->number,
        amqp_cstring_bytes(queue), if_unused, if_empty);
    if (!report(client, channel, amqp_get_rpc_reply(client->connection))) return 0;
    *message_count = result->message_count;
    return 1;
}

API int xl_rabbit_declare_exchange(void *handle, const char *exchange, const char *kind,
                                 int passive, int durable, int auto_delete, int internal)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_exchange_declare(client->connection, channel->number, amqp_cstring_bytes(exchange), amqp_cstring_bytes(kind),
                          passive, durable, auto_delete, internal, amqp_empty_table);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_delete_exchange(void *handle, const char *exchange, int if_unused)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_exchange_delete(client->connection, channel->number, amqp_cstring_bytes(exchange), if_unused);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_bind_queue(void *handle, const char *queue, const char *exchange, const char *routing_key)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_queue_bind(client->connection, channel->number, amqp_cstring_bytes(queue),
                    amqp_cstring_bytes(exchange), amqp_cstring_bytes(routing_key), amqp_empty_table);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_unbind_queue(void *handle, const char *queue, const char *exchange, const char *routing_key)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_queue_unbind(client->connection, channel->number, amqp_cstring_bytes(queue),
                      amqp_cstring_bytes(exchange), amqp_cstring_bytes(routing_key), amqp_empty_table);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_bind_exchange(void *handle, const char *destination, const char *source, const char *routing_key)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_exchange_bind(client->connection, channel->number, amqp_cstring_bytes(destination),
                       amqp_cstring_bytes(source), amqp_cstring_bytes(routing_key), amqp_empty_table);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_unbind_exchange(void *handle, const char *destination, const char *source, const char *routing_key)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_exchange_unbind(client->connection, channel->number, amqp_cstring_bytes(destination),
                         amqp_cstring_bytes(source), amqp_cstring_bytes(routing_key), amqp_empty_table);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_publish_to(void *handle, const char *exchange, const char *routing_key,
                            const char *data, size_t length)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    amqp_bytes_t payload = { length, (void *)data };
    int rc = amqp_basic_publish(client->connection, channel->number, amqp_cstring_bytes(exchange),
                                amqp_cstring_bytes(routing_key), 0, 0, NULL, payload);
    if (!rc) return 1;
    return transport_error(client, rc);
}

API int xl_rabbit_publish(void *handle, const char *queue, const char *data, size_t length)
{
    return xl_rabbit_publish_to(handle, "", queue, data, length);
}

API void *xl_rabbit_get(void *handle, const char *queue)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    RabbitDelivery *delivery = calloc(1, sizeof(*delivery));
    if (!delivery) {
        snprintf(channel->error, sizeof(channel->error), "Unable to allocate RabbitMQ delivery");
        return NULL;
    }
    amqp_maybe_release_buffers(client->connection);
    amqp_rpc_reply_t reply = amqp_basic_get(client->connection, channel->number, amqp_cstring_bytes(queue), 0);
    if (!report(client, channel, reply)) {
        free(delivery);
        return NULL;
    }
    if (reply.reply.id == AMQP_BASIC_GET_EMPTY_METHOD) return delivery;
    if (reply.reply.id != AMQP_BASIC_GET_OK_METHOD) {
        transport_error(client, AMQP_STATUS_UNEXPECTED_STATE);
        free(delivery);
        return NULL;
    }
    delivery->tag = ((const amqp_basic_get_ok_t *)reply.reply.decoded)->delivery_tag;
    if (!report(client, channel, amqp_read_message(client->connection, channel->number, &delivery->content, 0))) {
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

API int xl_rabbit_ack_selected(void *handle, uint64_t tag, int multiple)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    int rc = amqp_basic_ack(client->connection, channel->number, tag, multiple);
    if (!rc) return 1;
    return transport_error(client, rc);
}

API int xl_rabbit_ack(void *handle, uint64_t tag)
{
    return xl_rabbit_ack_selected(handle, tag, 0);
}

API int xl_rabbit_nack(void *handle, uint64_t tag, int multiple, int requeue)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    int rc = amqp_basic_nack(client->connection, channel->number, tag, multiple, requeue);
    if (!rc) return 1;
    return transport_error(client, rc);
}

API int xl_rabbit_reject(void *handle, uint64_t tag, int requeue)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    int rc = amqp_basic_reject(client->connection, channel->number, tag, requeue);
    if (!rc) return 1;
    return transport_error(client, rc);
}

API void xl_rabbit_free(void *data)
{
    free(data);
}
