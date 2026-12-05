#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#else
#include <sys/time.h>
#include <time.h>
#endif

#include <rabbitmq-c/amqp.h>
#include <rabbitmq-c/framing.h>
#include <rabbitmq-c/tcp_socket.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../include/rabbitmq_binding_abi.h"
#include "rabbitmq_fields.h"

#if defined(_WIN32) && defined(XL_SERVICE_BUILD_DLL)
#define API __declspec(dllexport)
#else
#define API
#endif

typedef struct RabbitConnection RabbitConnection;

typedef struct {
    uint64_t sequence;
    int acknowledged;
    int multiple;
    int requeue;
} RabbitConfirmation;

typedef struct RabbitConfirmationNode {
    RabbitConfirmation value;
    struct RabbitConfirmationNode *next;
} RabbitConfirmationNode;

typedef struct RabbitChannel {
    RabbitConnection *client;
    struct RabbitChannel *next;
    RabbitConfirmationNode *confirm_head;
    RabbitConfirmationNode *confirm_tail;
    uint64_t next_sequence;
    amqp_channel_t number;
    int open;
    int confirming;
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

static int take_confirmation(RabbitChannel *channel, RabbitConfirmation *out)
{
    RabbitConfirmationNode *head = channel->confirm_head;
    if (!head) return 0;
    *out = head->value;
    channel->confirm_head = head->next;
    if (!channel->confirm_head) channel->confirm_tail = NULL;
    free(head);
    return 1;
}

static void clear_confirmations(RabbitChannel *channel)
{
    RabbitConfirmation discarded;
    while (take_confirmation(channel, &discarded)) {}
}

static int transport_error(RabbitConnection *client, int status)
{
    snprintf(client->error, sizeof(client->error), "%s", amqp_error_string2(status));
    disconnect(client);
    return 0;
}

static int drain_pending(RabbitConnection *client);

static int handle_reply(RabbitConnection *client, RabbitChannel *channel, amqp_rpc_reply_t reply, int earlier_frames)
{
    if (reply.reply_type == AMQP_RESPONSE_NORMAL) return 1;
    if (reply.reply_type == AMQP_RESPONSE_LIBRARY_EXCEPTION) {
        if (earlier_frames) drain_pending(client);
        return transport_error(client, reply.library_error);
    }
    if (reply.reply_type == AMQP_RESPONSE_SERVER_EXCEPTION && reply.reply.id == AMQP_CHANNEL_CLOSE_METHOD && channel) {
        const amqp_channel_close_t *closed = reply.reply.decoded;
        int used = (int)(closed->reply_text.len < 180 ? closed->reply_text.len : 180);
        const char *text = used ? closed->reply_text.bytes : "";
        snprintf(channel->error, sizeof(channel->error), "AMQP channel error %u: %.*s",
                 (unsigned)closed->reply_code, used, text);
        if (earlier_frames) drain_pending(client);
        detach(channel);
        if (!client->connection) return 0;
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
        if (earlier_frames) drain_pending(client);
        if (!client->connection) return 0;
        amqp_connection_close_ok_t acknowledged = {0};
        amqp_send_method(client->connection, 0, AMQP_CONNECTION_CLOSE_OK_METHOD, &acknowledged);
    } else {
        snprintf(client->error, sizeof(client->error), "AMQP method failed (%d)", (int)reply.reply_type);
    }
    disconnect(client);
    return 0;
}

static int report(RabbitConnection *client, RabbitChannel *channel, amqp_rpc_reply_t reply)
{
    return handle_reply(client, channel, reply, 1);
}

static int dispatch_frame(RabbitConnection *client, const amqp_frame_t *frame,
                          RabbitChannel *waiting, RabbitConfirmation *out)
{
    if (frame->frame_type != AMQP_FRAME_METHOD) {
        transport_error(client, AMQP_STATUS_UNEXPECTED_STATE);
        return -1;
    }
    amqp_method_t method = frame->payload.method;
    amqp_rpc_reply_t close_reply = {0};
    close_reply.reply_type = AMQP_RESPONSE_SERVER_EXCEPTION;
    close_reply.reply = method;
    if (frame->channel == 0 && method.id == AMQP_CONNECTION_CLOSE_METHOD) {
        handle_reply(client, NULL, close_reply, 0);
        return -1;
    }
    RabbitChannel *channel = *channel_slot(client, frame->channel);
    if (!channel || channel->number != frame->channel) {
        transport_error(client, AMQP_STATUS_UNEXPECTED_STATE);
        return -1;
    }
    if (method.id == AMQP_CHANNEL_CLOSE_METHOD) {
        handle_reply(client, channel, close_reply, 0);
        return client->connection ? 0 : -1;
    }
    RabbitConfirmation confirmation;
    if (channel->confirming && method.id == AMQP_BASIC_ACK_METHOD) {
        const amqp_basic_ack_t *ack = method.decoded;
        confirmation = (RabbitConfirmation){ack->delivery_tag, 1, ack->multiple, 0};
    } else if (channel->confirming && method.id == AMQP_BASIC_NACK_METHOD) {
        const amqp_basic_nack_t *nack = method.decoded;
        confirmation = (RabbitConfirmation){nack->delivery_tag, 0, nack->multiple, nack->requeue};
    } else {
        transport_error(client, AMQP_STATUS_UNEXPECTED_STATE);
        return -1;
    }
    amqp_maybe_release_buffers_on_channel(client->connection, frame->channel);
    if (channel == waiting) {
        *out = confirmation;
        return 1;
    }
    RabbitConfirmationNode *node = malloc(sizeof(*node));
    if (!node) {
        transport_error(client, AMQP_STATUS_NO_MEMORY);
        return -1;
    }
    *node = (RabbitConfirmationNode){confirmation, NULL};
    if (channel->confirm_tail) channel->confirm_tail->next = node;
    else channel->confirm_head = node;
    channel->confirm_tail = node;
    return 0;
}

static int drain_pending(RabbitConnection *client)
{
    /* A synchronous RPC parks unrelated frames inside rabbitmq-c. */
    while (client->connection && amqp_frames_enqueued(client->connection)) {
        amqp_frame_t frame;
        struct timeval immediate = {0};
        int status = amqp_simple_wait_frame_noblock(client->connection, &frame, &immediate);
        if (status != AMQP_STATUS_OK) return transport_error(client, status);
        if (dispatch_frame(client, &frame, NULL, NULL) < 0) return 0;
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
    clear_confirmations(primary);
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
        if (status) status = drain_pending(client);
    }
    detach(channel);
    return status;
}

API void xl_rabbit_channel_free(void *handle)
{
    RabbitChannel *channel = handle;
    if (!channel) return;
    if (channel->open) xl_rabbit_channel_close(channel);
    clear_confirmations(channel);
    RabbitConnection *client = channel->client;
    free(channel);
    release_connection(client);
}

static int local_error(RabbitChannel *channel, const char *message)
{
    snprintf(channel->error, sizeof(channel->error), "%s", message);
    return 0;
}

API int xl_rabbit_confirm_select(void *handle)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_confirm_select(client->connection, channel->number);
    if (!report(client, channel, amqp_get_rpc_reply(client->connection))) return 0;
    if (!channel->confirming) {
        channel->confirming = 1;
        channel->next_sequence = 1;
    }
    return 1;
}

static int monotonic_ms(uint64_t *ticks)
{
#ifdef _WIN32
    *ticks = GetTickCount64();
#else
    struct timespec clock;
    if (clock_gettime(CLOCK_MONOTONIC, &clock) != 0) return 0;
    *ticks = (uint64_t)clock.tv_sec * 1000 + (uint64_t)clock.tv_nsec / 1000000;
#endif
    return 1;
}

static int poll_confirmation(RabbitChannel *channel, int timeout_ms, RabbitConfirmation *out)
{
    if (timeout_ms < 0) {
        local_error(channel, "RabbitMQ confirmation timeout must be nonnegative");
        return -1;
    }
    if (take_confirmation(channel, out)) return 1;
    RabbitConnection *client = channel->client;
    if (!client->connection || !channel->open) return -1;
    channel->error[0] = '\0';
    if (!channel->confirming) {
        local_error(channel, "RabbitMQ publisher confirms are not enabled");
        return -1;
    }

    uint64_t start;
    if (!monotonic_ms(&start)) {
        local_error(channel, "Unable to read the RabbitMQ confirmation clock");
        return -1;
    }
    int remaining = timeout_ms;
    for (;;) {
        struct timeval timeout = {remaining / 1000, (remaining % 1000) * 1000};
        amqp_frame_t frame;
        int status = amqp_simple_wait_frame_noblock(client->connection, &frame, &timeout);
        if (status == AMQP_STATUS_TIMEOUT) return 0;
        if (status != AMQP_STATUS_OK) {
            transport_error(client, status);
            return -1;
        }
        int dispatched = dispatch_frame(client, &frame, channel, out);
        if (dispatched != 0) return dispatched;
        if (!channel->open) return -1;
        uint64_t now;
        if (!monotonic_ms(&now)) {
            local_error(channel, "Unable to read the RabbitMQ confirmation clock");
            return -1;
        }
        uint64_t elapsed = now - start;
        if (elapsed >= (uint64_t)timeout_ms) return 0;
        remaining = timeout_ms - (int)elapsed;
    }
}

API int xl_rabbit_poll_confirmation(void *handle, int timeout_ms, uint64_t *sequence, int *acknowledged,
                                    int *multiple, int *requeue)
{
    RabbitConfirmation result = {0};
    int status = poll_confirmation(handle, timeout_ms, &result);
    *sequence = result.sequence;
    *acknowledged = result.acknowledged;
    *multiple = result.multiple;
    *requeue = result.requeue;
    return status;
}

API int xl_rabbit_tx_select(void *handle)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_tx_select(client->connection, channel->number);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_tx_commit(void *handle)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_tx_commit(client->connection, channel->number);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_tx_rollback(void *handle)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_tx_rollback(client->connection, channel->number);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}

static amqp_queue_declare_ok_t *declare_queue(RabbitChannel *channel, const char *name,
                                             int passive, int durable, int exclusive, int auto_delete,
                                             void *arguments)
{
    amqp_table_t table;
    if (!xl_rabbit_field_table(arguments, &table)) {
        local_error(channel, "RabbitMQ arguments require a complete AMQP field table");
        return NULL;
    }
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_queue_declare_ok_t *result = amqp_queue_declare(client->connection, channel->number,
        amqp_cstring_bytes(name), passive, durable, exclusive, auto_delete, table);
    return report(client, channel, amqp_get_rpc_reply(client->connection)) ? result : NULL;
}

API int xl_rabbit_declare(void *handle, const char *name)
{
    return declare_queue(handle, name, 0, 0, 1, 1, NULL) != NULL;
}

API void xl_rabbit_declare_queue_args(void *handle, const char *name, int passive, int durable,
                                     int exclusive, int auto_delete, void *arguments,
                                     xstrview *declared_name, unsigned int *message_count, unsigned int *consumer_count)
{
    *declared_name = (xstrview){0};
    *message_count = 0;
    *consumer_count = 0;
    const amqp_queue_declare_ok_t *result = declare_queue(handle, name, passive, durable, exclusive, auto_delete, arguments);
    if (!result) return;
    *declared_name = (xstrview){result->queue.bytes, result->queue.len};
    *message_count = result->message_count;
    *consumer_count = result->consumer_count;
}

API void xl_rabbit_declare_queue(void *handle, const char *name, int passive, int durable,
                               int exclusive, int auto_delete, xstrview *declared_name,
                               unsigned int *message_count, unsigned int *consumer_count)
{
    xl_rabbit_declare_queue_args(handle, name, passive, durable, exclusive, auto_delete, NULL,
                                declared_name, message_count, consumer_count);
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

API int xl_rabbit_declare_exchange_args(void *handle, const char *exchange, const char *kind,
                                 int passive, int durable, int auto_delete, int internal,
                                 void *arguments)
{
    RabbitChannel *channel = handle;
    amqp_table_t table;
    if (!xl_rabbit_field_table(arguments, &table)) {
        return local_error(channel, "RabbitMQ arguments require a complete AMQP field table");
    }
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_exchange_declare(client->connection, channel->number, amqp_cstring_bytes(exchange), amqp_cstring_bytes(kind),
                          passive, durable, auto_delete, internal, table);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}


API int xl_rabbit_declare_exchange(void *handle, const char *exchange, const char *kind,
                                 int passive, int durable, int auto_delete, int internal)
{
    return xl_rabbit_declare_exchange_args(handle, exchange, kind, passive, durable, auto_delete, internal, NULL);
}
API int xl_rabbit_delete_exchange(void *handle, const char *exchange, int if_unused)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_exchange_delete(client->connection, channel->number, amqp_cstring_bytes(exchange), if_unused);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_bind_queue_args(void *handle, const char *queue, const char *exchange, const char *routing_key,
                                 void *arguments)
{
    RabbitChannel *channel = handle;
    amqp_table_t table;
    if (!xl_rabbit_field_table(arguments, &table)) {
        return local_error(channel, "RabbitMQ arguments require a complete AMQP field table");
    }
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_queue_bind(client->connection, channel->number, amqp_cstring_bytes(queue),
                    amqp_cstring_bytes(exchange), amqp_cstring_bytes(routing_key), table);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}


API int xl_rabbit_bind_queue(void *handle, const char *queue, const char *exchange, const char *routing_key)
{
    return xl_rabbit_bind_queue_args(handle, queue, exchange, routing_key, NULL);
}
API int xl_rabbit_unbind_queue_args(void *handle, const char *queue, const char *exchange, const char *routing_key,
                                 void *arguments)
{
    RabbitChannel *channel = handle;
    amqp_table_t table;
    if (!xl_rabbit_field_table(arguments, &table)) {
        return local_error(channel, "RabbitMQ arguments require a complete AMQP field table");
    }
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_queue_unbind(client->connection, channel->number, amqp_cstring_bytes(queue),
                      amqp_cstring_bytes(exchange), amqp_cstring_bytes(routing_key), table);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}


API int xl_rabbit_unbind_queue(void *handle, const char *queue, const char *exchange, const char *routing_key)
{
    return xl_rabbit_unbind_queue_args(handle, queue, exchange, routing_key, NULL);
}
API int xl_rabbit_bind_exchange_args(void *handle, const char *destination, const char *source, const char *routing_key,
                                 void *arguments)
{
    RabbitChannel *channel = handle;
    amqp_table_t table;
    if (!xl_rabbit_field_table(arguments, &table)) {
        return local_error(channel, "RabbitMQ arguments require a complete AMQP field table");
    }
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_exchange_bind(client->connection, channel->number, amqp_cstring_bytes(destination),
                       amqp_cstring_bytes(source), amqp_cstring_bytes(routing_key), table);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}


API int xl_rabbit_bind_exchange(void *handle, const char *destination, const char *source, const char *routing_key)
{
    return xl_rabbit_bind_exchange_args(handle, destination, source, routing_key, NULL);
}
API int xl_rabbit_unbind_exchange_args(void *handle, const char *destination, const char *source, const char *routing_key,
                                 void *arguments)
{
    RabbitChannel *channel = handle;
    amqp_table_t table;
    if (!xl_rabbit_field_table(arguments, &table)) {
        return local_error(channel, "RabbitMQ arguments require a complete AMQP field table");
    }
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_exchange_unbind(client->connection, channel->number, amqp_cstring_bytes(destination),
                         amqp_cstring_bytes(source), amqp_cstring_bytes(routing_key), table);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}


API int xl_rabbit_unbind_exchange(void *handle, const char *destination, const char *source, const char *routing_key)
{
    return xl_rabbit_unbind_exchange_args(handle, destination, source, routing_key, NULL);
}
static int publish(RabbitChannel *channel, const char *exchange, const char *routing_key,
                   const char *data, size_t length, uint64_t *sequence)
{
    RabbitConnection *client = channel->client;
    if (channel->confirming && channel->next_sequence == 0) {
        return local_error(channel, "RabbitMQ publisher sequence numbers are exhausted");
    }
    amqp_bytes_t payload = { length, (void *)data };
    int rc = amqp_basic_publish(client->connection, channel->number, amqp_cstring_bytes(exchange),
                                amqp_cstring_bytes(routing_key), 0, 0, NULL, payload);
    if (rc != AMQP_STATUS_OK) return transport_error(client, rc);
    if (sequence) *sequence = channel->next_sequence;
    if (channel->confirming) ++channel->next_sequence;
    return 1;
}

API int xl_rabbit_publish_to(void *handle, const char *exchange, const char *routing_key,
                            const char *data, size_t length)
{
    return publish(handle, exchange, routing_key, data, length, NULL);
}

API uint64_t xl_rabbit_publish_tracked(void *handle, const char *exchange, const char *routing_key,
                                     const char *data, size_t length)
{
    RabbitChannel *channel = handle;
    if (!channel->confirming) {
        local_error(channel, "RabbitMQ publisher confirms are not enabled");
        return 0;
    }
    uint64_t sequence = 0;
    publish(channel, exchange, routing_key, data, length, &sequence);
    return sequence;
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
