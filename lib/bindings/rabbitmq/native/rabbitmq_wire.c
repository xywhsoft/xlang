#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/time.h>
#endif
#include "../include/rabbitmq_wire_abi.h"
#include "rabbitmq_fields.h"
#include <rabbitmq-c/framing.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) && defined(XL_SERVICE_BUILD_DLL)
#define API __declspec(dllexport)
#else
#define API
#endif

API const char *xl_rabbit_version(void) { return amqp_version(); }
API uint32_t xl_rabbit_version_number(void) { return amqp_version_number(); }
API const char *xl_rabbit_constant_name(int code) { return amqp_constant_name(code); }
API int xl_rabbit_hard_error(int code) { return amqp_constant_is_hard_error(code); }
API const char *xl_rabbit_method_name(unsigned int id) { return amqp_method_name(id); }
API int xl_rabbit_method_content(unsigned int id) { return amqp_method_has_content(id); }

typedef struct {
    const char *name;
    size_t length, offset, value_offset, width;
    uint8_t kind;
    amqp_flags_t flag;
} WireMember;

typedef struct {
    unsigned int id;
    int properties;
    size_t size;
    int count;
    const WireMember *members;
} WireLayout;

// The generated file contains only declarations from the locked framing.h.
// Offsets and widths come from the target C compiler, never from the host.
#define WIRE_MEMBER(TYPE, FIELD, KIND, SLOT, FLAG)                                      \
    {#FIELD, sizeof(#FIELD) - 1, offsetof(TYPE, FIELD), offsetof(amqp_field_value_t, value.SLOT), \
     sizeof(((TYPE *)0)->FIELD) * sizeof(char[sizeof(((TYPE *)0)->FIELD) ==             \
         sizeof(((amqp_field_value_t *)0)->value.SLOT) ? 1 : -1]), AMQP_FIELD_KIND_##KIND, FLAG}
#include "rabbitmq_layouts.inc"
#undef WIRE_MEMBER

_Static_assert(WIRE_MAX_FIELDS < sizeof(unsigned int) * CHAR_BIT, "method field mask");

static const WireLayout *layout_for(unsigned int id, int properties)
{
    for (size_t i = 0; i < sizeof(layouts) / sizeof(*layouts); ++i)
        if (layouts[i].id == id && layouts[i].properties == properties) return layouts + i;
    return NULL;
}

static int populate(const WireLayout *layout, amqp_table_t table, unsigned char *record)
{
    if (table.num_entries > layout->count || (!layout->properties && table.num_entries != layout->count))
        return AMQP_STATUS_INVALID_PARAMETER;

    unsigned int seen = 0;
    amqp_flags_t flags = 0;
    for (int i = 0; i < table.num_entries; ++i) {
        const amqp_table_entry_t *entry = table.entries + i;
        int j = 0;
        for (; j < layout->count; ++j) {
            const WireMember *m = layout->members + j;
            if (m->length == entry->key.len && !memcmp(m->name, entry->key.bytes, m->length)) break;
        }
        if (j == layout->count || (seen & (1u << j))) return AMQP_STATUS_INVALID_PARAMETER;
        seen |= 1u << j;
        const WireMember *member = layout->members + j;
        if (entry->value.kind != member->kind) return AMQP_STATUS_INVALID_PARAMETER;
        memcpy(record + member->offset, (const unsigned char *)&entry->value + member->value_offset,
               member->width);
        flags |= member->flag;
    }
    // Every property record starts with amqp_flags_t _flags.
    if (layout->properties) memcpy(record, &flags, sizeof(flags));
    return AMQP_STATUS_OK;
}

static int encode(const WireLayout *layout, void *record, amqp_bytes_t buffer)
{
    return layout->properties ? amqp_encode_properties((uint16_t)layout->id, record, buffer)
                              : amqp_encode_method(layout->id, record, buffer);
}

API int xl_rabbit_wire_encode(unsigned int id, int properties, void *fields, void **data, size_t *size)
{
    *data = NULL;
    *size = 0;
    const WireLayout *layout = layout_for(id, properties);
    if (!layout) return properties ? AMQP_STATUS_UNKNOWN_CLASS : AMQP_STATUS_UNKNOWN_METHOD;
    amqp_table_t table;
    if (!fields || !xl_rabbit_field_table(fields, &table)) return AMQP_STATUS_INVALID_PARAMETER;
    // A field table also encodes names, tags and a four-byte prefix. Its
    // wire length bounds the untagged method or property record.
    size_t capacity = xl_rabbit_field_size(fields);
    if (capacity > INT_MAX) return AMQP_STATUS_INVALID_PARAMETER;
    void *record = calloc(1, layout->size);
    if (!record) return AMQP_STATUS_NO_MEMORY;
    int status = populate(layout, table, record);
    if (status == AMQP_STATUS_OK) {
        void *storage = malloc(capacity);
        status = storage ? encode(layout, record, (amqp_bytes_t){capacity, storage}) : AMQP_STATUS_NO_MEMORY;
        if (status >= 0) {
            *data = storage;
            *size = (size_t)status;
            status = AMQP_STATUS_OK;
        } else {
            free(storage);
        }
    }
    free(record);
    return status;
}

static int snapshot(const WireLayout *layout, const unsigned char *record, void **out)
{
    amqp_table_entry_t entries[WIRE_MAX_FIELDS] = {0};
    amqp_table_t table = {0, entries};
    amqp_flags_t flags = 0;
    if (layout->properties) memcpy(&flags, record, sizeof(flags));
    for (int i = 0; i < layout->count; ++i) {
        const WireMember *member = layout->members + i;
        if (member->flag && !(flags & member->flag)) continue;
        flags &= ~member->flag;
        amqp_table_entry_t *entry = entries + table.num_entries++;
        entry->key = (amqp_bytes_t){member->length, (void *)member->name};
        entry->value.kind = member->kind;
        memcpy((unsigned char *)&entry->value + member->value_offset, record + member->offset, member->width);
    }
    if (flags) return AMQP_STATUS_BAD_AMQP_DATA;
    return xl_rabbit_field_snapshot_table(&table, out);
}

API int xl_rabbit_wire_decode(unsigned int id, int properties, const char *data, size_t size, int exact, void **out)
{
    *out = NULL;
    const WireLayout *layout = layout_for(id, properties);
    if (!layout) return properties ? AMQP_STATUS_UNKNOWN_CLASS : AMQP_STATUS_UNKNOWN_METHOD;
    if ((!data && size) || size > INT_MAX) return AMQP_STATUS_INVALID_PARAMETER;
    amqp_pool_t pool;
    init_amqp_pool(&pool, 4096);
    amqp_bytes_t input = {size, (void *)data};
    void *record = NULL;
    int status = properties ? amqp_decode_properties((uint16_t)id, &pool, input, &record)
                            : amqp_decode_method(id, &pool, input, &record);
    // These SDK decoders do not return a consumed length. In exact mode
    // verify the canonical representation before returning a snapshot.
    if (status == AMQP_STATUS_OK && exact) {
        amqp_bytes_t copy = {size, malloc(size ? size : 1)};
        if (!copy.bytes) status = AMQP_STATUS_NO_MEMORY;
        else {
            int written = encode(layout, record, copy);
            if (written < 0) status = written;
            else if ((size_t)written != size || (size && memcmp(copy.bytes, data, size)))
                status = AMQP_STATUS_BAD_AMQP_DATA;
            free(copy.bytes);
        }
    }
    if (status == AMQP_STATUS_OK) status = snapshot(layout, record, out);
    empty_amqp_pool(&pool);
    return status;
}

// rabbitmq-c's initial state accepts either an eight-byte protocol header
// (a pseudo-frame with type 'A' in 0.18.1) or the first regular frame.
enum { PROTOCOL_HEADER = 'A' };

typedef struct {
    amqp_connection_state_t connection;
    amqp_frame_t frame;
    amqp_publisher_confirm_t confirmation;
    int started, partial, failed;
    unsigned char protocol[8];
} FrameDecoder;

API void *xl_rabbit_frame_new(void)
{
    FrameDecoder *reader = calloc(1, sizeof(*reader));
    if (!reader) return NULL;
    reader->connection = amqp_new_connection();
    if (!reader->connection) {
        free(reader);
        return NULL;
    }
    return reader;
}

API void xl_rabbit_frame_free(void *handle)
{
    FrameDecoder *reader = handle;
    if (!reader) return;
    amqp_destroy_connection(reader->connection);
    free(reader);
}

API int xl_rabbit_frame_tune(void *handle, int channels, int frame_max)
{
    FrameDecoder *reader = handle;
    // The SDK aborts if tune is called before the first complete frame
    // or between fragments. The release predicate tests the same state.
    if (reader->failed || !amqp_release_buffers_ok(reader->connection) ||
        channels < 0 || channels > UINT16_MAX || frame_max < 0)
        return AMQP_STATUS_INVALID_PARAMETER;
    int rc = amqp_tune_connection(reader->connection, channels, frame_max, 0);
    if (rc < 0) reader->failed = rc;
    return rc;
}

API int xl_rabbit_frame_input(void *handle, const char *data, size_t size, size_t offset,
                              int *kind, int *channel, unsigned int *id, uint64_t *length)
{
    FrameDecoder *reader = handle;
    *kind = *channel = 0;
    *id = 0;
    *length = 0;
    if (reader->failed) return reader->failed;
    if (offset > size || (size && !data) || reader->frame.frame_type) return AMQP_STATUS_INVALID_PARAMETER;
    if (offset == size) return 0;
    if (!reader->started && data[offset] != PROTOCOL_HEADER) {
        // In 0.18.1 INITIAL reads eight bytes, but switching to a normal
        // frame copies only its seven-byte header. Enter IDLE with a local
        // protocol preface so the first payload byte is never skipped.
        char preface[8] = {'A', 'M', 'Q', 'P', 0, 0, 9, 1};
        amqp_frame_t ignored = {0};
        int rc = amqp_handle_input(reader->connection, (amqp_bytes_t){8, preface}, &ignored);
        if (rc != 8 || ignored.frame_type != PROTOCOL_HEADER) {
            reader->failed = rc < 0 ? rc : AMQP_STATUS_BAD_AMQP_DATA;
            return reader->failed;
        }
    }
    reader->started = 1;
    amqp_frame_t *frame = &reader->frame;
    amqp_bytes_t input = {size - offset, (void *)(data + offset)};
    int used = amqp_handle_input(reader->connection, input, frame);
    if (used <= 0) {
        reader->failed = used ? used : AMQP_STATUS_BAD_AMQP_DATA;
        return reader->failed;
    }
    *kind = frame->frame_type;
    reader->partial = !*kind;
    if (*kind) *channel = frame->channel;
    switch (*kind) {
    case AMQP_FRAME_METHOD:
        *id = frame->payload.method.id;
        break;
    case AMQP_FRAME_HEADER:
        *id = frame->payload.properties.class_id;
        *length = frame->payload.properties.body_size;
        break;
    case PROTOCOL_HEADER:
        memcpy(reader->protocol, "AMQP", 4);
        reader->protocol[4] = frame->payload.protocol_header.transport_high;
        reader->protocol[5] = frame->payload.protocol_header.transport_low;
        reader->protocol[6] = frame->payload.protocol_header.protocol_version_major;
        reader->protocol[7] = frame->payload.protocol_header.protocol_version_minor;
        break;
    }
    return used;
}

API int xl_rabbit_frame_fields(void *handle, void **out)
{
    FrameDecoder *reader = handle;
    amqp_frame_t *frame = &reader->frame;
    *out = NULL;
    if (reader->failed) return reader->failed;
    int props = frame->frame_type == AMQP_FRAME_HEADER;
    if (!props && frame->frame_type != AMQP_FRAME_METHOD) return AMQP_STATUS_INVALID_PARAMETER;
    const WireLayout *layout = layout_for(props ? frame->payload.properties.class_id : frame->payload.method.id,
                                         props);
    if (!layout) return AMQP_STATUS_BAD_AMQP_DATA;
    return snapshot(layout, props ? frame->payload.properties.decoded : frame->payload.method.decoded, out);
}

API void xl_rabbit_frame_data(void *handle, xbytesview *out)
{
    FrameDecoder *reader = handle;
    *out = (xbytesview){(void *)"", 0};
    if (reader->failed) return;
    amqp_frame_t *frame = &reader->frame;
    if (frame->frame_type == PROTOCOL_HEADER) {
        *out = (xbytesview){reader->protocol, sizeof(reader->protocol)};
    } else if (frame->frame_type == AMQP_FRAME_BODY || frame->frame_type == AMQP_FRAME_HEADER) {
        amqp_bytes_t b = frame->frame_type == AMQP_FRAME_BODY ? frame->payload.body_fragment
                                                               : frame->payload.properties.raw;
        *out = (xbytesview){b.bytes, b.len};
    }
}

API int xl_rabbit_frame_finish(void *handle)
{
    FrameDecoder *reader = handle;
    if (reader->failed) return reader->failed;
    return reader->partial ? AMQP_STATUS_BAD_AMQP_DATA : AMQP_STATUS_OK;
}

API void xl_rabbit_frame_release(void *handle)
{
    FrameDecoder *reader = handle;
    if (!reader->failed && reader->frame.frame_type && amqp_release_buffers_ok(reader->connection)) {
        memset(&reader->frame, 0, sizeof(reader->frame));
        amqp_release_buffers(reader->connection);
    }
}

static void frame_number(unsigned char *p, uint64_t value, int width)
{
    while (width) {
        p[--width] = (unsigned char)value;
        value >>= 8;
    }
}

// Encode a wire envelope without creating or writing to a socket.
API int xl_rabbit_frame_pack(int kind, int channel, unsigned int id, uint64_t length,
                             const char *payload, size_t size, void **data, size_t *total)
{
    *data = NULL;
    *total = 0;
    if (channel < 0 || channel > UINT16_MAX || (size && !payload)) return AMQP_STATUS_INVALID_PARAMETER;
    size_t prefix = 0;
    switch (kind) {
    case AMQP_FRAME_METHOD:
        if (!layout_for(id, 0)) return AMQP_STATUS_UNKNOWN_METHOD;
        prefix = 4;
        break;
    case AMQP_FRAME_HEADER:
        if (!layout_for(id, 1)) return AMQP_STATUS_UNKNOWN_CLASS;
        prefix = 12;
        break;
    case AMQP_FRAME_BODY:
        break;
    case AMQP_FRAME_HEARTBEAT:
        if (channel || size) return AMQP_STATUS_INVALID_PARAMETER;
        break;
    default:
        return AMQP_STATUS_INVALID_PARAMETER;
    }
    if (size > INT_MAX - prefix - 8) return AMQP_STATUS_INVALID_PARAMETER;
    unsigned char *p = malloc(8 + prefix + size);
    if (!p) return AMQP_STATUS_NO_MEMORY;
    p[0] = (unsigned char)kind;
    frame_number(p + 1, channel, 2);
    frame_number(p + 3, prefix + size, 4);
    if (kind == AMQP_FRAME_METHOD) frame_number(p + 7, id, 4);
    else if (kind == AMQP_FRAME_HEADER) {
        frame_number(p + 7, id, 2);
        frame_number(p + 9, 0, 2);
        frame_number(p + 11, length, 8);
    }
    if (size) memcpy(p + 7 + prefix, payload, size);
    p[7 + prefix + size] = AMQP_FRAME_END;
    *data = p;
    *total = 8 + prefix + size;
    return AMQP_STATUS_OK;
}

/* Direct frame and RPC operations. These are used only with a separate
 * protocol connection. Its frame pointers are borrowed until release. */
API int xl_rabbit_protocol_fd(void *connection)
{
    amqp_socket_t *socket = amqp_get_socket(connection);
    return socket ? amqp_socket_get_sockfd(socket) : -1;
}

static int protocol_channel(amqp_connection_state_t connection, int number)
{
    int limit = amqp_get_channel_max(connection);
    return number >= 0 && number <= (limit > 0 ? limit : UINT16_MAX);
}

API int xl_rabbit_protocol_send(void *connection, int kind, int channel, unsigned id,
                                uint64_t length, const char *payload, size_t size)
{
    if (!protocol_channel(connection, channel) || (!payload && size) || size > INT_MAX)
        return AMQP_STATUS_INVALID_PARAMETER;
    int limit = amqp_get_frame_max(connection);
    size_t extra = kind == AMQP_FRAME_HEADER ? 20 : kind == AMQP_FRAME_METHOD ? 12 : 8;
    if (limit > 0 && size + extra > (size_t)limit) return AMQP_STATUS_INVALID_PARAMETER;
    amqp_frame_t frame = {0};
    frame.frame_type = (uint8_t)kind;
    frame.channel = (amqp_channel_t)channel;
    amqp_pool_t pool;
    init_amqp_pool(&pool, 4096);
    amqp_bytes_t input = {size, (void *)payload};
    int rc = AMQP_STATUS_INVALID_PARAMETER;
    switch (kind) {
    case AMQP_FRAME_METHOD:
        if (!layout_for(id, 0) || (id >> 16 == AMQP_CONNECTION_CLASS) != (channel == 0)) break;
        frame.payload.method.id = id;
        rc = amqp_decode_method(id, &pool, input, &frame.payload.method.decoded);
        break;
    case AMQP_FRAME_HEADER:
        if (!channel || !layout_for(id, 1)) break;
        frame.payload.properties.class_id = (uint16_t)id;
        frame.payload.properties.body_size = length;
        rc = amqp_decode_properties((uint16_t)id, &pool, input, &frame.payload.properties.decoded);
        break;
    case AMQP_FRAME_BODY:
        if (!channel) break;
        frame.payload.body_fragment = input;
        rc = AMQP_STATUS_OK;
        break;
    case AMQP_FRAME_HEARTBEAT:
        if (!channel && !size) rc = AMQP_STATUS_OK;
        break;
    }
    if (rc == AMQP_STATUS_OK) rc = amqp_send_frame(connection, &frame);
    empty_amqp_pool(&pool);
    return rc;
}

static int protocol_reply(FrameDecoder *reader, int channel, amqp_rpc_reply_t reply)
{
    if (reply.reply_type == AMQP_RESPONSE_LIBRARY_EXCEPTION) return reply.library_error;
    if ((reply.reply_type != AMQP_RESPONSE_NORMAL && reply.reply_type != AMQP_RESPONSE_SERVER_EXCEPTION) ||
        !reply.reply.id) return AMQP_STATUS_BAD_AMQP_DATA;
    // Return the broker's close method with its reply code, text and origin.
    reader->frame.frame_type = AMQP_FRAME_METHOD;
    reader->frame.channel = reply.reply.id == AMQP_CONNECTION_CLOSE_METHOD ? 0 : (amqp_channel_t)channel;
    reader->frame.payload.method = reply.reply;
    return AMQP_STATUS_OK;
}

API int xl_rabbit_protocol_rpc(void *connection, void *handle, int channel, unsigned method,
                               void *fields, const unsigned *expected, size_t count)
{
    FrameDecoder *reader = handle;
    const WireLayout *layout = layout_for(method, 0);
    amqp_table_t table;
    if (!layout || !protocol_channel(connection, channel) ||
        (method >> 16 == AMQP_CONNECTION_CLASS) != (channel == 0) ||
        !fields || !xl_rabbit_field_table(fields, &table) || !expected || !count ||
        count > (sizeof(layouts) / sizeof(layouts[0]))) return AMQP_STATUS_INVALID_PARAMETER;
    amqp_method_number_t ids[sizeof(layouts) / sizeof(layouts[0]) + 1];
    for (size_t i = 0; i < count; ++i) {
        if (!layout_for(expected[i], 0)) return AMQP_STATUS_UNKNOWN_METHOD;
        ids[i] = expected[i];
    }
    ids[count] = 0;
    void *record = calloc(1, layout->size);
    if (!record) return AMQP_STATUS_NO_MEMORY;
    int status = populate(layout, table, record);
    // Validate short-string lengths and the negotiated frame size before
    // transmitting a request or entering the blocking reply wait.
    if (status == AMQP_STATUS_OK) {
        size_t capacity = xl_rabbit_field_size(fields);
        if (capacity > INT_MAX) status = AMQP_STATUS_INVALID_PARAMETER;
        else {
            void *scratch = malloc(capacity);
            int n = scratch ? encode(layout, record, (amqp_bytes_t){capacity, scratch}) : AMQP_STATUS_NO_MEMORY;
            free(scratch);
            int limit = amqp_get_frame_max(connection);
            if (n < 0) status = n;
            else if (limit > 0 && (size_t)n + 12 > (size_t)limit) status = AMQP_STATUS_INVALID_PARAMETER;
        }
    }
    if (status == AMQP_STATUS_OK) {
        amqp_rpc_reply_t reply;
        if (count == 1) {
            amqp_simple_rpc_decoded(connection, (amqp_channel_t)channel, method, ids[0], record);
            reply = amqp_get_rpc_reply(connection);
        } else {
            reply = amqp_simple_rpc(connection, (amqp_channel_t)channel, method, ids, record);
        }
        status = protocol_reply(reader, channel, reply);
    }
    free(record);
    return status;
}

// A timeout is a normal empty poll. An unexpected confirmation is left
// in the SDK's queue and can be retrieved by the next ordinary frame wait.
API int xl_rabbit_protocol_wait(void *connection, void *handle, int channel, unsigned method,
                                int timeout_ms, int confirm)
{
    FrameDecoder *reader = handle;
    if (!protocol_channel(connection, channel) || timeout_ms < -1) return AMQP_STATUS_INVALID_PARAMETER;
    struct timeval interval = {0};
    interval.tv_sec = timeout_ms / 1000;
    interval.tv_usec = timeout_ms % 1000 * 1000;
    struct timeval *timeout = timeout_ms < 0 ? NULL : &interval;
    int rc;
    if (method) {
        if (!layout_for(method, 0) || timeout || confirm) return AMQP_STATUS_INVALID_PARAMETER;
        rc = amqp_simple_wait_method(connection, (amqp_channel_t)channel, method, &reader->frame.payload.method);
        if (rc == AMQP_STATUS_OK) {
            reader->frame.frame_type = AMQP_FRAME_METHOD;
            reader->frame.channel = (amqp_channel_t)channel;
        }
    } else if (confirm) {
        amqp_publisher_confirm_t *info = &reader->confirmation;
        amqp_rpc_reply_t reply = amqp_publisher_confirm_wait(connection, timeout, info);
        if (reply.reply_type != AMQP_RESPONSE_NORMAL) {
            rc = protocol_reply(reader, channel, reply);
        } else {
            reader->frame.frame_type = AMQP_FRAME_METHOD;
            reader->frame.channel = info->channel;
            reader->frame.payload.method.id = info->method;
            reader->frame.payload.method.decoded = &info->payload;
            rc = AMQP_STATUS_OK;
        }
    } else {
        rc = timeout ? amqp_simple_wait_frame_noblock(connection, &reader->frame, timeout)
                     : amqp_simple_wait_frame(connection, &reader->frame);
    }
    return rc == AMQP_STATUS_TIMEOUT ? 1 : rc;
}

API void xl_rabbit_protocol_info(void *handle, int *kind, int *channel, unsigned *id, uint64_t *length)
{
    FrameDecoder *reader = handle;
    amqp_frame_t *frame = &reader->frame;
    *kind = frame->frame_type;
    *channel = frame->channel;
    *id = 0;
    *length = 0;
    if (*kind == AMQP_FRAME_METHOD) *id = frame->payload.method.id;
    if (*kind == AMQP_FRAME_HEADER) {
        *id = frame->payload.properties.class_id;
        *length = frame->payload.properties.body_size;
    }
}

API void xl_rabbit_protocol_release(void *connection, void *handle)
{
    FrameDecoder *reader = handle;
    memset(&reader->frame, 0, sizeof(reader->frame));
    amqp_maybe_release_buffers(connection);
}

// Consume the complete envelope before exposing it to xlang. The SDK
// releases partial allocations itself on errors, so destroy only successes.
API int xl_rabbit_protocol_consume(void *connection, void *handle, int timeout_ms,
                                   void **out, int *channel, uint64_t *tag, int *again)
{
    FrameDecoder *reader = handle;
    *out = NULL;
    *channel = *again = 0;
    *tag = 0;
    if (timeout_ms < -1) return AMQP_STATUS_INVALID_PARAMETER;
    amqp_envelope_t *item = calloc(1, sizeof(*item));
    if (!item) return AMQP_STATUS_NO_MEMORY;
    struct timeval interval = {timeout_ms / 1000, timeout_ms % 1000 * 1000};
    amqp_rpc_reply_t reply = amqp_consume_message(connection, item, timeout_ms < 0 ? NULL : &interval, 0);
    if (reply.reply_type != AMQP_RESPONSE_NORMAL) {
        int rc = protocol_reply(reader, item->channel, reply);
        free(item);
        return rc == AMQP_STATUS_TIMEOUT ? 1 : rc;
    }
    *out = item;
    *channel = item->channel;
    *tag = item->delivery_tag;
    *again = item->redelivered;
    reader->frame.frame_type = AMQP_FRAME_HEADER;
    reader->frame.payload.properties.class_id = AMQP_BASIC_CLASS;
    reader->frame.payload.properties.decoded = &item->message.properties;
    return AMQP_STATUS_OK;
}

API void xl_rabbit_envelope_part(void *handle, int part, xbytesview *out)
{
    amqp_envelope_t *envelope = handle;
    amqp_bytes_t data = part == 0 ? envelope->consumer_tag : part == 1 ? envelope->exchange
                          : part == 2 ? envelope->routing_key : envelope->message.body;
    *out = (xbytesview){data.len ? data.bytes : (void *)"", data.len};
}

API void xl_rabbit_envelope_free(void *handle)
{
    if (!handle) return;
    amqp_destroy_envelope(handle);
    free(handle);
}
