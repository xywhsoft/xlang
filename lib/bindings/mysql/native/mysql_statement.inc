/* Included by mysql_binding.c. A statement owns its retained input buffers.
 * Snapshot executions and live Rows borrow it until xl_mysql_finish. */
typedef struct {
    int bound;
    char indicator;
    void *owned;
    union {
        int64_t signed_value;
        uint64_t unsigned_value;
        float real_value;
        double double_value;
        MYSQL_TIME temporal;
    } data;
} MysqlParameter;

typedef struct MysqlBatchRow MysqlBatchRow;
typedef struct {
    MysqlBatchRow *first, *last;
    MYSQL_BIND *columns;
    unsigned int count, included;
} MysqlBatch;

static void clear_batch(MysqlBatch *batch);

struct MysqlStatement {
    MYSQL_STMT *stmt;
    MysqlStatement **link;
    MysqlConnection *session;
    int pending_close;
    MysqlStatement *next;
    MYSQL_BIND *bind;
    MysqlParameter *parameters;
    unsigned int count;
    int sending;
    MysqlBatch batch;
    MysqlQuery diagnostic;
};

static void statement_error(MysqlQuery *query, MYSQL_STMT *stmt)
{
    if (!query->error_code)
        copy_error(query, mysql_stmt_errno(stmt), mysql_stmt_sqlstate(stmt), mysql_stmt_error(stmt));
}

static void detach_statement(MysqlStatement *s)
{
    if (s->link) {
        *s->link = s->next;
        if (s->next) s->next->link = s->link;
        s->link = NULL;
        s->next = NULL;
    }
    if (s->stmt) mysql_stmt_close(s->stmt);
    s->stmt = NULL;
    s->session = NULL;
}

API void xl_mysql_statement_close(void *handle)
{
    MysqlStatement *s = handle;
    if (!s) return;
    /* COM_STMT_CLOSE must wait until a streaming query releases the wire.
     * The connection list retains the native allocation during that time. */
    if (s->session && s->session->active) {
        s->pending_close = 1;
        return;
    }
    detach_statement(s);
    for (unsigned int i = 0; i < s->count; ++i) free(s->parameters[i].owned);
    clear_batch(&s->batch);
    free(s->parameters);
    free(s->bind);
    free(s);
}

static int allocate_parameters(MysqlStatement *s)
{
    unsigned long count = mysql_stmt_param_count(s->stmt);
    if (count > 65535) {
        copy_error(&s->diagnostic, 1, "07001", "Too many MySQL parameters");
    } else if (count && (!(s->bind = calloc(count, sizeof(*s->bind))) ||
                         !(s->parameters = calloc(count, sizeof(*s->parameters))))) {
        copy_error(&s->diagnostic, 1, "HY001", "Unable to allocate MySQL parameters");
    } else {
        s->count = (unsigned int)count;
        return 1;
    }
    return 0;
}

API void *xl_mysql_prepare(void *handle, const char *sql, size_t length)
{
    MysqlConnection *connection = handle;
    MYSQL *client = connection->client;
    MysqlStatement *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->stmt = mysql_stmt_init(client);
    if (!s->stmt) {
        copy_error(&s->diagnostic, mysql_errno(client), mysql_sqlstate(client), mysql_error(client));
        return s;
    }
    if (length > ULONG_MAX) {
        copy_error(&s->diagnostic, 1, "22001", "MySQL statement exceeds Connector/C length range");
    } else if (mysql_stmt_prepare(s->stmt, sql, (unsigned long)length)) {
        statement_error(&s->diagnostic, s->stmt);
    } else if (allocate_parameters(s)) {
        s->next = connection->statements;
        s->session = connection;
        s->link = &connection->statements;
        if (s->next) s->next->link = &s->next;
        connection->statements = s;
        return s;
    }
    detach_statement(s);
    return s;
}

API int xl_mysql_statement_busy(void *handle)
{
    MysqlStatement *s = handle;
    return s->session && s->session->active;
}

API void *xl_mysql_statement_status(void *handle) { return &((MysqlStatement *)handle)->diagnostic; }
API int xl_mysql_statement_ready(void *handle) { return handle && ((MysqlStatement *)handle)->stmt; }
API unsigned int xl_mysql_parameter_count(void *handle) { return ((MysqlStatement *)handle)->count; }

/* Connector/C uses my_bool for update_max_length and unsigned long for the
 * other two attributes. The latter is 32 bits on Win64 and 64 on Linux. */
static int set_attribute(MysqlStatement *s, enum enum_stmt_attr_type type, void *value)
{
    memset(&s->diagnostic, 0, sizeof(s->diagnostic));
    if (mysql_stmt_attr_set(s->stmt, type, value)) {
        statement_error(&s->diagnostic, s->stmt);
        return 0;
    }
    return 1;
}

API int xl_mysql_set_update_length(void *handle, int enabled)
{
    my_bool value = enabled != 0;
    return set_attribute(handle, STMT_ATTR_UPDATE_MAX_LENGTH, &value);
}

API int xl_mysql_update_length(void *handle)
{
    my_bool enabled = 0;
    mysql_stmt_attr_get(((MysqlStatement *)handle)->stmt, STMT_ATTR_UPDATE_MAX_LENGTH, &enabled);
    return enabled;
}

API int xl_mysql_set_cursor_type(void *handle, unsigned long type)
{
    return set_attribute(handle, STMT_ATTR_CURSOR_TYPE, &type);
}

API unsigned long xl_mysql_cursor_type(void *handle)
{
    unsigned long type = 0;
    mysql_stmt_attr_get(((MysqlStatement *)handle)->stmt, STMT_ATTR_CURSOR_TYPE, &type);
    return type;
}

API int xl_mysql_set_prefetch_rows(void *handle, unsigned long count)
{
    return set_attribute(handle, STMT_ATTR_PREFETCH_ROWS, &count);
}

API unsigned long xl_mysql_prefetch_rows(void *handle)
{
    unsigned long count = 0;
    mysql_stmt_attr_get(((MysqlStatement *)handle)->stmt, STMT_ATTR_PREFETCH_ROWS, &count);
    return count;
}

static MYSQL_BIND *set_parameter(MysqlStatement *s, unsigned int i, enum enum_field_types type)
{
    if (!s->stmt || i >= s->count || s->sending) return NULL;
    MysqlParameter *p = &s->parameters[i];
    free(p->owned);
    p->owned = NULL;
    p->bound = 1;
    p->indicator = STMT_INDICATOR_NONE;
    MYSQL_BIND *bind = &s->bind[i];
    memset(bind, 0, sizeof(*bind));
    bind->buffer_type = type;
    return bind;
}

API int xl_mysql_bind_null(void *handle, unsigned int i)
{
    return set_parameter(handle, i, MYSQL_TYPE_NULL) != NULL;
}

#define BIND_SCALAR(name, ctype, field, type, unsign)                              \
    API int xl_mysql_bind_##name(void *handle, unsigned int i, ctype value)         \
    {                                                                             \
        MysqlStatement *s = handle;                                               \
        MYSQL_BIND *bind = set_parameter(s, i, type);                              \
        if (!bind) return 0;                                                      \
        s->parameters[i].data.field = value;                                      \
        bind->buffer = &s->parameters[i].data.field;                               \
        bind->is_unsigned = unsign;                                               \
        return 1;                                                                 \
    }

BIND_SCALAR(int64, int64_t, signed_value, MYSQL_TYPE_LONGLONG, 0)
BIND_SCALAR(uint64, uint64_t, unsigned_value, MYSQL_TYPE_LONGLONG, 1)
BIND_SCALAR(float, float, real_value, MYSQL_TYPE_FLOAT, 0)
BIND_SCALAR(double, double, double_value, MYSQL_TYPE_DOUBLE, 0)
#undef BIND_SCALAR

static int bind_buffer(MysqlStatement *s, unsigned int i, const char *data, size_t size,
                       enum enum_field_types type)
{
    if (size > ULONG_MAX || !s->stmt || i >= s->count || s->sending) return 0;
    /* Commit only after allocation, so a failed rebind leaves the old value intact. */
    void *copy = size ? malloc(size) : NULL;
    if (size && !copy) return 0;
    if (size) memcpy(copy, data, size);
    MYSQL_BIND *bind = set_parameter(s, i, type);
    s->parameters[i].owned = copy;
    bind->buffer = size ? copy : (void *)"";
    bind->buffer_length = (unsigned long)size;
    return 1;
}

API int xl_mysql_bind_text(void *handle, unsigned int i, const char *data, size_t size)
{
    return bind_buffer(handle, i, data, size, MYSQL_TYPE_STRING);
}

API int xl_mysql_bind_bytes(void *handle, unsigned int i, const char *data, size_t size)
{
    return bind_buffer(handle, i, data, size, MYSQL_TYPE_BLOB);
}

API int xl_mysql_bind_decimal(void *handle, unsigned int i, const char *data, size_t size)
{
    return bind_buffer(handle, i, data, size, MYSQL_TYPE_NEWDECIMAL);
}

static int bind_temporal(MysqlStatement *s, unsigned int i, enum enum_field_types type,
                         enum enum_mysql_timestamp_type kind, unsigned int year,
                         unsigned int month, unsigned int day, unsigned int hour,
                         unsigned int minute, unsigned int second, unsigned int micros, int negative)
{
    MYSQL_BIND *bind = set_parameter(s, i, type);
    if (!bind) return 0;
    MYSQL_TIME *t = &s->parameters[i].data.temporal;
    memset(t, 0, sizeof(*t));
    t->time_type = kind;
    t->year = year;
    t->month = month;
    t->day = day;
    t->hour = hour;
    t->minute = minute;
    t->second = second;
    t->second_part = micros;
    t->neg = negative != 0;
    bind->buffer = t;
    return 1;
}

API int xl_mysql_bind_date(void *s, unsigned int i, unsigned int y, unsigned int m, unsigned int d)
{
    return bind_temporal(s, i, MYSQL_TYPE_DATE, MYSQL_TIMESTAMP_DATE, y, m, d, 0, 0, 0, 0, 0);
}

API int xl_mysql_bind_datetime(void *s, unsigned int i, unsigned int y, unsigned int m, unsigned int d,
                               unsigned int h, unsigned int min, unsigned int sec, unsigned int us)
{
    return bind_temporal(s, i, MYSQL_TYPE_DATETIME, MYSQL_TIMESTAMP_DATETIME, y, m, d, h, min, sec, us, 0);
}

API int xl_mysql_bind_time(void *s, unsigned int i, unsigned int h, unsigned int min,
                           unsigned int sec, unsigned int us, int negative)
{
    return bind_temporal(s, i, MYSQL_TYPE_TIME, MYSQL_TIMESTAMP_TIME, 0, 0, h / 24, h % 24, min, sec, us, negative);
}

static int bind_inputs(MysqlStatement *s, MysqlQuery *query)
{
    for (unsigned int i = 0; i < s->count; ++i) {
        if (s->parameters[i].indicator != STMT_INDICATOR_NONE) {
            copy_error(query, 1, "07006", "DEFAULT and IGNORE require MySQL batch execution");
            return 0;
        }
        if (!s->parameters[i].bound) {
            copy_error(query, 1, "07001", "An input parameter is not bound");
            return 0;
        }
    }
    if (s->count && mysql_stmt_bind_param(s->stmt, s->bind)) {
        statement_error(query, s->stmt);
        return 0;
    }
    return 1;
}

API int xl_mysql_send_long_data(void *handle, unsigned int i, const char *data, size_t size)
{
    MysqlStatement *s = handle;
    memset(&s->diagnostic, 0, sizeof(s->diagnostic));
    if (!s->stmt || i >= s->count || size > ULONG_MAX ||
        (s->bind[i].buffer_type != MYSQL_TYPE_BLOB && s->bind[i].buffer_type != MYSQL_TYPE_STRING)) {
        copy_error(&s->diagnostic, 1, "07006", "Expected a bound text or binary parameter");
        return 0;
    }
    /* Rebinding after the first chunk would discard Connector/C's long_data_used flags. */
    if (!s->sending && !bind_inputs(s, &s->diagnostic)) return 0;
    if (mysql_stmt_send_long_data(s->stmt, i, size ? data : "", (unsigned long)size)) {
        statement_error(&s->diagnostic, s->stmt);
        return 0;
    }
    s->sending = 1;
    return 1;
}

API int xl_mysql_statement_reset(void *handle)
{
    MysqlStatement *s = handle;
    memset(&s->diagnostic, 0, sizeof(s->diagnostic));
    if (!s->stmt) return 0;
    if (mysql_stmt_reset(s->stmt)) {
        statement_error(&s->diagnostic, s->stmt);
        return 0;
    }
    s->sending = 0;
    return 1;
}

/* This descriptor does not execute the statement or own its field storage.
 * The pinned Connector/C returns NULL for parameter metadata. Keep that
 * distinct from a statement reporting zero result columns. */
API void *xl_mysql_statement_metadata(void *handle, int parameters)
{
    MysqlStatement *s = handle;
    MysqlQuery *q = calloc(1, sizeof(*q));
    if (!q) return NULL;
    if (!s->stmt || xl_mysql_statement_busy(s)) {
        copy_error(q, 1, "HY010", "MySQL statement closed or result set active");
    } else if (parameters) {
        q->rows = mysql_stmt_param_metadata(s->stmt);
    } else if (mysql_stmt_field_count(s->stmt)) {
        q->stmt = s->stmt;
        q->rows = mysql_stmt_result_metadata(s->stmt);
        if (!q->rows) statement_error(q, s->stmt);
    }
    return q;
}

static void describe_statement_result(MysqlQuery *q, MYSQL_STMT *stmt)
{
    q->insert_id = mysql_stmt_insert_id(stmt);
    unsigned int count = mysql_stmt_field_count(stmt);
    if (!count) {
        q->affected = mysql_stmt_affected_rows(stmt);
    } else {
        if (!(q->rows = mysql_stmt_result_metadata(stmt))) {
            statement_error(q, stmt);
            return;
        }
        MYSQL_BIND *outputs = calloc(count, sizeof(*outputs));
        q->cells = calloc(count, sizeof(*q->cells));
        if (!outputs || !q->cells) {
            copy_error(q, 1, "HY001", "Unable to allocate MySQL result buffers");
        } else {
            for (unsigned int i = 0; i < count; ++i) {
                MysqlCell *cell = &q->cells[i];
                outputs[i].buffer_type = MYSQL_TYPE_STRING;
                outputs[i].buffer = cell->prefix;
                outputs[i].buffer_length = sizeof(cell->prefix);
                outputs[i].length = &cell->length;
                outputs[i].is_null = &cell->is_null;
                outputs[i].error = &cell->truncated;
            }
            if (mysql_stmt_bind_result(stmt, outputs)) statement_error(q, stmt);
        }
        free(outputs);
    }
    q->warnings = (unsigned int)mysql_stmt_warning_count(stmt);
}

static void read_statement_result(MysqlQuery *q, MYSQL_STMT *stmt)
{
    if (mysql_stmt_field_count(stmt) && mysql_stmt_store_result(stmt)) {
        statement_error(q, stmt);
        return;
    }
    describe_statement_result(q, stmt);
}

static void execute_bound(MysqlQuery *q, MYSQL_STMT *stmt)
{
    q->stmt = stmt;
    if (mysql_stmt_execute(stmt)) {
        statement_error(q, stmt);
        return;
    }
    q->executed = 1;
    read_statement_result(q, stmt);
}

API void *xl_mysql_statement_execute(void *handle)
{
    MysqlStatement *s = handle;
    MysqlQuery *q = calloc(1, sizeof(*q));
    if (!q) return NULL;
    q->owner = s;
    if (!s->stmt) {
        copy_error(q, 1, "HY010", "MySQL statement is closed");
    } else if (s->sending || bind_inputs(s, q)) {
        s->sending = 0;
        execute_bound(q, s->stmt);
    }
    return q;
}

#include "mysql_bulk.inc"
#include "mysql_results.inc"

/* The metadata wrapper borrows native fields. Drop it before next_result
 * replaces them, even if an xlang allocation threw while reading a row. */
static void finish_results(MysqlQuery *q)
{
    if (q->rows) mysql_free_result(q->rows);
    q->rows = NULL;
    MYSQL_STMT *stmt = q->stmt;
    if (!stmt || !q->executed) return;
    q->executed = 0;
    for (;;) {
        if (mysql_stmt_field_count(stmt) && mysql_stmt_free_result(stmt)) {
            statement_error(q, stmt);
            break;
        }
        /* The async caller advances remaining sets via start/cont. */
        if (q->single_set || !mysql_stmt_more_results(stmt)) break;
        int rc = mysql_stmt_next_result(stmt);
        if (rc < 0) break;
        if (rc > 0) {
            statement_error(q, stmt);
            break;
        }
    }
}

API void xl_mysql_finish(void *handle)
{
    MysqlQuery *q = handle;
    if (q->session && !q->owner) finish_text(q);
    else finish_results(q);
    if (q->owner) {
        MysqlQuery *status = &q->owner->diagnostic;
        memset(status, 0, sizeof(*status));
        if (q->error_code) copy_error(status, q->error_code, q->sqlstate, q->error);
        q->owner = NULL;
    }
    // The last pending close may destroy the statement that owned this result.
    if (q->session) {
        q->stmt = NULL;
        release_cursor(q);
    }
}
