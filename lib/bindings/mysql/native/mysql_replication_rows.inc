/* A single exact (database, table) subscription. Connector/C allocates
 * extracted values in the row event's arena. Keep that event only until
 * the caller copies the values, and the table map only for one statement. */
#include <stdlib.h>
#include <string.h>

typedef struct {
    char database[257], table[257];
    MARIADB_RPL_EVENT *map, *batch;
    MARIADB_RPL_ROW *current, *pending;
    uint64_t table_id;
    unsigned operation;
} MysqlBinlogFilter;

API void *xl_mysql_replica_filter(const char *database, const char *table)
{
    if (!database || !*database || strlen(database) > 256 ||
        !table || !*table || strlen(table) > 256) return NULL;
    MysqlBinlogFilter *f = calloc(1, sizeof(*f));
    if (f) {
        memcpy(f->database, database, strlen(database) + 1);
        memcpy(f->table, table, strlen(table) + 1);
    }
    return f;
}

static void mysql_drop_map(MysqlBinlogFilter *f)
{
    if (f->map) mariadb_free_rpl_event(f->map);
    f->map = NULL;
}

API void xl_mysql_replica_clear(void *filter)
{
    MysqlBinlogFilter *f = filter;
    if (!f) return;
    f->pending = f->current = NULL;
    if (f->batch) mariadb_free_rpl_event(f->batch);
    f->batch = NULL;
}

API void xl_mysql_replica_dispose(void *filter)
{
    if (!filter) return;
    xl_mysql_replica_clear(filter);
    mysql_drop_map(filter);
    free(filter);
}

static int mysql_binlog_name(const MARIADB_STRING *actual, const char *expected)
{
    return actual->str && actual->length == strlen(expected) &&
           !memcmp(actual->str, expected, actual->length);
}

static int mysql_full_bitmap(const unsigned char *bitmap, uint32_t columns)
{
    if (!bitmap || !columns) return 0;
    for (uint32_t i = 0; i < columns; i++)
        if (!(bitmap[i / 8] & (1u << (i % 8)))) return 0;
    return 1;
}

static int mysql_decodable_map(const struct st_mariadb_rpl_table_map_event *map)
{
    if (!map->column_count || !map->column_types.str ||
        map->column_types.length != map->column_count ||
        !map->metadata.str || !map->metadata.length) return 0;
    for (uint32_t i = 0; i < map->column_count; i++) {
        switch ((unsigned char)map->column_types.str[i]) {
        case MYSQL_TYPE_TINY: case MYSQL_TYPE_SHORT: case MYSQL_TYPE_INT24:
        case MYSQL_TYPE_LONG: case MYSQL_TYPE_LONGLONG: case MYSQL_TYPE_YEAR:
        case MYSQL_TYPE_FLOAT: case MYSQL_TYPE_DOUBLE: case MYSQL_TYPE_VARCHAR:
        case MYSQL_TYPE_VAR_STRING: case MYSQL_TYPE_BLOB: case MYSQL_TYPE_NULL:
            break;
        default:
            return 0;
        }
    }
    return 1;
}

/* A positive return transfers ownership. Zero leaves an ordinary header;
 * a negative status rejects an incomplete or unsupported change. */
static int mysql_binlog_accept(MysqlBinlogFilter *f, MARIADB_RPL *rpl, MARIADB_RPL_EVENT *event)
{
    if (event->event_type == TABLE_MAP_EVENT) {
        struct st_mariadb_rpl_table_map_event *map = &event->event.table_map;
        if (f->map && map->table_id == f->table_id) mysql_drop_map(f);
        if (!mysql_binlog_name(&map->database, f->database) ||
            !mysql_binlog_name(&map->table, f->table)) return 0;
        if (f->map) return -2;
        f->table_id = map->table_id;
        f->map = event;
        return 1;
    }
    if (!IS_ROW_EVENT(event)) {
        if (event->event_type == XID_EVENT || event->event_type == ROTATE_EVENT ||
            event->event_type == FORMAT_DESCRIPTION_EVENT || event->event_type == QUERY_EVENT)
            mysql_drop_map(f);
        return 0;
    }
    struct st_mariadb_rpl_rows_event *rows = &event->event.rows;
    int status = 0;
    if (f->map && f->table_id == rows->table_id) {
        struct st_mariadb_rpl_table_map_event *map = &f->map->event.table_map;
        if (!mysql_decodable_map(map) || rows->column_count != map->column_count ||
            !mysql_full_bitmap(rows->column_bitmap, map->column_count) ||
            (rows->type == UPDATE_ROWS && !mysql_full_bitmap(rows->column_update_bitmap, map->column_count)))
            return -2;
        MARIADB_RPL_ROW *first = mariadb_rpl_extract_rows(rpl, f->map, event);
        if (!first) return -3;
        size_t count = 0;
        for (MARIADB_RPL_ROW *r = first; r; r = r->next) {
            if (!r->columns || r->column_count != map->column_count) return -3;
            count++;
        }
        if (rows->type == UPDATE_ROWS && (count & 1)) return -3;
        switch (rows->type) {
        case WRITE_ROWS: f->operation = 1; break;
        case UPDATE_ROWS: f->operation = 2; break;
        case DELETE_ROWS: f->operation = 3; break;
        default: return -2;
        }
        f->pending = first;
        f->batch = event;
        status = 1;
    }
    if (rows->flags & FL_STMT_END) mysql_drop_map(f);
    return status;
}

API int xl_mysql_replica_image(void *filter, unsigned *columns, uint64_t *table_id)
{
    MysqlBinlogFilter *f = filter;
    if (!f || !columns || !table_id) return -1;
    *columns = 0;
    *table_id = 0;
    f->current = f->pending;
    if (!f->current) return 0;
    f->pending = f->current->next;
    *columns = f->current->column_count;
    *table_id = f->table_id;
    return (int)f->operation;
}

/* The two pinned SDKs expose raw integer bits without a reliable SQL
 * signedness flag. Provide both interpretations at the actual field width. */
API int xl_mysql_replica_value(void *filter, unsigned column, unsigned *type, uint64_t *bits,
                               int64_t *number, double *real, void **data, size_t *size)
{
    MysqlBinlogFilter *f = filter;
    if (!f || !f->current || column >= f->current->column_count ||
        !type || !bits || !number || !real || !data || !size) return -1;
    MARIADB_RPL_VALUE *v = &f->current->columns[column];
    *type = v->field_type;
    *bits = 0;
    *number = 0;
    *real = 0;
    *data = NULL;
    *size = 0;
    if (v->is_null) return 0;
    unsigned width;
    switch (v->field_type) {
    case MYSQL_TYPE_TINY: width = 8; break;
    case MYSQL_TYPE_SHORT: width = 16; break;
    case MYSQL_TYPE_INT24: width = 24; break;
    case MYSQL_TYPE_LONG: width = 32; break;
    case MYSQL_TYPE_LONGLONG: width = 64; break;
    case MYSQL_TYPE_YEAR:
        *bits = v->val.ull;
        *number = (int64_t)*bits;
        return 1;
    case MYSQL_TYPE_FLOAT: *real = v->val.f; return 1;
    case MYSQL_TYPE_DOUBLE: *real = v->val.d; return 1;
    case MYSQL_TYPE_VARCHAR: case MYSQL_TYPE_VAR_STRING:
    case MYSQL_TYPE_TINY_BLOB: case MYSQL_TYPE_MEDIUM_BLOB:
    case MYSQL_TYPE_LONG_BLOB: case MYSQL_TYPE_BLOB: {
        size_t n = v->val.str.length;
        if (n && !v->val.str.str) return -1;
        if (!(*data = malloc(n ? n : 1))) return -1;
        if (n) memcpy(*data, v->val.str.str, n);
        *size = n;
        return 1;
    }
    default: return -1;
    }
    uint64_t mask = UINT64_MAX >> (64 - width);
    *bits = v->val.ull & mask;
    uint64_t extended = *bits;
    if (*bits & (UINT64_C(1) << (width - 1))) extended |= ~mask;
    memcpy(number, &extended, sizeof(*number));
    return 1;
}
