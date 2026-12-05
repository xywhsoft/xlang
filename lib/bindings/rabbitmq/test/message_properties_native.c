#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <rabbitmq-c/amqp.h>

static amqp_pool_t *failed_pool;
static int pool_releases;
static int vendor_cleanup;

static amqp_rpc_reply_t fail_message_body(amqp_connection_state_t connection, amqp_channel_t number,
                                          amqp_message_t *message, int flags)
{
    (void)connection;
    (void)number;
    (void)flags;
    memset(message, 0, sizeof(*message));
    init_amqp_pool(&message->pool, 4096);
    assert(amqp_pool_alloc(&message->pool, 32));
    failed_pool = &message->pool;
    if (vendor_cleanup) empty_amqp_pool(failed_pool);
    return (amqp_rpc_reply_t){.reply_type = AMQP_RESPONSE_LIBRARY_EXCEPTION, .library_error = AMQP_STATUS_NO_MEMORY};
}

static void observe_pool_release(amqp_pool_t *pool)
{
    if (pool == failed_pool) {
        ++pool_releases;
        failed_pool = NULL;
    }
    empty_amqp_pool(pool);
}

#define amqp_read_message fail_message_body
#define empty_amqp_pool observe_pool_release
#include "../native/rabbitmq_binding.c"
#undef empty_amqp_pool
#undef amqp_read_message

static void check_failed_body(int port, int cleaned_by_vendor)
{
    vendor_cleanup = cleaned_by_vendor;
    int prior_releases = pool_releases;
    void *connection = xl_rabbit_open("127.0.0.1", port, "guest", "guest", "/", 5000);
    assert(xl_rabbit_ready(connection));
    xstrview name;
    unsigned int messages, consumers;
    xl_rabbit_declare_queue(connection, "", 0, 0, 1, 1, &name, &messages, &consumers);
    assert(name.Data && name.Size > 0 && name.Size <= UINT8_MAX && messages == 0 && consumers == 0);
    char queue[UINT8_MAX + 1] = {0};
    memcpy(queue, name.Data, name.Size);
    assert(xl_rabbit_confirm_select(connection));
    assert(xl_rabbit_publish(connection, queue, "body", 4));
    uint64_t sequence;
    int acknowledged, multiple, requeue;
    assert(xl_rabbit_poll_confirmation(connection, 2000, &sequence, &acknowledged, &multiple, &requeue) == 1);
    assert(acknowledged && !xl_rabbit_get(connection, queue));
    assert(!xl_rabbit_ready(connection));
    assert(failed_pool == NULL && pool_releases == prior_releases + 1);
    xl_rabbit_close(connection);
}

int main(void)
{
    const char data[] = {'a', 0, 'b'};
    void *field = xl_rabbit_field_bytes(data, sizeof(data));
    void *headers = xl_rabbit_field_container(1, 1, 1);
    assert(headers && field);
    assert(xl_rabbit_field_append(headers, "x", 1, field) == AMQP_STATUS_OK);
    xl_rabbit_field_release(field);

    const xl_rabbit_properties_input input = {
        .numeric_flags = AMQP_BASIC_DELIVERY_MODE_FLAG | AMQP_BASIC_PRIORITY_FLAG | AMQP_BASIC_TIMESTAMP_FLAG,
        .delivery_mode = UINT8_MAX,
        .priority = 0,
        .timestamp = UINT64_C(0xfedcba9876543210),
        .content_type = {"application/octet-stream", 24},
        .content_encoding = {"", 0},
        .correlation_id = {data, sizeof(data)},
        .reply_to = {"reply", 5},
        .expiration = {"100", 3},
        .message_id = {"id", 2},
        .type = {"type", 4},
        .user_id = {"guest", 5},
        .app_id = {"app", 3},
        .cluster_id = {"legacy-cluster", 14},
    };
    amqp_basic_properties_t properties;
    assert(prepare_properties(&input, headers, &properties));
    assert(properties._flags == UINT32_C(0xfffc));
    unsigned char buffer[512];
    int encoded = amqp_encode_properties(AMQP_BASIC_CLASS, &properties, (amqp_bytes_t){sizeof(buffer), buffer});
    assert(encoded > 0);
    xl_rabbit_field_release(headers);

    amqp_pool_t pool;
    init_amqp_pool(&pool, 4096);
    void *raw = NULL;
    assert(amqp_decode_properties(AMQP_BASIC_CLASS, &pool, (amqp_bytes_t){(size_t)encoded, buffer}, &raw)
           == AMQP_STATUS_OK);
    RabbitDelivery delivery = {.content.properties = *(const amqp_basic_properties_t *)raw};
    unsigned int flags;
    uint8_t mode, priority;
    uint64_t timestamp;
    xl_rabbit_delivery_property_numbers(&delivery, &flags, &mode, &priority, &timestamp);
    assert(flags == UINT32_C(0xfffc) && mode == UINT8_MAX && priority == 0 && timestamp == input.timestamp);

    xstrview read[10];
    xl_rabbit_delivery_property_text(&delivery, &read[0], &read[1], &read[2], &read[3], &read[4],
                                     &read[5], &read[6], &read[7], &read[8], &read[9]);
    const xstrview expected[] = {input.content_type, input.content_encoding, input.correlation_id,
                                input.reply_to, input.expiration, input.message_id, input.type,
                                input.user_id, input.app_id, input.cluster_id};
    for (size_t i = 0; i < sizeof(read) / sizeof(read[0]); ++i) {
        assert(read[i].Data && read[i].Size == expected[i].Size);
        assert(memcmp(read[i].Data, expected[i].Data, read[i].Size) == 0);
    }
    void *snapshot = NULL;
    assert(xl_rabbit_delivery_headers(&delivery, &snapshot) == AMQP_STATUS_OK && snapshot);
    empty_amqp_pool(&pool);
    memset(buffer, 0, sizeof(buffer));
    void *child = xl_rabbit_field_element(snapshot, 0);
    assert(child);
    xl_rabbit_field_release(snapshot);
    xbytesview bytes;
    xl_rabbit_field_read_bytes(child, &bytes);
    assert(bytes.Size == sizeof(data) && memcmp(bytes.Data, data, bytes.Size) == 0);
    xl_rabbit_field_release(child);

    xl_rabbit_properties_input sparse = {.content_encoding = {"", 0}};
    assert(prepare_properties(&sparse, NULL, &delivery.content.properties));
    assert(delivery.content.properties._flags == AMQP_BASIC_CONTENT_ENCODING_FLAG);
    xl_rabbit_delivery_property_text(&delivery, &read[0], &read[1], &read[2], &read[3], &read[4],
                                     &read[5], &read[6], &read[7], &read[8], &read[9]);
    assert(!read[0].Data && read[1].Data && read[1].Size == 0);
    sparse.app_id = (xstrview){(const char *)buffer, (size_t)UINT8_MAX + 1};
    assert(!prepare_properties(&sparse, NULL, &properties));
    const char *port = getenv("XLANG_RABBIT_PORT");
    assert(port && *port);
    check_failed_body(atoi(port), 0);
    check_failed_body(atoi(port), 1);
    puts("RabbitMQ native message property flags and ownership ok");
    return 0;
}
