#include <rabbitmq-c/amqp.h>
#include "rabbitmq_fields_abi.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int allocations_before_failure = -1;

void *xl_rabbit_field_test_calloc(size_t count, size_t size)
{
    if (allocations_before_failure == 0) return NULL;
    if (allocations_before_failure > 0) --allocations_before_failure;
    return calloc(count, size);
}

static void check_offsets(void *table, const void *bytes, size_t length)
{
    char batch[80];
    assert(length == xl_rabbit_table_encoded_size(table) && length + 2 <= sizeof(batch));
    memset(batch, '.', sizeof(batch));
    assert(xl_rabbit_table_encode_into(table, batch, length, 1) == AMQP_STATUS_TABLE_TOO_BIG);
    assert(xl_rabbit_table_encode_into(table, batch, sizeof(batch), SIZE_MAX) == AMQP_STATUS_INVALID_PARAMETER);
    assert(xl_rabbit_table_encode_into(table, NULL, length, 0) == AMQP_STATUS_INVALID_PARAMETER);
    for (size_t i = 0; i < sizeof(batch); ++i) assert(batch[i] == '.');

    allocations_before_failure = 0;
    assert(xl_rabbit_table_encode_into(table, batch, sizeof(batch), 1) == AMQP_STATUS_OK);
    allocations_before_failure = -1;
    assert(batch[0] == '.' && batch[length + 1] == '.');
    assert(memcmp(batch + 1, bytes, length) == 0);

    /* Each snapshot owns a table and two children. Retry from the same offset
       after each failed allocation, even after the pool has been recycled. */
    void *reader = xl_rabbit_tables_new(batch, length + 1);
    assert(reader);
    for (int fail = 0; fail < 3; ++fail) {
        void *copy = table;
        size_t next = SIZE_MAX;
        allocations_before_failure = fail;
        assert(xl_rabbit_tables_read(reader, 1, &copy, &next) == AMQP_STATUS_NO_MEMORY);
        assert(!copy && next == 1);
        allocations_before_failure = -1;
        assert(xl_rabbit_tables_read(reader, 1, &copy, &next) == AMQP_STATUS_OK);
        assert(copy && next == length + 1);
        assert(xl_rabbit_table_encode_into(copy, batch, length, 0) == AMQP_STATUS_OK);
        assert(memcmp(batch, bytes, length) == 0);
        xl_rabbit_field_release(copy);
    }
    xl_rabbit_tables_free(reader);
}

int main(void)
{
    const char raw_bytes[] = {'a', 0, (char)0xff};
    void *count = xl_rabbit_field_u64(UINT64_C(0xFEDCBA9876543210));
    void *raw = xl_rabbit_field_bytes(raw_bytes, sizeof(raw_bytes));
    void *table = xl_rabbit_field_container(1, 2, 2);
    assert(count && raw && table);
    assert(xl_rabbit_table_encoded_size(table) == 0);
    assert(xl_rabbit_table_encoded_size(raw) == 0);
    assert(xl_rabbit_table_encode_into(table, NULL, 0, 0) == AMQP_STATUS_INVALID_PARAMETER);
    assert(xl_rabbit_field_append(table, "n", 1, count) == AMQP_STATUS_OK);
    assert(xl_rabbit_field_append(table, "x", 1, raw) == AMQP_STATUS_OK);
    xl_rabbit_field_release(count);
    xl_rabbit_field_release(raw);

    void *data = NULL;
    size_t length = 0;
    assert(xl_rabbit_field_encode(table, &data, &length) == AMQP_STATUS_OK);
    check_offsets(table, data, length);
    xl_rabbit_field_release(table);

    amqp_pool_t pool;
    init_amqp_pool(&pool, 4096);
    amqp_table_t decoded = {0};
    size_t cursor = 0;
    assert(amqp_decode_table((amqp_bytes_t){length, data}, &pool, &decoded, &cursor) == AMQP_STATUS_OK);
    assert(cursor == length && decoded.num_entries == 2);
    assert(decoded.entries[0].value.kind == AMQP_FIELD_KIND_U64);
    assert(decoded.entries[0].value.value.u64 == UINT64_C(0xFEDCBA9876543210));
    assert(decoded.entries[1].value.kind == AMQP_FIELD_KIND_BYTES);
    amqp_bytes_t value = decoded.entries[1].value.value.bytes;
    assert(value.len == sizeof(raw_bytes) && memcmp(value.bytes, raw_bytes, value.len) == 0);
    empty_amqp_pool(&pool);

    void *snapshot = NULL;
    size_t next = 0;
    allocations_before_failure = 2;
    assert(xl_rabbit_field_decode(data, length, 0, &snapshot, &next) == AMQP_STATUS_NO_MEMORY);
    assert(!snapshot && next == 0);
    allocations_before_failure = -1;
    assert(xl_rabbit_field_decode(data, length - 1, 0, &snapshot, &next) == AMQP_STATUS_BAD_AMQP_DATA);
    assert(!snapshot && next == 0);
    assert(xl_rabbit_field_decode(data, length, 0, &snapshot, &next) == AMQP_STATUS_OK);
    assert(snapshot && next == length);
    free(data);
    void *kept = xl_rabbit_field_element(snapshot, 1);
    assert(kept);
    xl_rabbit_field_release(snapshot);
    xbytesview bytes;
    xl_rabbit_field_read_bytes(kept, &bytes);
    assert(bytes.Size == sizeof(raw_bytes) && memcmp(bytes.Data, raw_bytes, bytes.Size) == 0);
    xl_rabbit_field_release(kept);
    puts("RabbitMQ native field codec and allocation failure ok");
    return 0;
}
