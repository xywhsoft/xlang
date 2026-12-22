#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <time.h>
#endif

#include <rabbitmq-c/amqp.h>
#include <rabbitmq-c/framing.h>
#include <rabbitmq-c/tcp_socket.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../include/rabbitmq_binding_abi.h"
#include "../include/rabbitmq_connection_abi.h"
#include "../include/rabbitmq_properties_abi.h"
#include "rabbitmq_fields.h"
#ifdef XL_RABBITMQ_TLS
#include <rabbitmq-c/ssl_socket.h>
#include "rabbitmq_tls.h"
#endif

#if defined(_WIN32) && defined(XL_SERVICE_BUILD_DLL)
#define API __declspec(dllexport)
#else
#define API
#endif

typedef struct RabbitConnection RabbitConnection;
typedef struct RabbitConsumer RabbitConsumer;
typedef struct RabbitDelivery RabbitDelivery;

typedef struct {
    RabbitDelivery *head;
    RabbitDelivery *tail;
} RabbitDeliveryQueue;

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

/* A close shortstr is bounded by one length octet. Keep it before any
 * drain, acknowledgement or teardown can recycle the SDK's frame pool. */
typedef struct {
    int response;
    int library_error;
    uint32_t close_method;
    uint32_t failed_method;
    uint16_t reply_code;
    uint8_t length;
    unsigned char text[UINT8_MAX];
} RabbitFailure;

typedef struct RabbitChannel {
    RabbitConnection *client;
    struct RabbitChannel *next;
    RabbitConfirmationNode *confirm_head;
    RabbitConfirmationNode *confirm_tail;
    RabbitDeliveryQueue returns;
    RabbitConsumer *consumers;
    RabbitConsumer *receiving;
    RabbitDelivery *incoming;
    size_t received;
    uint64_t next_sequence;
    amqp_channel_t number;
    int open;
    int confirming;
    RabbitFailure failure;
    char error[256];
} RabbitChannel;

typedef struct RabbitBlockNotice {
    struct RabbitBlockNotice *next;
    int blocked;
    size_t length;
    uint8_t reason[UINT8_MAX];
} RabbitBlockNotice;

struct RabbitConnection {
    RabbitChannel primary;
    RabbitBlockNotice *block_head;
    RabbitBlockNotice *block_tail;
    int blocked;
    uint8_t block_reason[UINT8_MAX];
    amqp_connection_state_t connection;
    RabbitChannel *channels;
    unsigned int references;
    unsigned int maximum;
    RabbitFailure failure;
    char error[256];
};

struct RabbitDelivery {
    amqp_message_t content;
    RabbitDelivery *next;
    uint64_t tag;
    uint32_t remaining_messages;
    unsigned char exchange_length;
    unsigned char routing_key_length;
    char exchange[UINT8_MAX];
    char routing_key[UINT8_MAX];
    int redelivered;
    int found;
};

typedef struct {
    RabbitDelivery delivery;
    uint16_t reply_code;
    unsigned char reply_text_length;
    char reply_text[UINT8_MAX];
} RabbitReturnedMessage;

struct RabbitConsumer {
    RabbitChannel *channel;
    RabbitConsumer *next;
    RabbitDeliveryQueue deliveries;
    unsigned char tag_length;
    char tag[UINT8_MAX];
    int state;
    char error[256];
};

static RabbitDelivery *take_delivery(RabbitDeliveryQueue *queue)
{
    RabbitDelivery *delivery = queue->head;
    if (delivery) {
        queue->head = delivery->next;
        if (!queue->head) queue->tail = NULL;
        delivery->next = NULL;
    }
    return delivery;
}

static void clear_deliveries(RabbitDeliveryQueue *queue)
{
    RabbitDelivery *delivery;
    while ((delivery = take_delivery(queue))) xl_rabbit_dispose(delivery);
}

static void retire_consumer(RabbitConsumer *consumer, int state, const char *error)
{
    RabbitConsumer **slot = &consumer->channel->consumers;
    while (*slot != consumer) slot = &(*slot)->next;
    *slot = consumer->next;
    consumer->channel = NULL;
    consumer->next = NULL;
    consumer->state = state;
    if (error) snprintf(consumer->error, sizeof(consumer->error), "%s", error);
}

static void retire_consumers(RabbitChannel *channel, const char *error)
{
    if (channel->incoming) xl_rabbit_dispose(channel->incoming);
    channel->incoming = NULL;
    channel->receiving = NULL;
    while (channel->consumers) {
        retire_consumer(channel->consumers, XL_RABBIT_CONSUMER_CHANNEL_CLOSED, error);
    }
}

static void disconnect(RabbitConnection *client)
{
    if (!client->connection) return;
    for (RabbitChannel *channel = client->channels; channel; channel = channel->next) {
        retire_consumers(channel, client->error[0] ? client->error : "RabbitMQ connection is closed");
    }
    amqp_destroy_connection(client->connection);
    client->connection = NULL;
}

static void release_connection(RabbitConnection *client)
{
    if (--client->references != 0) return;
    while (client->block_head) {
        RabbitBlockNotice *notice = client->block_head;
        client->block_head = notice->next;
        free(notice);
    }
    free(client);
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
    retire_consumers(channel, channel->error[0] ? channel->error : "RabbitMQ channel is closed");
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

static void remember_close(RabbitFailure *failure, uint32_t method, uint16_t code, amqp_bytes_t text,
                           uint16_t class_id, uint16_t method_id)
{
    if (failure->response) return;
    failure->response = AMQP_RESPONSE_SERVER_EXCEPTION;
    failure->close_method = method;
    failure->reply_code = code;
    failure->failed_method = ((uint32_t)class_id << 16) | method_id;
    failure->length = (uint8_t)(text.len > UINT8_MAX ? UINT8_MAX : text.len);
    if (failure->length) memcpy(failure->text, text.bytes, failure->length);
}

API void xl_rabbit_failure_for(void *handle, int connection_only, int *response, int *library_error, unsigned int *close_method,
                          unsigned short *reply_code, unsigned int *failed_method, xbytesview *text)
{
    RabbitChannel *channel = handle;
    const RabbitFailure *failure = !connection_only && channel->failure.response ? &channel->failure : &channel->client->failure;
    *library_error = failure->library_error;
    *close_method = failure->close_method;
    *reply_code = failure->reply_code;
    *failed_method = failure->failed_method;
    *text = (xbytesview){failure->text, failure->length};
    *response = failure->response;
}

API void xl_rabbit_failure(void *handle, int *response, int *library_error, unsigned int *close_method,
                          unsigned short *reply_code, unsigned int *failed_method, xbytesview *text)
{
    xl_rabbit_failure_for(handle, 0, response, library_error, close_method, reply_code, failed_method, text);
}

static int transport_error(RabbitConnection *client, int status)
{
    if (!client->failure.response) {
        client->failure.response = AMQP_RESPONSE_LIBRARY_EXCEPTION;
        client->failure.library_error = status;
    }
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
        remember_close(&channel->failure, reply.reply.id, closed->reply_code, closed->reply_text,
                       closed->class_id, closed->method_id);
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
        remember_close(&client->failure, reply.reply.id, closed->reply_code, closed->reply_text,
                       closed->class_id, closed->method_id);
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

static int dispatch_message_frame(RabbitChannel *channel, const amqp_frame_t *frame);

/* The connection alarm can arrive while another channel awaits a reply
 * or is part way through a delivery. Copy the short string before releasing
 * channel zero's decoding pool. */
static int queue_block_notice(RabbitConnection *client, amqp_method_t method)
{
    int blocked = method.id == AMQP_CONNECTION_BLOCKED_METHOD;
    amqp_bytes_t reason = amqp_empty_bytes;
    if (blocked) {
        const amqp_connection_blocked_t *event = method.decoded;
        if (!event || event->reason.len > UINT8_MAX || (event->reason.len && !event->reason.bytes))
            return AMQP_STATUS_BAD_AMQP_DATA;
        reason = event->reason;
    }
    RabbitBlockNotice *notice = calloc(1, sizeof(*notice));
    if (!notice) return AMQP_STATUS_NO_MEMORY;
    notice->blocked = blocked;
    notice->length = reason.len;
    if (reason.len) memcpy(notice->reason, reason.bytes, reason.len);
    if (client->block_tail) client->block_tail->next = notice;
    else client->block_head = notice;
    client->block_tail = notice;
    client->blocked = blocked;
    return AMQP_STATUS_OK;
}

static int dispatch_frame(RabbitConnection *client, const amqp_frame_t *frame,
                          RabbitChannel *waiting, RabbitConfirmation *out)
{
    int is_method = frame->frame_type == AMQP_FRAME_METHOD;
    amqp_method_t method = is_method ? frame->payload.method : (amqp_method_t){0};
    amqp_rpc_reply_t close_reply = {.reply_type = AMQP_RESPONSE_SERVER_EXCEPTION, .reply = method};
    if (frame->channel == 0 && is_method &&
        (method.id == AMQP_CONNECTION_BLOCKED_METHOD || method.id == AMQP_CONNECTION_UNBLOCKED_METHOD)) {
        int status = queue_block_notice(client, method);
        if (status != AMQP_STATUS_OK) {
            transport_error(client, status);
            return -1;
        }
        amqp_maybe_release_buffers_on_channel(client->connection, 0);
        return 0;
    }
    if (frame->channel == 0 && is_method && method.id == AMQP_CONNECTION_CLOSE_METHOD) {
        handle_reply(client, NULL, close_reply, 0);
        return -1;
    }
    RabbitChannel *channel = *channel_slot(client, frame->channel);
    if (!channel || channel->number != frame->channel) {
        transport_error(client, AMQP_STATUS_UNEXPECTED_STATE);
        return -1;
    }
    if (is_method && method.id == AMQP_CHANNEL_CLOSE_METHOD) {
        handle_reply(client, channel, close_reply, 0);
        return client->connection ? 0 : -1;
    }
    if (!is_method || channel->incoming || method.id == AMQP_BASIC_DELIVER_METHOD || method.id == AMQP_BASIC_RETURN_METHOD ||
        method.id == AMQP_BASIC_CANCEL_METHOD) {
        int status = dispatch_message_frame(channel, frame);
        if (status != AMQP_STATUS_OK) {
            transport_error(client, status);
            return -1;
        }
        amqp_maybe_release_buffers_on_channel(client->connection, frame->channel);
        return 0;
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

static amqp_table_entry_t *find_property(const amqp_table_t *table, amqp_bytes_t name)
{
    amqp_table_entry_t target = {.key = name};
    for (int i = 0; i < table->num_entries; ++i) {
        amqp_table_entry_t *entry = &table->entries[i];
        if (entry->key.len == name.len && (!name.len || !amqp_table_entry_cmp(entry, &target))) return entry;
    }
    return NULL;
}

static int append_property(amqp_pool_t *pool, const amqp_table_t *input,
                           amqp_table_entry_t value, amqp_table_t *output)
{
    if (input->num_entries == INT_MAX) return AMQP_STATUS_INVALID_PARAMETER;
    size_t count = (size_t)input->num_entries;
    amqp_table_entry_t *entries = amqp_pool_alloc(pool, (count + 1) * sizeof(*entries));
    if (!entries) return AMQP_STATUS_NO_MEMORY;
    if (count) memcpy(entries, input->entries, count * sizeof(*entries));
    entries[count] = value;
    *output = (amqp_table_t){input->num_entries + 1, entries};
    return AMQP_STATUS_OK;
}

static int prepare_client_properties(void *field, amqp_pool_t *pool, amqp_table_t *out,
                                     amqp_table_entry_t *capabilities_entry)
{
    amqp_table_t requested;
    if (!xl_rabbit_field_table(field, &requested)) return AMQP_STATUS_INVALID_PARAMETER;
    if (!requested.num_entries) {
        *out = (amqp_table_t){1, capabilities_entry};
        return AMQP_STATUS_OK;
    }
    amqp_table_entry_t *capabilities = find_property(&requested, capabilities_entry->key);
    if (!capabilities) return append_property(pool, &requested, *capabilities_entry, out);
    if (capabilities->value.kind != AMQP_FIELD_KIND_TABLE) return AMQP_STATUS_INVALID_PARAMETER;
    amqp_table_t merged = capabilities->value.value.table;
    amqp_table_t defaults = capabilities_entry->value.value.table;
    int changed = 0;
    for (int i = 0; i < defaults.num_entries; ++i) {
        amqp_table_entry_t *entry = find_property(&merged, defaults.entries[i].key);
        if (entry) {
            if (entry->value.kind != AMQP_FIELD_KIND_BOOLEAN) return AMQP_STATUS_INVALID_PARAMETER;
            continue;
        }
        amqp_table_t extended;
        int status = append_property(pool, &merged, defaults.entries[i], &extended);
        if (status != AMQP_STATUS_OK) return status;
        merged = extended;
        changed = 1;
    }
    if (!changed) {
        *out = requested;
        return AMQP_STATUS_OK;
    }
    size_t length = (size_t)requested.num_entries * sizeof(*requested.entries);
    amqp_table_entry_t *entries = amqp_pool_alloc(pool, length);
    if (!entries) return AMQP_STATUS_NO_MEMORY;
    memcpy(entries, requested.entries, length);
    entries[capabilities - requested.entries].value.value.table = merged;
    *out = (amqp_table_t){requested.num_entries, entries};
    return AMQP_STATUS_OK;
}

static amqp_rpc_reply_t login(RabbitConnection *client, const char *vhost, const char *user, const char *password,
                              const xl_rabbit_connection_options *options, int mechanism, const char *identity,
                              void *client_properties)
{
    amqp_table_entry_t defaults[] = {
        {.key = amqp_cstring_bytes("consumer_cancel_notify"),
         .value = {.kind = AMQP_FIELD_KIND_BOOLEAN, .value.boolean = 1}},
        {.key = amqp_cstring_bytes("connection.blocked"),
         .value = {.kind = AMQP_FIELD_KIND_BOOLEAN, .value.boolean = 1}},
    };
    amqp_table_entry_t capabilities = {
        .key = amqp_cstring_bytes("capabilities"),
        .value = {.kind = AMQP_FIELD_KIND_TABLE, .value.table = {2, defaults}},
    };
    amqp_pool_t pool;
    init_amqp_pool(&pool, 4096);
    amqp_table_t properties;
    int status = prepare_client_properties(client_properties, &pool, &properties, &capabilities);
    amqp_rpc_reply_t reply = {.reply_type = AMQP_RESPONSE_LIBRARY_EXCEPTION, .library_error = status};
    if (status == AMQP_STATUS_OK) {
        if (mechanism == AMQP_SASL_METHOD_EXTERNAL) {
            reply = amqp_login_with_properties(client->connection, vhost, options->channel_max, options->frame_max,
                                               options->heartbeat, &properties, AMQP_SASL_METHOD_EXTERNAL, identity);
        } else {
            reply = amqp_login_with_properties(client->connection, vhost, options->channel_max, options->frame_max,
                                               options->heartbeat, &properties, AMQP_SASL_METHOD_PLAIN, user, password);
        }
    }
    empty_amqp_pool(&pool);
    return reply;
}

static int connection_setup_error(RabbitConnection *client, const char *operation, int status)
{
    snprintf(client->error, sizeof(client->error), "RabbitMQ %s: %s", operation, amqp_error_string2(status));
    disconnect(client);
    return 0;
}

API int xl_rabbit_tls_supported(void)
{
#ifdef XL_RABBITMQ_TLS
    return 1;
#else
    return 0;
#endif
}

/* These deprecated entry points are no-ops in the pinned SDK. Keep them
 * available for clients migrating explicit TLS setup and teardown. */
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
API int xl_rabbit_tls_auto_init(int enable)
{
#ifdef XL_RABBITMQ_TLS
    amqp_set_initialize_ssl_library(enable != 0);
    return AMQP_STATUS_OK;
#else
    (void)enable;
    return AMQP_STATUS_SSL_UNIMPLEMENTED;
#endif
}

API int xl_rabbit_tls_initialize(void)
{
#ifdef XL_RABBITMQ_TLS
    return amqp_initialize_ssl_library();
#else
    return AMQP_STATUS_SSL_UNIMPLEMENTED;
#endif
}

API int xl_rabbit_tls_uninitialize(void)
{
#ifdef XL_RABBITMQ_TLS
    return amqp_uninitialize_ssl_library();
#else
    return AMQP_STATUS_SSL_UNIMPLEMENTED;
#endif
}
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

API int xl_rabbit_tls_engine(const char *name)
{
#ifdef XL_RABBITMQ_TLS
    return xl_rabbit_select_engine(name && *name ? name : NULL);
#else
    (void)name;
    return AMQP_STATUS_SSL_UNIMPLEMENTED;
#endif
}

static amqp_socket_t *make_socket(RabbitConnection *client, const xl_rabbit_tls_options *tls,
                                 const char *key, size_t key_length, const char *engine_key)
{
    amqp_socket_t *socket = NULL;
    if (engine_key && (!tls || !tls->enabled)) {
        connection_setup_error(client, "TLS engine key", AMQP_STATUS_INVALID_PARAMETER);
        return NULL;
    }
    if (!tls || !tls->enabled) {
        socket = amqp_tcp_socket_new(client->connection);
        if (!socket) transport_error(client, AMQP_STATUS_NO_MEMORY);
        return socket;
    }
#ifdef XL_RABBITMQ_TLS
    socket = amqp_ssl_socket_new(client->connection);
    if (!socket) {
        connection_setup_error(client, "TLS socket", AMQP_STATUS_SSL_ERROR);
        return NULL;
    }
    const char *operation;
    int status = xl_rabbit_configure_tls_ex(socket, tls, key, key_length, engine_key, &operation);
    if (status == AMQP_STATUS_OK) return socket;
    connection_setup_error(client, operation, status);
#else
    (void)key;
    (void)key_length;
    connection_setup_error(client, "TLS socket", AMQP_STATUS_SSL_UNIMPLEMENTED);
#endif
    return NULL;
}

static struct timeval timeout_value(int milliseconds)
{
    return (struct timeval){milliseconds / 1000, (milliseconds % 1000) * 1000};
}

static RabbitChannel *new_primary(void)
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
    return primary;
}

static int configure_timeouts(RabbitConnection *client, const xl_rabbit_connection_options *options,
                              int configure_handshake)
{
    struct timeval timeout = timeout_value(options->rpc_timeout_ms);
    int rc = amqp_set_rpc_timeout(client->connection, options->rpc_timeout_ms < 0 ? NULL : &timeout);
    if (rc != AMQP_STATUS_OK) {
        transport_error(client, rc);
        return 0;
    }
    if (configure_handshake) {
        timeout = timeout_value(options->handshake_timeout_ms);
        rc = amqp_set_handshake_timeout(client->connection, options->handshake_timeout_ms < 0 ? NULL : &timeout);
        if (rc != AMQP_STATUS_OK) {
            connection_setup_error(client, "AMQP handshake timeout", rc);
            return 0;
        }
    }
    return 1;
}

static int start_primary(RabbitChannel *primary)
{
    RabbitConnection *client = primary->client;
    int maximum = amqp_get_channel_max(client->connection);
    client->maximum = maximum > 0 ? (unsigned int)maximum : UINT16_MAX;
    return open_channel(primary);
}

/* Allocate the TCP owner before opening a descriptor. No fallible work is
 * permitted between obtaining an unowned socket and handing it to the SDK. */
API void *xl_rabbit_tcp_open(const char *host, int port, int timeout_ms)
{
    RabbitChannel *primary = new_primary();
    if (!primary || !primary->client->connection) return primary;
    RabbitConnection *client = primary->client;
    amqp_socket_t *socket = make_socket(client, NULL, NULL, 0, NULL);
    if (!socket) return primary;
    if (timeout_ms < 0) {
        int fd = amqp_open_socket(host, port);
        if (fd < 0) transport_error(client, fd);
        else amqp_tcp_socket_set_sockfd(socket, fd);
    } else {
        struct timeval timeout = timeout_value(timeout_ms);
        int rc = amqp_socket_open_noblock(socket, host, port, &timeout);
        if (rc != AMQP_STATUS_OK) transport_error(client, rc);
    }
    return primary;
}

/* Require a connected IP stream with TCP options. Merely being a valid
 * descriptor is insufficient: pipes, UDP and listeners cannot speak AMQP. */
static int is_connected_tcp(int fd)
{
    if (fd < 0) return 0;
    struct sockaddr_storage peer;
    int type, delay;
#ifdef _WIN32
    int length = sizeof(peer);
#else
    socklen_t length = sizeof(peer);
#endif
    if (getpeername(fd, (struct sockaddr *)&peer, &length) != 0 ||
        (peer.ss_family != AF_INET && peer.ss_family != AF_INET6)) return 0;
    length = sizeof(type);
    if (getsockopt(fd, SOL_SOCKET, SO_TYPE, (char *)&type, &length) != 0 || type != SOCK_STREAM)
        return 0;
    length = sizeof(delay);
    return getsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (char *)&delay, &length) == 0;
}

/* A duplicate shares the stream and its nonblocking mode with the caller.
 * Configure that mode last so failures leave the original socket usable. */
static int prepare_tcp_descriptor(int fd, int take_ownership)
{
#ifdef _WIN32
    SOCKET handle = (SOCKET)fd;
    if (!take_ownership) {
        WSAPROTOCOL_INFOW info;
        if (WSADuplicateSocketW(handle, GetCurrentProcessId(), &info) != 0) return -1;
        handle = WSASocketW(FROM_PROTOCOL_INFO, FROM_PROTOCOL_INFO, FROM_PROTOCOL_INFO,
                            &info, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
        if (handle == INVALID_SOCKET) return -1;
        if (handle > INT_MAX) {
            closesocket(handle);
            return -1;
        }
    }
    u_long on = 1;
    if (ioctlsocket(handle, FIONBIO, &on) != 0) {
        if (!take_ownership) closesocket(handle);
        return -1;
    }
    return (int)handle;
#else
    int flags = fcntl(fd, F_GETFL);
    if (flags == -1) return -1;
    int old = 0;
    if (take_ownership) {
        old = fcntl(fd, F_GETFD);
        if (old == -1 || fcntl(fd, F_SETFD, old | FD_CLOEXEC) == -1) return -1;
    } else {
#ifdef F_DUPFD_CLOEXEC
        fd = fcntl(fd, F_DUPFD_CLOEXEC, 0);
        if (fd == -1) return -1;
#else
        fd = dup(fd);
        if (fd == -1) return -1;
        if (fcntl(fd, F_SETFD, FD_CLOEXEC) == -1) {
            close(fd);
            return -1;
        }
#endif
    }
    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        if (take_ownership) (void)fcntl(fd, F_SETFD, old);
        else close(fd);
        return -1;
    }
    return fd;
#endif
}

API void *xl_rabbit_tcp_from_descriptor(int descriptor, int take_ownership)
{
    RabbitChannel *primary = new_primary();
    if (!primary || !primary->client->connection) return primary;
    RabbitConnection *client = primary->client;
    if (!is_connected_tcp(descriptor)) {
        connection_setup_error(client, "connected TCP descriptor", AMQP_STATUS_INVALID_PARAMETER);
        return primary;
    }
    amqp_socket_t *socket = make_socket(client, NULL, NULL, 0, NULL);
    if (!socket) return primary;
    int fd = prepare_tcp_descriptor(descriptor, take_ownership);
    if (fd == -1) transport_error(client, AMQP_STATUS_SOCKET_ERROR);
    else amqp_tcp_socket_set_sockfd(socket, fd);
    return primary;
}

API int xl_rabbit_tcp_header(void *handle)
{
    RabbitChannel *primary = handle;
    RabbitConnection *client = primary->client;
    int status = amqp_send_header(client->connection);
    if (status != AMQP_STATUS_OK) return transport_error(client, status);
    return 1;
}

API int xl_rabbit_tcp_login(void *handle, const char *vhost, const char *user, const char *password,
                            int handshake_ms, int rpc_ms, int channel_max, int frame_max, int heartbeat)
{
    RabbitChannel *primary = handle;
    RabbitConnection *client = primary->client;
    xl_rabbit_connection_options options = {
        .handshake_timeout_ms = handshake_ms, .rpc_timeout_ms = rpc_ms,
    };
    if (!configure_timeouts(client, &options, 1)) return 0;
    amqp_rpc_reply_t reply = amqp_login(client->connection, vhost, channel_max, frame_max, heartbeat,
                                         AMQP_SASL_METHOD_PLAIN, user, password);
    return report(client, NULL, reply) && start_primary(primary);
}

static void *open_connection(const char *host, int port, const char *user, const char *password,
                             const char *vhost, const xl_rabbit_connection_options *options, int mechanism,
                             const char *identity, void *client_properties, const xl_rabbit_tls_options *tls,
                             const char *key, size_t key_length, const char *engine_key, int configure_handshake)
{
    RabbitChannel *primary = new_primary();
    if (!primary || !primary->client->connection) return primary;
    RabbitConnection *client = primary->client;
    if (mechanism != AMQP_SASL_METHOD_PLAIN &&
        (mechanism != AMQP_SASL_METHOD_EXTERNAL || !tls || !tls->enabled)) {
        connection_setup_error(client, "SASL mechanism", AMQP_STATUS_INVALID_PARAMETER);
        return primary;
    }
    amqp_socket_t *socket = make_socket(client, tls, key, key_length, engine_key);
    if (!socket) return primary;
    struct timeval timeout = timeout_value(options->socket_timeout_ms);
    int rc = options->socket_timeout_ms < 0 ? amqp_socket_open(socket, host, port) :
             amqp_socket_open_noblock(socket, host, port, &timeout);
    if (rc != AMQP_STATUS_OK) {
        if (tls && tls->enabled) connection_setup_error(client, "TLS socket handshake", rc);
        else transport_error(client, rc);
        return primary;
    }
    if (!configure_timeouts(client, options, configure_handshake)) return primary;
    if (!report(client, NULL, login(client, vhost, user, password, options, mechanism, identity, client_properties))) {
        return primary;
    }
    start_primary(primary);
    return primary;
}

API void *xl_rabbit_open(const char *host, int port, const char *user, const char *password,
                         const char *vhost, int timeout_ms)
{
    xl_rabbit_connection_options options = {
        .socket_timeout_ms = timeout_ms, .rpc_timeout_ms = timeout_ms, .frame_max = 131072,
    };
    return open_connection(host, port, user, password, vhost, &options, AMQP_SASL_METHOD_PLAIN,
                           NULL, NULL, NULL, NULL, 0, NULL, 0);
}

API void *xl_rabbit_open_configured(const char *host, int port, const char *user, const char *password,
                                   const char *vhost, const xl_rabbit_connection_options *options, int mechanism,
                                   const char *identity, void *client_properties, const xl_rabbit_tls_options *tls,
                                   const char *key, size_t key_length)
{
    if (!options) return NULL;
    return open_connection(host, port, user, password, vhost, options, mechanism, identity,
                           client_properties, tls, key, key_length, NULL, 1);
}

API void *xl_rabbit_open_configured_v2(const char *host, int port, const char *user, const char *password,
                                  const char *vhost, const xl_rabbit_connection_options *options, int mechanism,
                                  const char *identity, void *client_properties, const xl_rabbit_tls_options *tls,
                                  const char *key, size_t key_length, const char *engine_key)
{
    if (!options) return NULL;
    return open_connection(host, port, user, password, vhost, options, mechanism, identity,
                           client_properties, tls, key, key_length,
                           engine_key && *engine_key ? engine_key : NULL, 1);
}

API void xl_rabbit_connection_limits(void *handle, int *channel_max, int *frame_max, int *heartbeat)
{
    amqp_connection_state_t connection = ((RabbitChannel *)handle)->client->connection;
    *channel_max = amqp_get_channel_max(connection);
    *frame_max = amqp_get_frame_max(connection);
    *heartbeat = amqp_get_heartbeat(connection);
}

API int xl_rabbit_connection_properties(void *handle, int server, void **out)
{
    amqp_connection_state_t connection = ((RabbitChannel *)handle)->client->connection;
    amqp_table_t *table = server ? amqp_get_server_properties(connection) : amqp_get_client_properties(connection);
    return xl_rabbit_field_snapshot_table(table, out);
}

static int timeout_milliseconds(const struct timeval *timeout)
{
    return timeout ? (int)((int64_t)timeout->tv_sec * 1000 + timeout->tv_usec / 1000) : -1;
}

API void xl_rabbit_connection_timeouts(void *handle, int *handshake_ms, int *rpc_ms)
{
    amqp_connection_state_t connection = ((RabbitChannel *)handle)->client->connection;
    *handshake_ms = timeout_milliseconds(amqp_get_handshake_timeout(connection));
    *rpc_ms = timeout_milliseconds(amqp_get_rpc_timeout(connection));
}

API int xl_rabbit_set_rpc_timeout(void *handle, int milliseconds)
{
    RabbitChannel *channel = handle;
    struct timeval timeout = timeout_value(milliseconds);
    return amqp_set_rpc_timeout(channel->client->connection, milliseconds < 0 ? NULL : &timeout);
}

API int xl_rabbit_update_secret(void *handle, const char *data, size_t length, const char *reason)
{
    RabbitConnection *client = ((RabbitChannel *)handle)->client;
    if (!client->connection) return 0;
    size_t why = strlen(reason);
    /* Method frames cannot be split. Header + end, method id and both string prefixes. */
    const size_t overhead = 8 + 4 + 4 + 1;
    size_t limit = (size_t)amqp_get_frame_max(client->connection);
    if (why > 255 || limit < overhead + why || length > limit - overhead - why) return -1;
    if (!drain_pending(client)) return 0;
    amqp_bytes_t secret = {length, (void *)(length ? data : "")};
    amqp_maybe_release_buffers(client->connection);
    amqp_connection_update_secret(client->connection, 0, secret, amqp_cstring_bytes(reason));
    if (!report(client, NULL, amqp_get_rpc_reply(client->connection))) return 0;
    return drain_pending(client);
}

API void *xl_rabbit_protocol_native(void *handle)
{
    return ((RabbitChannel *)handle)->client->connection;
}

API int xl_rabbit_connection_socket(void *handle)
{
    amqp_connection_state_t connection = ((RabbitChannel *)handle)->client->connection;
    return amqp_get_sockfd(connection);
}

API int xl_rabbit_shutdown(void *handle, unsigned short reply_code)
{
    RabbitConnection *client = ((RabbitChannel *)handle)->client;
    if (!client->connection) return 1;
    if (!drain_pending(client)) return 0;
    int closed = report(client, NULL, amqp_connection_close(client->connection, reply_code));
    if (closed) closed = drain_pending(client);
    disconnect(client);
    return closed;
}

API void xl_rabbit_close(void *handle)
{
    RabbitChannel *primary = handle;
    if (!primary) return;
    RabbitConnection *client = primary->client;
    disconnect(client);
    detach(primary);
    clear_confirmations(primary);
    clear_deliveries(&primary->returns);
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
    clear_deliveries(&channel->returns);
    RabbitConnection *client = channel->client;
    free(channel);
    release_connection(client);
}

static int local_error(RabbitChannel *channel, const char *message)
{
    snprintf(channel->error, sizeof(channel->error), "%s", message);
    return 0;
}

API int xl_rabbit_channel_flow(void *handle, int active)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    amqp_maybe_release_buffers(client->connection);
    amqp_channel_flow_ok_t *reply = amqp_channel_flow(client->connection, channel->number, active);
    if (!report(client, channel, amqp_get_rpc_reply(client->connection))) return -1;
    if (!reply) {
        local_error(channel, "Missing RabbitMQ channel.flow-ok");
        return -1;
    }
    return !!reply->active;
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

API int xl_rabbit_confirm_clock(uint64_t *ticks)
{
    *ticks = 0;
    return monotonic_ms(ticks);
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
#define PROPERTY_TEXT_FIELDS(X) \
    X(content_type, AMQP_BASIC_CONTENT_TYPE_FLAG) \
    X(content_encoding, AMQP_BASIC_CONTENT_ENCODING_FLAG) \
    X(correlation_id, AMQP_BASIC_CORRELATION_ID_FLAG) \
    X(reply_to, AMQP_BASIC_REPLY_TO_FLAG) \
    X(expiration, AMQP_BASIC_EXPIRATION_FLAG) \
    X(message_id, AMQP_BASIC_MESSAGE_ID_FLAG) \
    X(type, AMQP_BASIC_TYPE_FLAG) \
    X(user_id, AMQP_BASIC_USER_ID_FLAG) \
    X(app_id, AMQP_BASIC_APP_ID_FLAG) \
    X(cluster_id, AMQP_BASIC_CLUSTER_ID_FLAG)

static int copy_delivery_route(RabbitDelivery *delivery, amqp_bytes_t exchange, amqp_bytes_t routing_key)
{
    if (exchange.len > sizeof(delivery->exchange) || routing_key.len > sizeof(delivery->routing_key)) return 0;
    delivery->exchange_length = (unsigned char)exchange.len;
    delivery->routing_key_length = (unsigned char)routing_key.len;
    if (exchange.len) memcpy(delivery->exchange, exchange.bytes, exchange.len);
    if (routing_key.len) memcpy(delivery->routing_key, routing_key.bytes, routing_key.len);
    return 1;
}

static RabbitConsumer *find_consumer(const RabbitChannel *channel, amqp_bytes_t tag)
{
    for (RabbitConsumer *consumer = channel->consumers; consumer; consumer = consumer->next) {
        if (consumer->tag_length == tag.len && (!tag.len || !memcmp(consumer->tag, tag.bytes, tag.len))) {
            return consumer;
        }
    }
    return NULL;
}

static int begin_delivery(RabbitChannel *channel, const amqp_basic_deliver_t *method)
{
    RabbitConsumer *consumer = find_consumer(channel, method->consumer_tag);
    if (!consumer) return AMQP_STATUS_UNEXPECTED_STATE;
    RabbitDelivery *delivery = calloc(1, sizeof(*delivery));
    if (!delivery) return AMQP_STATUS_NO_MEMORY;
    if (!copy_delivery_route(delivery, method->exchange, method->routing_key)) {
        free(delivery);
        return AMQP_STATUS_BAD_AMQP_DATA;
    }
    delivery->tag = method->delivery_tag;
    delivery->redelivered = method->redelivered;
    channel->incoming = delivery;
    channel->receiving = consumer;
    channel->received = 0;
    return AMQP_STATUS_OK;
}

static int begin_return(RabbitChannel *channel, const amqp_basic_return_t *method)
{
    RabbitReturnedMessage *message = calloc(1, sizeof(*message));
    if (!message) return AMQP_STATUS_NO_MEMORY;
    if (method->reply_text.len > sizeof(message->reply_text) ||
        !copy_delivery_route(&message->delivery, method->exchange, method->routing_key)) {
        free(message);
        return AMQP_STATUS_BAD_AMQP_DATA;
    }
    message->reply_code = method->reply_code;
    message->reply_text_length = (unsigned char)method->reply_text.len;
    if (method->reply_text.len) memcpy(message->reply_text, method->reply_text.bytes, method->reply_text.len);
    channel->incoming = &message->delivery;
    channel->received = 0;
    return AMQP_STATUS_OK;
}

static int copy_message_properties(amqp_message_t *message, const amqp_basic_properties_t *source)
{
    amqp_basic_properties_t *properties = &message->properties;
    properties->_flags = source->_flags;
    if (source->_flags & AMQP_BASIC_DELIVERY_MODE_FLAG) properties->delivery_mode = source->delivery_mode;
    if (source->_flags & AMQP_BASIC_PRIORITY_FLAG) properties->priority = source->priority;
    if (source->_flags & AMQP_BASIC_TIMESTAMP_FLAG) properties->timestamp = source->timestamp;
#define COPY_TEXT(NAME, FLAG)                                                   \
    if (source->_flags & FLAG) {                                                \
        properties->NAME = amqp_empty_bytes;                                    \
        if (source->NAME.len) {                                                 \
            amqp_pool_alloc_bytes(&message->pool, source->NAME.len, &properties->NAME); \
            if (!properties->NAME.bytes) return AMQP_STATUS_NO_MEMORY;          \
            memcpy(properties->NAME.bytes, source->NAME.bytes, source->NAME.len); \
        }                                                                       \
    }
    PROPERTY_TEXT_FIELDS(COPY_TEXT)
#undef COPY_TEXT
    if (source->_flags & AMQP_BASIC_HEADERS_FLAG) {
        return amqp_table_clone(&source->headers, &properties->headers, &message->pool);
    }
    return AMQP_STATUS_OK;
}

static void finish_message(RabbitChannel *channel)
{
    RabbitDeliveryQueue *queue = channel->receiving ? &channel->receiving->deliveries : &channel->returns;
    RabbitDelivery *delivery = channel->incoming;
    if (queue->tail) queue->tail->next = delivery;
    else queue->head = delivery;
    queue->tail = delivery;
    channel->incoming = NULL;
    channel->receiving = NULL;
}

static int dispatch_message_frame(RabbitChannel *channel, const amqp_frame_t *frame)
{
    RabbitDelivery *delivery = channel->incoming;
    if (frame->frame_type == AMQP_FRAME_METHOD) {
        if (delivery) return AMQP_STATUS_UNEXPECTED_STATE;
        if (frame->payload.method.id == AMQP_BASIC_DELIVER_METHOD) {
            return begin_delivery(channel, frame->payload.method.decoded);
        }
        if (frame->payload.method.id == AMQP_BASIC_RETURN_METHOD) {
            return begin_return(channel, frame->payload.method.decoded);
        }
        if (frame->payload.method.id == AMQP_BASIC_CANCEL_METHOD) {
            const amqp_basic_cancel_t *cancel = frame->payload.method.decoded;
            RabbitConsumer *consumer = find_consumer(channel, cancel->consumer_tag);
            if (consumer) retire_consumer(consumer, XL_RABBIT_CONSUMER_BROKER_CANCELLED, NULL);
            if (cancel->nowait) return AMQP_STATUS_OK;
            amqp_basic_cancel_ok_t acknowledged = {.consumer_tag = cancel->consumer_tag};
            return amqp_send_method(channel->client->connection, channel->number,
                                    AMQP_BASIC_CANCEL_OK_METHOD, &acknowledged);
        }
        return AMQP_STATUS_UNEXPECTED_STATE;
    }
    if (!delivery) return AMQP_STATUS_UNEXPECTED_STATE;

    /* A deadline may expire between frames. The channel keeps only its own copied data. */
    amqp_message_t *message = &delivery->content;
    if (frame->frame_type == AMQP_FRAME_HEADER && !delivery->found) {
        if (frame->payload.properties.class_id != AMQP_BASIC_CLASS) return AMQP_STATUS_BAD_AMQP_DATA;
        uint64_t size = frame->payload.properties.body_size;
        if (size > SIZE_MAX) return AMQP_STATUS_NO_MEMORY;
        init_amqp_pool(&message->pool, 4096);
        delivery->found = 1;
        int status = copy_message_properties(message, frame->payload.properties.decoded);
        if (status != AMQP_STATUS_OK) return status;
        if (size) {
            message->body = amqp_bytes_malloc((size_t)size);
            if (!message->body.bytes) return AMQP_STATUS_NO_MEMORY;
        }
    } else if (frame->frame_type == AMQP_FRAME_BODY && delivery->found) {
        amqp_bytes_t fragment = frame->payload.body_fragment;
        if (!fragment.len || fragment.len > message->body.len - channel->received) return AMQP_STATUS_BAD_AMQP_DATA;
        memcpy((char *)message->body.bytes + channel->received, fragment.bytes, fragment.len);
        channel->received += fragment.len;
    } else {
        return AMQP_STATUS_UNEXPECTED_STATE;
    }
    if (channel->received == message->body.len) finish_message(channel);
    return AMQP_STATUS_OK;
}

API int xl_rabbit_qos(void *handle, unsigned int prefetch_size, unsigned short prefetch_count, int global)
{
    RabbitChannel *channel = handle;
    if (!xl_rabbit_ready(channel)) return 0;
    RabbitConnection *client = channel->client;
    amqp_basic_qos(client->connection, channel->number, prefetch_size, prefetch_count, global);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}

API void *xl_rabbit_consume(void *handle, const char *queue, const char *tag, int no_local,
                           int no_ack, int exclusive, void *arguments)
{
    RabbitChannel *channel = handle;
    if (!xl_rabbit_ready(channel)) return NULL;
    amqp_table_t table;
    if (!xl_rabbit_field_table(arguments, &table)) {
        local_error(channel, "RabbitMQ consumer arguments must be a complete field table");
        return NULL;
    }
    amqp_bytes_t requested = amqp_cstring_bytes(tag);
    if (requested.len && find_consumer(channel, requested)) {
        local_error(channel, "RabbitMQ consumer tag is already active on this channel");
        return NULL;
    }
    RabbitConsumer *consumer = calloc(1, sizeof(*consumer));
    if (!consumer) {
        local_error(channel, "Unable to allocate RabbitMQ consumer");
        return NULL;
    }
    RabbitConnection *client = channel->client;
    amqp_basic_consume_ok_t *result =
        amqp_basic_consume(client->connection, channel->number, amqp_cstring_bytes(queue),
                           requested, no_local, no_ack, exclusive, table);
    if (!report(client, channel, amqp_get_rpc_reply(client->connection))) {
        free(consumer);
        return NULL;
    }
    if (!result || !result->consumer_tag.len || result->consumer_tag.len > sizeof(consumer->tag) ||
        find_consumer(channel, result->consumer_tag)) {
        free(consumer);
        transport_error(client, AMQP_STATUS_BAD_AMQP_DATA);
        return NULL;
    }
    consumer->tag_length = (unsigned char)result->consumer_tag.len;
    memcpy(consumer->tag, result->consumer_tag.bytes, consumer->tag_length);
    consumer->channel = channel;
    consumer->next = channel->consumers;
    channel->consumers = consumer;
    amqp_maybe_release_buffers_on_channel(client->connection, channel->number);
    return consumer;
}

API void xl_rabbit_consumer_tag(void *handle, xstrview *tag)
{
    const RabbitConsumer *consumer = handle;
    *tag = (xstrview){consumer->tag, consumer->tag_length};
}

API int xl_rabbit_consumer_state(void *handle)
{
    const RabbitConsumer *consumer = handle;
    return consumer->state;
}

API const char *xl_rabbit_consumer_error(void *handle)
{
    const RabbitConsumer *consumer = handle;
    return consumer->error;
}

static int pump_message_frame(RabbitConnection *client, int wait_ms)
{
    struct timeval timeout = {wait_ms / 1000, (wait_ms % 1000) * 1000};
    amqp_frame_t frame;
    int status = amqp_simple_wait_frame_noblock(client->connection, &frame, &timeout);
    if (status == AMQP_STATUS_TIMEOUT) return 0;
    if (status != AMQP_STATUS_OK) {
        transport_error(client, status);
        return -1;
    }
    return dispatch_frame(client, &frame, NULL, NULL) < 0 ? -1 : 1;
}

static const char message_clock_error[] = "Unable to read the RabbitMQ message clock";

/* Return how long a following read can wait, or -1 on expiry and -2 on clock failure. */
static int message_wait(RabbitConnection *client, uint64_t start, int timeout_ms)
{
    uint64_t now;
    if (!monotonic_ms(&now)) return -2;
    uint64_t elapsed = now - start;
    if (!timeout_ms) {
        return !elapsed && (amqp_frames_enqueued(client->connection) || amqp_data_in_buffer(client->connection))
            ? 0 : -1;
    }
    return elapsed < (uint64_t)timeout_ms ? timeout_ms - (int)elapsed : -1;
}

API int xl_rabbit_is_blocked(void *handle)
{
    RabbitConnection *client = ((RabbitChannel *)handle)->client;
    return client->connection ? client->blocked : -1;
}

static int poll_block(void *handle, int timeout_ms, int *blocked, xbytesview *reason)
{
    RabbitConnection *client = ((RabbitChannel *)handle)->client;
    *blocked = 0;
    *reason = (xbytesview){client->block_reason, 0};
    if (timeout_ms < 0) return -1;
    if (!client->block_head) {
        uint64_t start;
        if (!client->connection) return -1;
        if (!monotonic_ms(&start)) return -2;
        int remaining = timeout_ms;
        for (;;) {
            int status = pump_message_frame(client, remaining);
            if (status <= 0) return status;
            if (client->block_head) break;
            remaining = message_wait(client, start, timeout_ms);
            if (remaining == -2) return -2;
            if (remaining < 0) return 0;
        }
    }
    RabbitBlockNotice *notice = client->block_head;
    client->block_head = notice->next;
    if (!client->block_head) client->block_tail = NULL;
    *blocked = notice->blocked;
    if (notice->length) memcpy(client->block_reason, notice->reason, notice->length);
    *reason = (xbytesview){client->block_reason, notice->length};
    free(notice);
    return 1;
}

API void xl_rabbit_poll_block(void *handle, int timeout_ms, int *status, int *blocked, xbytesview *reason)
{
    *status = poll_block(handle, timeout_ms, blocked, reason);
}

API int xl_rabbit_consumer_poll(void *handle, int timeout_ms, void **out)
{
    RabbitConsumer *consumer = handle;
    *out = NULL;
    if (timeout_ms < 0) {
        snprintf(consumer->error, sizeof(consumer->error), "%s", "RabbitMQ consumer timeout must be nonnegative");
        return -1;
    }
    uint64_t start;
    if (!monotonic_ms(&start)) {
        snprintf(consumer->error, sizeof(consumer->error), "%s", message_clock_error);
        return -1;
    }
    int remaining = timeout_ms;
    for (;;) {
        *out = take_delivery(&consumer->deliveries);
        if (*out) return 1;
        if (!consumer->channel) return consumer->state == XL_RABBIT_CONSUMER_CHANNEL_CLOSED ? -1 : 0;

        RabbitConnection *client = consumer->channel->client;
        int pumped = pump_message_frame(client, remaining);
        if (pumped <= 0) return pumped;
        if (!consumer->channel || consumer->deliveries.head) continue;
        remaining = message_wait(client, start, timeout_ms);
        if (remaining == -2) {
            snprintf(consumer->error, sizeof(consumer->error), "%s", message_clock_error);
            return -1;
        }
        if (remaining < 0) return 0;
    }
}

API int xl_rabbit_consumer_cancel(void *handle)
{
    RabbitConsumer *consumer = handle;
    if (!consumer->channel) return 1;
    RabbitChannel *channel = consumer->channel;
    RabbitConnection *client = channel->client;
    if (!drain_pending(client)) return 0;
    if (!consumer->channel) return consumer->state != XL_RABBIT_CONSUMER_CHANNEL_CLOSED;

    amqp_bytes_t tag = {consumer->tag_length, consumer->tag};
    amqp_basic_cancel_ok_t *cancelled = amqp_basic_cancel(client->connection, channel->number, tag);
    if (!report(client, channel, amqp_get_rpc_reply(client->connection))) return 0;
    if (!cancelled || cancelled->consumer_tag.len != tag.len ||
        memcmp(cancelled->consumer_tag.bytes, tag.bytes, tag.len)) {
        return transport_error(client, AMQP_STATUS_BAD_AMQP_DATA);
    }
    if (!drain_pending(client)) return 0;
    if (consumer->channel) {
        if (channel->receiving == consumer) return transport_error(client, AMQP_STATUS_UNEXPECTED_STATE);
        retire_consumer(consumer, XL_RABBIT_CONSUMER_CANCELLED, NULL);
    }
    return consumer->state != XL_RABBIT_CONSUMER_CHANNEL_CLOSED;
}

API void xl_rabbit_consumer_free(void *handle)
{
    RabbitConsumer *consumer = handle;
    if (!consumer) return;
    xl_rabbit_consumer_cancel(consumer);
    clear_deliveries(&consumer->deliveries);
    free(consumer);
}

API int xl_rabbit_poll_return(void *handle, int timeout_ms, void **out)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    *out = NULL;
    if (timeout_ms < 0) {
        local_error(channel, "RabbitMQ return timeout must be nonnegative");
        return -1;
    }
    uint64_t start;
    if (!monotonic_ms(&start)) {
        local_error(channel, message_clock_error);
        return -1;
    }
    int remaining = timeout_ms;
    for (;;) {
        *out = take_delivery(&channel->returns);
        if (*out) return 1;
        if (!channel->open || !client->connection) return -1;
        channel->error[0] = '\0';
        int pumped = pump_message_frame(client, remaining);
        if (pumped <= 0) return pumped;
        if (!channel->open || channel->returns.head) continue;
        remaining = message_wait(client, start, timeout_ms);
        if (remaining == -2) {
            local_error(channel, message_clock_error);
            return -1;
        }
        if (remaining < 0) return 0;
    }
}

API void xl_rabbit_return_details(void *handle, unsigned short *reply_code, xstrview *reply_text,
                                xstrview *exchange, xstrview *routing_key)
{
    const RabbitReturnedMessage *message = handle;
    const RabbitDelivery *delivery = &message->delivery;
    *reply_code = message->reply_code;
    *reply_text = (xstrview){message->reply_text, message->reply_text_length};
    *exchange = (xstrview){delivery->exchange, delivery->exchange_length};
    *routing_key = (xstrview){delivery->routing_key, delivery->routing_key_length};
}

API int xl_rabbit_recover(void *handle, int requeue)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    amqp_basic_recover(client->connection, channel->number, requeue);
    return report(client, channel, amqp_get_rpc_reply(client->connection));
}

API int xl_rabbit_recover_async(void *handle, int requeue)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    amqp_basic_recover_async_t request = {.requeue = requeue};
    int status = amqp_send_method(client->connection, channel->number, AMQP_BASIC_RECOVER_ASYNC_METHOD, &request);
    return status == AMQP_STATUS_OK || transport_error(client, status);
}

static int prepare_properties(const xl_rabbit_properties_input *input, void *headers, amqp_basic_properties_t *out)
{
    const amqp_flags_t numeric = AMQP_BASIC_DELIVERY_MODE_FLAG | AMQP_BASIC_PRIORITY_FLAG | AMQP_BASIC_TIMESTAMP_FLAG;
    if (!input || (input->numeric_flags & ~numeric)) return 0;
    *out = (amqp_basic_properties_t){
        ._flags = input->numeric_flags,
        .delivery_mode = input->delivery_mode,
        .priority = input->priority,
        .timestamp = input->timestamp,
    };
    if (headers) {
        if (!xl_rabbit_field_table(headers, &out->headers)) return 0;
        out->_flags |= AMQP_BASIC_HEADERS_FLAG;
    }
#define SET_TEXT(NAME, FLAG)                                                            \
    if (input->NAME.Size > UINT8_MAX || (!input->NAME.Data && input->NAME.Size)) return 0; \
    if (input->NAME.Data) {                                                            \
        out->NAME = (amqp_bytes_t){input->NAME.Size, (void *)input->NAME.Data};           \
        out->_flags |= FLAG;                                                          \
    }
    PROPERTY_TEXT_FIELDS(SET_TEXT)
#undef SET_TEXT
    return 1;
}

static int publish(RabbitChannel *channel, const char *exchange, const char *routing_key,
                   const char *data, size_t length, int mandatory, int immediate,
                   const amqp_basic_properties_t *properties, uint64_t *sequence)
{
    RabbitConnection *client = channel->client;
    if (channel->confirming && channel->next_sequence == 0) {
        return local_error(channel, "RabbitMQ publisher sequence numbers are exhausted");
    }
    amqp_bytes_t payload = { length, (void *)data };
    int rc = amqp_basic_publish(client->connection, channel->number, amqp_cstring_bytes(exchange),
                                amqp_cstring_bytes(routing_key), mandatory, immediate, properties, payload);
    if (rc != AMQP_STATUS_OK) return transport_error(client, rc);
    if (sequence) *sequence = channel->next_sequence;
    if (channel->confirming) ++channel->next_sequence;
    return 1;
}

API int xl_rabbit_publish_to(void *handle, const char *exchange, const char *routing_key,
                            const char *data, size_t length)
{
    return publish(handle, exchange, routing_key, data, length, 0, 0, NULL, NULL);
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
    publish(channel, exchange, routing_key, data, length, 0, 0, NULL, &sequence);
    return sequence;
}

API int xl_rabbit_publish_properties(void *handle, const char *exchange, const char *routing_key,
                                    const char *body, size_t length, int tracked, void *headers,
                                    const xl_rabbit_properties_input *input, uint64_t *sequence)
{
    return xl_rabbit_publish_options(handle, exchange, routing_key, body, length, tracked, headers,
                                     input, 0, 0, sequence);
}

API int xl_rabbit_publish_options(void *handle, const char *exchange, const char *routing_key,
                                 const char *body, size_t length, int tracked, void *headers,
                                 const xl_rabbit_properties_input *input, int mandatory, int immediate,
                                 uint64_t *sequence)
{
    RabbitChannel *channel = handle;
    *sequence = 0;
    if (tracked && !channel->confirming) return local_error(channel, "RabbitMQ publisher confirms are not enabled");
    amqp_basic_properties_t properties;
    if (!prepare_properties(input, headers, &properties)) {
        return local_error(channel, "Invalid RabbitMQ message properties");
    }
    return publish(channel, exchange, routing_key, body, length, mandatory, immediate,
                   &properties, sequence);
}

API int xl_rabbit_publish(void *handle, const char *queue, const char *data, size_t length)
{
    return xl_rabbit_publish_to(handle, "", queue, data, length);
}

static void *get_message(void *handle, const char *queue, int automatic_acknowledgement)
{
    RabbitChannel *channel = handle;
    RabbitConnection *client = channel->client;
    RabbitDelivery *delivery = calloc(1, sizeof(*delivery));
    if (!delivery) {
        snprintf(channel->error, sizeof(channel->error), "Unable to allocate RabbitMQ delivery");
        return NULL;
    }
    amqp_maybe_release_buffers(client->connection);
    amqp_rpc_reply_t reply = amqp_basic_get(client->connection, channel->number,
                                         amqp_cstring_bytes(queue), automatic_acknowledgement);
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
    const amqp_basic_get_ok_t *result = reply.reply.decoded;
    if (!copy_delivery_route(delivery, result->exchange, result->routing_key)) {
        transport_error(client, AMQP_STATUS_BAD_AMQP_DATA);
        free(delivery);
        return NULL;
    }
    delivery->tag = result->delivery_tag;
    delivery->remaining_messages = result->message_count;
    delivery->redelivered = result->redelivered;
    if (!drain_pending(client) || !channel->open) {
        free(delivery);
        return NULL;
    }
    if (!report(client, channel, amqp_read_message(client->connection, channel->number, &delivery->content, 0))) {
        /* A failed read can leave the cloned property pool populated. */
        empty_amqp_pool(&delivery->content.pool);
        free(delivery);
        return NULL;
    }
    delivery->found = 1;
    return delivery;
}

API void *xl_rabbit_get(void *handle, const char *queue)
{
    return get_message(handle, queue, 0);
}

API void *xl_rabbit_get_auto_ack(void *handle, const char *queue)
{
    return get_message(handle, queue, 1);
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

API void xl_rabbit_delivery_route(void *handle, xstrview *exchange, xstrview *routing_key,
                                 unsigned int *remaining_messages, int *redelivered)
{
    const RabbitDelivery *delivery = handle;
    *exchange = (xstrview){delivery->exchange, delivery->exchange_length};
    *routing_key = (xstrview){delivery->routing_key, delivery->routing_key_length};
    *remaining_messages = delivery->remaining_messages;
    *redelivered = delivery->redelivered;
}

API void xl_rabbit_delivery_property_numbers(void *handle, unsigned int *flags, uint8_t *delivery_mode,
                                            uint8_t *priority, uint64_t *timestamp)
{
    const amqp_basic_properties_t *properties = &((const RabbitDelivery *)handle)->content.properties;
    *flags = properties->_flags;
    *delivery_mode = properties->delivery_mode;
    *priority = properties->priority;
    *timestamp = properties->timestamp;
}

static xstrview property_text(amqp_flags_t flags, amqp_flags_t wanted, amqp_bytes_t bytes)
{
    if (!(flags & wanted)) return (xstrview){0};
    return (xstrview){bytes.len ? bytes.bytes : "", bytes.len};
}

API void xl_rabbit_delivery_property_text(void *handle,
                                     xstrview *content_type,
                                     xstrview *content_encoding,
                                     xstrview *correlation_id,
                                     xstrview *reply_to,
                                     xstrview *expiration,
                                     xstrview *message_id,
                                     xstrview *type,
                                     xstrview *user_id,
                                     xstrview *app_id,
                                     xstrview *cluster_id)
{
    const amqp_basic_properties_t *properties = &((const RabbitDelivery *)handle)->content.properties;
#define GET_TEXT(NAME, FLAG) *NAME = property_text(properties->_flags, FLAG, properties->NAME);
    PROPERTY_TEXT_FIELDS(GET_TEXT)
#undef GET_TEXT
}
#undef PROPERTY_TEXT_FIELDS

API int xl_rabbit_delivery_headers(void *handle, void **out)
{
    *out = NULL;
    if (!handle) return AMQP_STATUS_INVALID_PARAMETER;
    const amqp_basic_properties_t *properties = &((const RabbitDelivery *)handle)->content.properties;
    if (!(properties->_flags & AMQP_BASIC_HEADERS_FLAG)) return AMQP_STATUS_OK;
    return xl_rabbit_field_snapshot_table(&properties->headers, out);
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
