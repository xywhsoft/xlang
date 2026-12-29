/* No network required. A simulated driver accounts for map ownership
 * separately from the storage backing an extracted row batch. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#endif
#include <mysql.h>
#include <mariadb_rpl.h>
#include "../include/mysql_binding_abi.h"

static MARIADB_RPL connection;
static MARIADB_RPL_EVENT table_map, batch;
static MARIADB_RPL_ROW images[2];
static MARIADB_RPL_VALUE fields[2][3];
static int fail_alloc, fail_extract, maps_freed, batches_freed, extracts;

static void *test_alloc(size_t length)
{
    return fail_alloc ? NULL : malloc(length);
}

static MARIADB_RPL_ROW *extract(MARIADB_RPL *rpl, MARIADB_RPL_EVENT *map, MARIADB_RPL_EVENT *rows)
{
    assert(rpl == &connection && map == &table_map && rows == &batch);
    extracts++;
    return fail_extract ? NULL : images;
}

static void drop(MARIADB_RPL_EVENT *event)
{
    if (event == &table_map) maps_freed++;
    else {
        assert(event == &batch);
        batches_freed++;
    }
}

#define API
#define malloc test_alloc
#define mariadb_free_rpl_event drop
#define mariadb_rpl_extract_rows extract
#include "mysql_replication_rows.inc"
#undef malloc

static void widths(MysqlBinlogFilter *filter)
{
    const unsigned type[] = {MYSQL_TYPE_TINY, MYSQL_TYPE_SHORT, MYSQL_TYPE_INT24,
                             MYSQL_TYPE_LONG, MYSQL_TYPE_LONGLONG};
    const unsigned width[] = {8, 16, 24, 32, 64};
    MARIADB_RPL_VALUE *cell = fields[0];
    unsigned code;
    uint64_t bits;
    int64_t number;
    double real;
    void *data;
    size_t size;
#define VALUE(col) xl_mysql_replica_value(filter, col, &code, &bits, &number, &real, &data, &size)
    for (unsigned i = 0; i < 5; ++i) {
        cell->field_type = type[i];
        cell->val.ull = UINT64_MAX;
        assert(VALUE(0) == 1 && code == type[i] && number == -1);
        assert(bits == (UINT64_MAX >> (64 - width[i])));
        assert(!data && !size && !real);
        cell->val.ull = UINT64_C(1) << (width[i] - 1);
        assert(VALUE(0) == 1 && number < 0 && bits == cell->val.ull);
    }
    cell->field_type = MYSQL_TYPE_DOUBLE;
    cell->val.d = -2.5;
    assert(VALUE(0) == 1 && real == -2.5);
    cell->field_type = MYSQL_TYPE_FLOAT;
    cell->val.f = 3.5f;
    assert(VALUE(0) == 1 && real == 3.5);
    cell->field_type = MYSQL_TYPE_YEAR;
    cell->val.ull = 2026;
    assert(VALUE(0) == 1 && number == 2026);
    cell->field_type = MYSQL_TYPE_VARCHAR;
    cell->is_null = 1;
    assert(VALUE(0) == 0 && !data && !size && code == MYSQL_TYPE_VARCHAR);
    cell->is_null = 0;
    cell->val.str.length = 0;
    cell->val.str.str = NULL;
    assert(VALUE(0) == 1 && data && !size);
    free(data);
    cell->field_type = MYSQL_TYPE_BLOB;
    char text[] = "a\0b";
    cell->val.str.str = text;
    cell->val.str.length = 3;
    fail_alloc = 1;
    assert(VALUE(0) < 0 && !data && !size);
    fail_alloc = 0;
    assert(VALUE(0) == 1 && size == 3);
    text[0] = 'x';
    assert(!memcmp(data, "a\0b", 3));
    free(data);
    assert(VALUE(3) < 0);
#undef VALUE
}

int main(void)
{
    char name[] = "dispatch";
    assert(!xl_mysql_replica_filter("warehouse", ""));
    MysqlBinlogFilter *f = xl_mysql_replica_filter("warehouse", name);
    assert(f);
    name[0] = 'x';
    struct st_mariadb_rpl_table_map_event *map = &table_map.event.table_map;
    struct st_mariadb_rpl_rows_event *rows = &batch.event.rows;
    table_map.event_type = TABLE_MAP_EVENT;
    map->table_id = UINT64_C(0x102030405060);
    map->database.str = "warehouse";
    map->database.length = 9;
    map->table.str = "dispatch";
    map->table.length = 7;
    map->column_count = 3;
    char types[] = {MYSQL_TYPE_LONG, MYSQL_TYPE_VARCHAR, MYSQL_TYPE_SHORT};
    map->column_types.str = types;
    map->column_types.length = 3;
    map->metadata.str = "\x18\x00";
    map->metadata.length = 2;
    assert(!mysql_binlog_accept(f, &connection, &table_map));
    map->table.length = 8;
    assert(mysql_binlog_accept(f, &connection, &table_map) == 1);
    batch.event_type = UPDATE_ROWS_EVENT_V1;
    rows->type = UPDATE_ROWS;
    rows->column_count = 3;
    unsigned char before = 7, after = 3;
    rows->column_bitmap = &before;
    rows->column_update_bitmap = &after;
    assert(!mysql_binlog_accept(f, &connection, &batch) && !extracts);
    rows->table_id = map->table_id;
    assert(mysql_binlog_accept(f, &connection, &batch) == -2 && !extracts);
    after = 7;
    types[1] = MYSQL_TYPE_DATETIME;
    assert(mysql_binlog_accept(f, &connection, &batch) == -2 && !extracts);
    types[1] = MYSQL_TYPE_VARCHAR;
    fail_extract = 1;
    assert(mysql_binlog_accept(f, &connection, &batch) == -3 && extracts == 1);
    fail_extract = 0;
    for (unsigned i = 0; i < 2; ++i) {
        images[i].column_count = 3;
        images[i].columns = fields[i];
    }
    assert(mysql_binlog_accept(f, &connection, &batch) == -3 && extracts == 2);
    images[0].next = &images[1];
    rows->flags = FL_STMT_END;
    assert(mysql_binlog_accept(f, &connection, &batch) == 1 && extracts == 3);
    assert(maps_freed == 1 && !batches_freed);
    unsigned count;
    uint64_t id;
    assert(xl_mysql_replica_image(f, &count, &id) == 2 && count == 3 && id == map->table_id);
    widths(f);
    assert(xl_mysql_replica_image(f, &count, &id) == 2);
    assert(!xl_mysql_replica_image(f, &count, &id));
    xl_mysql_replica_clear(f);
    xl_mysql_replica_clear(f);
    assert(batches_freed == 1);
    assert(mysql_binlog_accept(f, &connection, &table_map) == 1);
    MARIADB_RPL_EVENT rotate = {0};
    rotate.event_type = ROTATE_EVENT;
    assert(!mysql_binlog_accept(f, &connection, &rotate) && maps_freed == 2);
    assert(mysql_binlog_accept(f, &connection, &table_map) == 1);
    xl_mysql_replica_dispose(f);
    assert(maps_freed == 3 && batches_freed == 1);
    puts("MySQL binlog row ownership, complete images and value widths ok");
    return 0;
}
