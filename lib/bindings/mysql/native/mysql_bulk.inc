/* COM_STMT_BULK_EXECUTE for both connection types. All rows are owned by the statement.
 * A Connector/C callback never borrows xlang memory or enters user code. */
typedef struct {
    MysqlParameter parameter;
    unsigned long size;
} MysqlBatchCell;

struct MysqlBatchRow {
    MysqlBatchRow *next;
    MysqlBatchCell cells[];
};

static void clear_batch(MysqlBatch *batch)
{
    while (batch->first) {
        MysqlBatchRow *row = batch->first;
        batch->first = row->next;
        free(row);
    }
    free(batch->columns);
    memset(batch, 0, sizeof(*batch));
}

API void xl_mysql_clear_batch(void *handle)
{
    clear_batch(&((MysqlStatement *)handle)->batch);
}

API unsigned int xl_mysql_batch_size(void *handle)
{
    return ((MysqlStatement *)handle)->batch.count;
}

static int supports_batch(MYSQL *client)
{
    unsigned long server = 0, extended = 0;
    /* Same test as MARIADB_STMT_BULK_SUPPORTED, using the public getters
     * instead of accessing the private MYSQL_EXTENSION layout. */
    return client &&
        !mariadb_get_info(client, MARIADB_CONNECTION_SERVER_CAPABILITIES, &server) &&
        !(server & CLIENT_MYSQL) &&
        !mariadb_get_info(client, MARIADB_CONNECTION_EXTENDED_SERVER_CAPABILITIES, &extended) &&
        (extended & (MARIADB_CLIENT_STMT_BULK_OPERATIONS >> 32));
}

API int xl_mysql_supports_batch(void *handle)
{
    MysqlStatement *s = handle;
    return s && s->session && supports_batch(s->session->client);
}

static int special_parameter(MysqlStatement *s, unsigned int index, char indicator)
{
    if (!set_parameter(s, index, MYSQL_TYPE_NULL)) return 0;
    s->parameters[index].indicator = indicator;
    return 1;
}

API int xl_mysql_bind_default(void *handle, unsigned int index)
{
    return special_parameter(handle, index, STMT_INDICATOR_DEFAULT);
}

API int xl_mysql_bind_ignore(void *handle, unsigned int index)
{
    return special_parameter(handle, index, STMT_INDICATOR_IGNORE);
}

static int batch_failure(MysqlStatement *s, const char *state, const char *message)
{
    copy_error(&s->diagnostic, 1, state, message);
    return 0;
}

API int xl_mysql_add_batch(void *handle, int skip)
{
    MysqlStatement *s = handle;
    MysqlBatch *batch = &s->batch;
    memset(&s->diagnostic, 0, sizeof(s->diagnostic));
    if (!s->stmt || s->sending || xl_mysql_statement_busy(s))
        return batch_failure(s, "HY010", "MySQL statement is busy, closed or has pending long data");
    if (!s->count)
        return batch_failure(s, "07001", "MySQL batch requires input parameters");
    if (batch->count == UINT_MAX)
        return batch_failure(s, "22003", "Too many MySQL batch rows");

    /* The prepared statement has at most 65535 parameters. Variable-length
     * bytes follow the cells in the same allocation. No partial row is visible. */
    size_t size = sizeof(MysqlBatchRow) + s->count * sizeof(MysqlBatchCell);
    for (unsigned int i = 0; !skip && i < s->count; ++i) {
        const MYSQL_BIND *value = &s->bind[i];
        if (!s->parameters[i].bound)
            return batch_failure(s, "07001", "An input parameter is not bound");
        if (value->buffer_type != MYSQL_TYPE_NULL && batch->columns &&
            batch->columns[i].buffer_type != MYSQL_TYPE_NULL &&
            (batch->columns[i].buffer_type != value->buffer_type ||
             batch->columns[i].is_unsigned != value->is_unsigned))
            return batch_failure(s, "07006", "MySQL batch column types or signedness differ");
        if (value->buffer_length > LONG_MAX || value->buffer_length > SIZE_MAX - size)
            return batch_failure(s, "22001", "MySQL batch parameter exceeds Connector/C length range");
        size += value->buffer_length;
    }
    MysqlBatchRow *row = calloc(1, size);
    if (!row) return batch_failure(s, "HY001", "Unable to allocate MySQL batch row");
    if (!batch->columns) {
        batch->columns = calloc(s->count, sizeof(*batch->columns));
        if (!batch->columns) {
            free(row);
            return batch_failure(s, "HY001", "Unable to allocate MySQL batch columns");
        }
        for (unsigned int i = 0; i < s->count; ++i) batch->columns[i].buffer_type = MYSQL_TYPE_NULL;
    }
    unsigned char *bytes = (unsigned char *)(row->cells + s->count);
    for (unsigned int i = 0; i < s->count; ++i) {
        MysqlBatchCell *cell = &row->cells[i];
        if (skip) {
            cell->parameter.indicator = STMT_INDICATOR_IGNORE_ROW;
            continue;
        }
        cell->parameter = s->parameters[i];
        const MYSQL_BIND *value = &s->bind[i];
        if (value->buffer_type == MYSQL_TYPE_NULL) {
            if (!cell->parameter.indicator) cell->parameter.indicator = STMT_INDICATOR_NULL;
            continue;
        }
        batch->columns[i].buffer_type = value->buffer_type;
        batch->columns[i].is_unsigned = value->is_unsigned;
        if (cell->parameter.owned) {
            cell->size = value->buffer_length;
            memcpy(bytes, cell->parameter.owned, cell->size);
            cell->parameter.owned = bytes;
            bytes += cell->size;
        }
    }
    if (batch->last) batch->last->next = row;
    else batch->first = row;
    batch->last = row;
    ++batch->count;
    if (!skip) ++batch->included;
    return 1;
}

typedef struct {
    MysqlBatchRow *next;
    unsigned int index, columns;
} MysqlBatchCursor;

static my_bool batch_parameters(void *data, MYSQL_BIND *bindings, unsigned int index)
{
    MysqlBatchCursor *cursor = data;
    MysqlBatchRow *row = cursor->next;
    if (!row || cursor->index != index) return 1;
    for (unsigned int i = 0; i < cursor->columns; ++i) {
        MysqlBatchCell *cell = &row->cells[i];
        MYSQL_BIND *bind = &bindings[i];
        bind->u.indicator = &cell->parameter.indicator;
        bind->length = &cell->size;
        bind->buffer_length = cell->size;
        bind->buffer = cell->parameter.owned ? cell->parameter.owned : (void *)&cell->parameter.data;
    }
    ++cursor->index;
    cursor->next = row->next;
    return 0;
}

/* The callback and copied descriptors must survive a suspended execute. */
typedef struct {
    MYSQL_BIND *params;
    MysqlBatchCursor cursor;
    unsigned char *rows;
    size_t stride;
} MysqlBatchBinding;

/* Connector/C adds STMT_ATTR_ROW_SIZE to every indicator, length and
 * buffer pointer. Variable-width values must be inline, not pointers.
 * Use the longest value in each column and bound the padded allocation
 * before making any changes to the statement. */
static int pack_batch_rows(MysqlStatement *s, MysqlQuery *q, MysqlBatchBinding *binding,
                           unsigned int max_bytes)
{
    const MysqlBatch *batch = &s->batch;
    const size_t limit = max_bytes / batch->count;
    size_t stride = s->count * sizeof(MysqlBatchCell);
    if (stride > limit) goto too_large;
    for (const MysqlBatchRow *row = batch->first; row; row = row->next) {
        for (unsigned int i = 0; i < s->count; ++i) {
            if (binding->params[i].buffer_length < row->cells[i].size)
                binding->params[i].buffer_length = row->cells[i].size;
        }
    }
    for (unsigned int i = 0; i < s->count; ++i) {
        unsigned long width = binding->params[i].buffer_length;
        if (width > limit - stride) goto too_large;
        stride += width;
    }
    size_t alignment = _Alignof(MysqlBatchCell);
    size_t padding = (alignment - stride % alignment) % alignment;
    if (padding > limit - stride) goto too_large;
    stride += padding;

    binding->rows = calloc(batch->count, stride);
    if (!binding->rows) {
        copy_error(q, 1, "HY001", "Unable to allocate MySQL row-wise bindings");
        return 0;
    }
    binding->stride = stride;
    unsigned char *base = binding->rows;
    for (const MysqlBatchRow *row = batch->first; row; row = row->next, base += stride) {
        MysqlBatchCell *fields = (MysqlBatchCell *)base;
        unsigned char *payload = base + s->count * sizeof(*fields);
        for (unsigned int i = 0; i < s->count; ++i) {
            MYSQL_BIND *param = &binding->params[i];
            const MysqlBatchCell *src = &row->cells[i];
            fields[i].parameter.indicator = src->parameter.indicator;
            fields[i].size = src->size;
            if (param->buffer_length) {
                if (src->size) memcpy(payload, src->parameter.owned, src->size);
            } else {
                fields[i].parameter.data = src->parameter.data;
            }
            if (base == binding->rows) {
                param->u.indicator = &fields[i].parameter.indicator;
                param->length = &fields[i].size;
                param->buffer = param->buffer_length ? (void *)payload : (void *)&fields[i].parameter.data;
            }
            payload += param->buffer_length;
        }
    }
    return 1;

too_large:
    copy_error(q, 1, "22001", "MySQL row-wise bindings exceed the byte budget");
    return 0;
}

static void restore_batch(MysqlStatement *s, MysqlQuery *q, MysqlBatchBinding *binding)
{
    if (!binding->params) return;
    MYSQL_STMT *stmt = s->stmt;
    unsigned int zero = 0;
    size_t no_stride = 0;
    int failed = mysql_stmt_attr_set(stmt, STMT_ATTR_ROW_SIZE, &no_stride);
    failed |= mysql_stmt_attr_set(stmt, STMT_ATTR_CB_PARAM, NULL);
    failed |= mysql_stmt_attr_set(stmt, STMT_ATTR_CB_USER_DATA, NULL);
    failed |= mysql_stmt_attr_set(stmt, STMT_ATTR_ARRAY_SIZE, &zero);
    failed |= mysql_stmt_bind_param(stmt, s->bind);
    if (failed && !q->error_code) copy_error(q, 1, "HY010", "Unable to restore MySQL single-row bindings");
    free(binding->rows);
    free(binding->params);
    memset(binding, 0, sizeof(*binding));
}

static int bind_batch(MysqlStatement *s, MysqlQuery *q, MYSQL *client, MysqlBatchBinding *binding,
                      unsigned int row_budget)
{
    MysqlBatch *batch = &s->batch;
    if (!s->stmt || s->sending || xl_mysql_statement_busy(s)) {
        copy_error(q, 1, "HY010", "MySQL statement is busy, closed or has pending long data");
    } else if (!batch->included) {
        copy_error(q, 1, "07001", "MySQL batch has no active rows");
    } else if (!supports_batch(client)) {
        copy_error(q, 1, "HYC00", "Server does not advertise MariaDB bulk operations");
    } else if (mysql_stmt_field_count(s->stmt)) {
        copy_error(q, 1, "HYC00", "MySQL batch requires a statement without result columns");
    } else {
        /* An all-indicator column still needs a wire type. Do not change
         * the inferred type when another row can be appended later. */
        binding->params = calloc(s->count, sizeof(*binding->params));
        if (!binding->params) {
            copy_error(q, 1, "HY001", "Unable to allocate MySQL bulk bindings");
            return 0;
        }
        memcpy(binding->params, batch->columns, s->count * sizeof(*binding->params));
        for (unsigned int i = 0; i < s->count; ++i)
            if (binding->params[i].buffer_type == MYSQL_TYPE_NULL) binding->params[i].buffer_type = MYSQL_TYPE_STRING;
        if (row_budget) {
            if (!pack_batch_rows(s, q, binding, row_budget)) {
                free(binding->params);
                memset(binding, 0, sizeof(*binding));
                return 0;
            }
        } else {
            binding->cursor = (MysqlBatchCursor){batch->first, 0, s->count};
        }
        MYSQL_STMT *stmt = s->stmt;
        ps_param_callback supply = batch_parameters;
        if (mysql_stmt_bind_param(stmt, binding->params) ||
            mysql_stmt_attr_set(stmt, STMT_ATTR_ARRAY_SIZE, &batch->count) ||
            mysql_stmt_attr_set(stmt, STMT_ATTR_ROW_SIZE, &binding->stride) ||
            (!row_budget && (mysql_stmt_attr_set(stmt, STMT_ATTR_CB_USER_DATA, &binding->cursor) ||
                             mysql_stmt_attr_set(stmt, STMT_ATTR_CB_PARAM, (void *)supply)))) {
            statement_error(q, stmt);
            restore_batch(s, q, binding);
            return 0;
        }
        return 1;
    }
    return 0;
}

API void *xl_mysql_execute_row_batch(void *handle, unsigned int row_budget)
{
    MysqlStatement *s = handle;
    MysqlQuery *q = calloc(1, sizeof(*q));
    if (!q) return NULL;
    q->owner = s;
    MysqlBatchBinding binding = {0};
    if (bind_batch(s, q, s->session ? s->session->client : NULL, &binding, row_budget)) {
        execute_bound(q, s->stmt);
        restore_batch(s, q, &binding);
    }
    return q;
}

API void *xl_mysql_execute_batch(void *handle)
{
    return xl_mysql_execute_row_batch(handle, 0);
}
