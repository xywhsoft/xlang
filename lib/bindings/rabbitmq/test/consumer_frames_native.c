#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#else
#include <sys/time.h>
#include <time.h>
#endif
#include <rabbitmq-c/amqp.h>
#include <rabbitmq-c/framing.h>

static const amqp_frame_t *script;
static size_t script_count;
static size_t script_index;
static int fail_body;
static int fail_properties;
static int fail_object;
static int messages_destroyed;

// Script the monotonic clock alongside the frames. A host scheduling delay
// must not spend the test's entire read deadline between two scripted frames.
static uint64_t frame_ms;
static unsigned frame_cost;
#ifdef _WIN32
#define GetTickCount64() (frame_ms)
#else
static int clock_failed;
static int script_clock(clockid_t clock_id, struct timespec *clock)
{
    assert(clock_id == CLOCK_MONOTONIC);
    if (clock_failed) return -1;
    clock->tv_sec = (time_t)(frame_ms / 1000);
    clock->tv_nsec = (long)(frame_ms % 1000) * 1000000;
    return 0;
}
#define clock_gettime script_clock
#endif

static int next_frame(amqp_connection_state_t state, amqp_frame_t *out, const struct timeval *timeout)
{
    assert(state && timeout);
    if (script_index == script_count) return AMQP_STATUS_TIMEOUT;
    *out = script[script_index++];
    if (script_index == 3) frame_ms += frame_cost;
    return AMQP_STATUS_OK;
}

static amqp_bytes_t allocate_body(size_t length)
{
    return fail_body ? (amqp_bytes_t){length, NULL} : amqp_bytes_malloc(length);
}

static void *allocate_object(size_t count, size_t size)
{
    return fail_object ? NULL : calloc(count, size);
}

static void allocate_property(amqp_pool_t *pool, size_t length, amqp_bytes_t *out)
{
    if (fail_properties) *out = amqp_empty_bytes;
    else amqp_pool_alloc_bytes(pool, length, out);
}

static void destroy_message(amqp_message_t *message)
{
    ++messages_destroyed;
    amqp_destroy_message(message);
}

#define amqp_simple_wait_frame_noblock next_frame
#define amqp_bytes_malloc allocate_body
#define amqp_pool_alloc_bytes allocate_property
#define amqp_destroy_message destroy_message
#define calloc allocate_object
#include "../native/rabbitmq_binding.c"
#ifdef _WIN32
#undef GetTickCount64
#else
#undef clock_gettime
#endif
#undef calloc
#undef amqp_simple_wait_frame_noblock
#undef amqp_bytes_malloc
#undef amqp_pool_alloc_bytes
#undef amqp_destroy_message

static void set_script(const amqp_frame_t *frames, size_t count)
{
    script = frames;
    script_count = count;
    script_index = 0;
}

static void setup(RabbitConnection *client, RabbitConsumer *consumer)
{
    client->connection = amqp_new_connection();
    assert(client->connection);
    client->primary = (RabbitChannel){.client = client, .number = 1, .open = 1, .consumers = consumer};
    client->channels = &client->primary;
    *consumer = (RabbitConsumer){.channel = &client->primary, .tag_length = 1, .tag = {'x'}};
}

static void check_returns(void)
{
    RabbitConnection client = {0};
    RabbitConsumer consumer;
    setup(&client, &consumer);
    char text[UINT8_MAX];
    memset(text, 'r', sizeof(text));
    text[1] = '\0';
    amqp_basic_return_t method = {
        .reply_code = UINT16_MAX, .reply_text = {sizeof(text), text}, .exchange = {2, "ex"}, .routing_key = {3, "key"},
    };
    amqp_basic_properties_t properties = {._flags = AMQP_BASIC_DELIVERY_MODE_FLAG, .delivery_mode = 2};
    const amqp_frame_t frames[] = {
        {.frame_type = AMQP_FRAME_METHOD, .channel = 1, .payload.method = {AMQP_BASIC_RETURN_METHOD, &method}},
        {.frame_type = AMQP_FRAME_HEADER, .channel = 1,
         .payload.properties = {.class_id = AMQP_BASIC_CLASS, .body_size = 2, .decoded = &properties}},
        {.frame_type = AMQP_FRAME_BODY, .channel = 1, .payload.body_fragment = {2, "xy"}},
    };
    int prior = messages_destroyed;
    set_script(frames, 2);
    void *item;
    assert(xl_rabbit_poll_return(&client.primary, 100, &item) == 0 && !item);
    assert(client.primary.incoming && !client.primary.receiving && !client.primary.returns.head);
    set_script(frames + 2, 1);
    assert(xl_rabbit_consumer_poll(&consumer, 100, &item) == 0 && !item);
    assert(!client.primary.incoming && client.primary.returns.head);
    text[0] = '#';
    set_script(frames, 1);
    fail_object = 1;
    assert(xl_rabbit_consumer_poll(&consumer, 100, &item) == -1 && !item);
    fail_object = 0;
    assert(!client.connection && messages_destroyed == prior);
    assert(xl_rabbit_poll_return(&client.primary, 0, &item) == 1 && item);
    unsigned short code;
    xstrview reply, exchange, routing_key;
    xl_rabbit_return_details(item, &code, &reply, &exchange, &routing_key);
    assert(code == UINT16_MAX && reply.Size == sizeof(text) && !memcmp(reply.Data, "r\0r", 3));
    assert(exchange.Size == 2 && !memcmp(exchange.Data, "ex", 2));
    assert(routing_key.Size == 3 && !memcmp(routing_key.Data, "key", 3));
    const RabbitDelivery *message = item;
    assert(message->content.properties.delivery_mode == 2);
    assert(message->content.body.len == 2 && !memcmp(message->content.body.bytes, "xy", 2));
    xl_rabbit_dispose(item);
    assert(messages_destroyed == prior + 1);
    assert(xl_rabbit_poll_return(&client.primary, 0, &item) == -1 && !item);
    puts("RabbitMQ return frame timeout, reply metadata and allocation cleanup ok");
}

static void check_block_notices(void)
{
    RabbitConnection client = {0};
    RabbitConsumer consumer;
    setup(&client, &consumer);
    client.primary.confirming = 1;
    char reason[UINT8_MAX];
    memset(reason, 'x', sizeof(reason));
    reason[1] = 0;
    amqp_connection_blocked_t blocked = {.reason = {sizeof(reason), reason}};
    amqp_basic_deliver_t delivery = {.consumer_tag = {1, "x"}, .delivery_tag = 1};
    amqp_basic_properties_t properties = {0};
    amqp_basic_ack_t ack = {.delivery_tag = 42};
    const amqp_frame_t frames[] = {
        {.frame_type = AMQP_FRAME_METHOD, .channel = 1, .payload.method = {AMQP_BASIC_DELIVER_METHOD, &delivery}},
        {.frame_type = AMQP_FRAME_METHOD, .channel = 0, .payload.method = {AMQP_CONNECTION_BLOCKED_METHOD, &blocked}},
        {.frame_type = AMQP_FRAME_HEADER, .channel = 1,
         .payload.properties = {.class_id = AMQP_BASIC_CLASS, .body_size = 3, .decoded = &properties}},
        {.frame_type = AMQP_FRAME_METHOD, .channel = 0, .payload.method = {AMQP_CONNECTION_UNBLOCKED_METHOD, NULL}},
        {.frame_type = AMQP_FRAME_BODY, .channel = 1, .payload.body_fragment = {3, "box"}},
        {.frame_type = AMQP_FRAME_METHOD, .channel = 1, .payload.method = {AMQP_BASIC_ACK_METHOD, &ack}},
    };
    void *item;
    set_script(frames, 5);
    assert(xl_rabbit_consumer_poll(&consumer, 100, &item) == 1 && item);
    const RabbitDelivery *message = item;
    assert(message->tag == 1 && message->content.body.len == 3);
    assert(!memcmp(message->content.body.bytes, "box", 3));
    xl_rabbit_dispose(item);
    assert(!xl_rabbit_is_blocked(&client.primary));
    reason[0] = 'z';
    int status, active;
    xbytesview text;
    xl_rabbit_poll_block(&client.primary, 0, &status, &active, &text);
    assert(status == 1 && active && text.Size == UINT8_MAX && !memcmp(text.Data, "x\0x", 3));
    xl_rabbit_poll_block(&client.primary, 0, &status, &active, &text);
    assert(status == 1 && !active && !text.Size && text.Data);
    assert(!client.block_head && !client.block_tail);
    set_script(frames + 5, 1);
    xl_rabbit_poll_block(&client.primary, 100, &status, &active, &text);
    assert(!status && !text.Size && text.Data);
    RabbitConfirmation confirmed;
    assert(poll_confirmation(&client.primary, 0, &confirmed) == 1 && confirmed.sequence == 42);

    set_script(frames + 1, 1);
    fail_object = 1;
    xl_rabbit_poll_block(&client.primary, 100, &status, &active, &text);
    fail_object = 0;
    assert(status == -1 && !client.connection && !client.block_head && !client.block_tail);
    assert(xl_rabbit_is_blocked(&client.primary) < 0);

    RabbitConnection *owned = calloc(1, sizeof(*owned));
    assert(owned);
    setup(owned, &consumer);
    owned->references = 1;
    assert(dispatch_frame(owned, &frames[1], NULL, NULL) == 0);
    assert(dispatch_frame(owned, &frames[3], NULL, NULL) == 0);
    xl_rabbit_close(&owned->primary);
    puts("RabbitMQ alarms, interleaved delivery and pending cleanup ok");
}

static void check_deadlines(const amqp_frame_t *frames)
{
    // The fourth frame is already scripted. An expired deadline must stop
    // the poll before it consumes that frame, without losing the first two bytes.
    for (unsigned cost = 99; cost <= 101; ++cost) {
        RabbitConnection client = {0};
        RabbitConsumer consumer;
        void *item = NULL;
        setup(&client, &consumer);
        set_script(frames, 4);
        frame_ms = 995;
        frame_cost = cost;
        int status = xl_rabbit_consumer_poll(&consumer, 100, &item);
        if (cost >= 100) {
            assert(status == 0 && !item && script_index == 3);
            assert(client.primary.incoming && client.primary.received == 2);
            assert(!consumer.deliveries.head);
            status = xl_rabbit_consumer_poll(&consumer, 100, &item);
        }
        assert(status == 1 && item && script_index == 4 && xl_rabbit_tag(item) == 73);
        assert(!client.primary.incoming && !consumer.deliveries.head);
        xl_rabbit_dispose(item);
        disconnect(&client);
    }
    frame_cost = 0;
#ifndef _WIN32
    RabbitConnection client = {0};
    RabbitConsumer consumer;
    void *item = NULL;
    setup(&client, &consumer);
    set_script(frames, 4);
    clock_failed = 1;
    assert(xl_rabbit_consumer_poll(&consumer, 100, &item) == -1 && !item);
    assert(!script_index && xl_rabbit_consumer_error(&consumer)[0]);
    clock_failed = 0;
    assert(xl_rabbit_consumer_poll(&consumer, 100, &item) == 1 && item);
    xl_rabbit_dispose(item);
    disconnect(&client);
#endif
    puts("RabbitMQ scripted frame deadlines and retry ok");
}

int main(void)
{
    char route[] = "key";
    char content_type[] = "text";
    amqp_basic_deliver_t deliver = {
        .consumer_tag = {1, "x"}, .delivery_tag = 73, .redelivered = 1, .routing_key = {3, route},
    };
    amqp_basic_properties_t properties = {
        ._flags = AMQP_BASIC_CONTENT_TYPE_FLAG | AMQP_BASIC_CONTENT_ENCODING_FLAG | AMQP_BASIC_TIMESTAMP_FLAG,
        .timestamp = UINT64_MAX,
        .content_type = {4, content_type},
    };
    char first[] = {'a', 0};
    const amqp_frame_t frames[] = {
        {.frame_type = AMQP_FRAME_METHOD, .channel = 1, .payload.method = {AMQP_BASIC_DELIVER_METHOD, &deliver}},
        {.frame_type = AMQP_FRAME_HEADER, .channel = 1,
         .payload.properties = {.class_id = AMQP_BASIC_CLASS, .body_size = 3, .decoded = &properties}},
        {.frame_type = AMQP_FRAME_BODY, .channel = 1, .payload.body_fragment = {sizeof(first), first}},
        {.frame_type = AMQP_FRAME_BODY, .channel = 1, .payload.body_fragment = {1, "b"}},
    };
    RabbitConnection client = {0};
    RabbitConsumer consumer;
    void *item = NULL;
    setup(&client, &consumer);
    set_script(frames, 3);
    assert(xl_rabbit_consumer_poll(&consumer, 100, &item) == 0 && !item);
    assert(client.primary.incoming && client.primary.received == 2 && !consumer.deliveries.head);
    route[0] = content_type[0] = first[0] = '#';
    set_script(frames + 3, 1);
    assert(xl_rabbit_consumer_poll(&consumer, 100, &item) == 1 && item);
    assert(!client.primary.incoming && !consumer.deliveries.head && xl_rabbit_tag(item) == 73);
    disconnect(&client);
    assert(xl_rabbit_consumer_state(&consumer) == XL_RABBIT_CONSUMER_CHANNEL_CLOSED);
    assert(xl_rabbit_consumer_poll(&consumer, 1, &(void *){0}) == -1);
    RabbitDelivery *snapshot = item;
    assert(snapshot->redelivered && snapshot->routing_key_length == 3 && !memcmp(snapshot->routing_key, "key", 3));
    assert(snapshot->content.properties.timestamp == UINT64_MAX);
    assert(snapshot->content.properties.delivery_mode == 0 && snapshot->content.properties.priority == 0);
    assert(!memcmp(snapshot->content.properties.content_type.bytes, "text", 4));
    assert(snapshot->content.body.len == 3 && !memcmp(snapshot->content.body.bytes, "a\0b", 3));
    xl_rabbit_dispose(snapshot);
    assert(messages_destroyed == 1);

    for (int mode = 0; mode < 3; ++mode) {
        client = (RabbitConnection){0};
        setup(&client, &consumer);
        fail_properties = mode == 0;
        fail_body = mode == 1;
        set_script(frames, 2);
        int status = xl_rabbit_consumer_poll(&consumer, 100, &item);
        assert(!item);
        if (mode < 2) {
            assert(status == -1 && !client.connection && xl_rabbit_consumer_error(&consumer)[0]);
        } else {
            assert(status == 0 && client.primary.incoming && client.primary.received == 0);
            disconnect(&client);
        }
        assert(!consumer.channel && !consumer.deliveries.head && !client.primary.incoming && !client.primary.receiving);
        assert(messages_destroyed == 2 + mode);
    }

    puts("RabbitMQ consumer frame timeout, ownership and allocation cleanup ok");
    check_block_notices();
    check_deadlines(frames);
    check_returns();
    return 0;
}
