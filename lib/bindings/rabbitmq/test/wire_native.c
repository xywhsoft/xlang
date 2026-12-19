// Compile this fixture alone with the generated rabbitmq_layouts.inc on the include path.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <rabbitmq-c/amqp.h>
#include <rabbitmq-c/framing.h>

static int budget = -1;

static void *probe_allocate(size_t count, size_t size)
{
    if (budget == 0) return NULL;
    if (budget > 0) --budget;
    return calloc(count, size);
}

#define calloc probe_allocate
#define malloc(size) probe_allocate(1, (size))
#include "../native/rabbitmq_fields.c"
#include "../native/rabbitmq_wire.c"
#undef calloc
#undef malloc

static void test_frames(const char *payload, size_t size)
{
    budget = 0;
    assert(!xl_rabbit_frame_new());
    void *data = NULL;
    size_t total = 0;
    assert(xl_rabbit_frame_pack(AMQP_FRAME_METHOD, 2, AMQP_BASIC_PUBLISH_METHOD, 0,
                                payload, size, &data, &total) == AMQP_STATUS_NO_MEMORY);
    assert(!data && !total);
    budget = -1;
    assert(!xl_rabbit_frame_pack(AMQP_FRAME_METHOD, 2, AMQP_BASIC_PUBLISH_METHOD, 0,
                                 payload, size, &data, &total));
    assert(total == size + 12 && !memcmp((char *)data + 11, payload, size));
    for (size_t cut = 0; cut <= total; ++cut) {
        FrameDecoder *reader = xl_rabbit_frame_new();
        assert(reader);
        int kind, channel;
        unsigned int id;
        uint64_t length;
        assert(xl_rabbit_frame_input(reader, data, cut, 0, &kind, &channel, &id, &length) == (int)cut);
        if (cut < total) {
            assert(!kind && (!!cut == !!xl_rabbit_frame_finish(reader)));
            int used = xl_rabbit_frame_input(reader, data, total, cut, &kind, &channel, &id, &length);
            assert(used == (int)(total - cut));
        }
        assert(kind == AMQP_FRAME_METHOD && channel == 2 && id == AMQP_BASIC_PUBLISH_METHOD && !length);
        void *fields = NULL;
        budget = 0;
        assert(xl_rabbit_frame_fields(reader, &fields) == AMQP_STATUS_NO_MEMORY && !fields);
        budget = -1;
        assert(!xl_rabbit_frame_fields(reader, &fields));
        xl_rabbit_frame_release(reader);
        assert(!xl_rabbit_frame_finish(reader));
        xl_rabbit_frame_free(reader);
        void *copy = NULL;
        size_t n = 0;
        assert(!xl_rabbit_wire_encode(id, 0, fields, &copy, &n));
        assert(n == size && !memcmp(copy, payload, n));
        xl_rabbit_field_release(fields);
        free(copy);
    }
    free(data);
    puts("RabbitMQ frame snapshots, 27 split positions and allocation retries ok");
}

static void test_protocol(void *fields)
{
    budget = -1;
    FrameDecoder *reader = xl_rabbit_frame_new();
    assert(reader);
    amqp_connection_state_t connection = reader->connection;
    void *item = fields;
    uint64_t tag = 999;
    int channel = 1, again = 1;
    budget = 0;
    assert(xl_rabbit_protocol_consume(connection, reader, 500, &item, &channel, &tag, &again)
           == AMQP_STATUS_NO_MEMORY);
    assert(!item && !channel && !tag && !again);
    unsigned replies[] = {AMQP_BASIC_ACK_METHOD, AMQP_BASIC_NACK_METHOD};
    for (int i = 0; i < 2; ++i) {
        budget = i;
        assert(xl_rabbit_protocol_rpc(connection, reader, 1, AMQP_BASIC_PUBLISH_METHOD,
                                      fields, replies, 2) == AMQP_STATUS_NO_MEMORY);
    }
    budget = -1;
    assert(xl_rabbit_protocol_rpc(connection, reader, 1, AMQP_BASIC_PUBLISH_METHOD,
                                  fields, NULL, 0) == AMQP_STATUS_INVALID_PARAMETER);
    assert(xl_rabbit_protocol_send(connection, AMQP_FRAME_BODY, 0, 0, 0, "x", 1)
           == AMQP_STATUS_INVALID_PARAMETER);
    assert(xl_rabbit_protocol_send(connection, AMQP_FRAME_BODY, 1, 0, 0, "x", SIZE_MAX)
           == AMQP_STATUS_INVALID_PARAMETER);
    assert(xl_rabbit_protocol_wait(connection, reader, -1, 0, 1, 0) == AMQP_STATUS_INVALID_PARAMETER);
    xl_rabbit_frame_free(reader);
    puts("RabbitMQ protocol preflight and three allocation failures ok");
}

static void test_table_reader(void)
{
    char data[] = {0,0,0,4, 1,'x','t',1, 0,0,0,0, 0,0,0,1};
    budget = 0;
    assert(!xl_rabbit_tables_new(data, sizeof(data)));
    budget = -1;
    void *reader = xl_rabbit_tables_new(data, sizeof(data));
    assert(reader);
    memset(data, 0xff, sizeof(data));
    void *out = NULL;
    size_t next = 0;
    for (int i = 0; i < 2; i++) {
        budget = i;
        assert(xl_rabbit_tables_read(reader, 0, &out, &next) == AMQP_STATUS_NO_MEMORY);
        assert(!out && !next);
    }
    budget = -1;
    assert(!xl_rabbit_tables_read(reader, 0, &out, &next) && next == 8);
    xl_rabbit_field *first = out;
    assert(!xl_rabbit_tables_read(reader, next, &out, &next) && next == 12);
    xl_rabbit_field_release(out);
    assert(xl_rabbit_tables_read(reader, next, &out, &next) == AMQP_STATUS_BAD_AMQP_DATA);
    assert(!out && next == 12);
    xl_rabbit_tables_free(reader);
    assert(first->count == 1 && first->children[0]->native.value.boolean);
    xl_rabbit_field_release(first);
    puts("RabbitMQ table reader two allocation retries ok");
}

int main(void)
{
    char exchange[] = "orders", key[] = {'n', 0, 's'}, buffer[128];
    amqp_basic_publish_t method = {
        .ticket = 51, .exchange = {6, exchange}, .routing_key = {3, key}, .mandatory = 1, .immediate = 0
    };
    int length = amqp_encode_method(AMQP_BASIC_PUBLISH_METHOD, &method, (amqp_bytes_t){sizeof(buffer), buffer});
    assert(length == 14);
    void *fields = NULL;
    int failures = 0;
    for (int i = 0; i < 24; ++i) {
        budget = i;
        fields = buffer;
        int rc = xl_rabbit_wire_decode(AMQP_BASIC_PUBLISH_METHOD, 0, buffer, (size_t)length, 1, &fields);
        if (rc == AMQP_STATUS_OK) break;
        assert(rc == AMQP_STATUS_NO_MEMORY && !fields);
        ++failures;
    }
    assert(failures == 7 && fields && fields != buffer);
    char expected[128];
    memcpy(expected, buffer, (size_t)length);
    memset(buffer, 0, sizeof(buffer));
    void *data = NULL;
    size_t size = 0;
    for (int i = 0; i < 3; ++i) {
        budget = i;
        data = buffer;
        size = 999;
        int rc = xl_rabbit_wire_encode(AMQP_BASIC_PUBLISH_METHOD, 0, fields, &data, &size);
        if (i < 2) assert(rc == AMQP_STATUS_NO_MEMORY && !data && !size);
        else assert(rc == AMQP_STATUS_OK && size == (size_t)length && !memcmp(data, expected, size));
    }
    test_protocol(fields);
    xl_rabbit_field_release(fields);
    free(data);
    budget = -1;
    test_table_reader();
    test_frames(expected, (size_t)length);
    amqp_basic_properties_t props = {
        ._flags = AMQP_BASIC_MESSAGE_ID_FLAG | AMQP_BASIC_TIMESTAMP_FLAG,
        .message_id = {3, key}, .timestamp = UINT64_MAX
    };
    length = amqp_encode_properties(AMQP_BASIC_CLASS, &props, (amqp_bytes_t){sizeof(buffer), buffer});
    assert(length == 14);
    assert(!xl_rabbit_wire_decode(AMQP_BASIC_CLASS, 1, buffer, (size_t)length, 1, &fields));
    assert(!xl_rabbit_wire_encode(AMQP_BASIC_CLASS, 1, fields, &data, &size));
    xl_rabbit_field_release(fields);
    assert(size == (size_t)length && !memcmp(data, buffer, size));
    free(data);
    assert(xl_rabbit_wire_decode(UINT_MAX, 1, "", 0, 1, &fields) == AMQP_STATUS_UNKNOWN_CLASS && !fields);
    assert(xl_rabbit_wire_decode(UINT_MAX, 0, "", 0, 1, &fields) == AMQP_STATUS_UNKNOWN_METHOD && !fields);
    puts("RabbitMQ direct C wire data, ownership and nine allocation failures ok");
}
