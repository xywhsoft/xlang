/* Included after MysqlAsync. Only async_drive advances the driver stack. */
static void async_drive(MysqlAsync *a, int events);

/* A connection owns a most-recently selected list. Each name shares its
 * allocation with the statement; asynchronous entries never use the link
 * and session pointers belonging to synchronous connections. */
typedef struct {
    MysqlStatement base;
    char name[];
} MysqlNamedStatement;

static int async_idle(const MysqlAsync *a)
{
    return a->ready && !a->events && !a->result && !a->more && !a->awaiting_reply;
}

static MysqlStatement **async_find(MysqlAsync *a, const char *name)
{
    MysqlStatement **slot = &a->statement;
    while (*slot && strcmp(((MysqlNamedStatement *)*slot)->name, name)) slot = &(*slot)->next;
    return slot;
}

API const char *xl_mysql_async_statement_name(void *handle)
{
    MysqlAsync *a = handle;
    return async_idle(a) && a->statement ? ((MysqlNamedStatement *)a->statement)->name : NULL;
}

API int xl_mysql_async_statement_count(void *handle)
{
    MysqlAsync *a = handle;
    if (!async_idle(a)) return -1;
    int count = 0;
    for (MysqlStatement *s = a->statement; s; s = s->next) count++;
    return count;
}

API int xl_mysql_async_select_statement(void *handle, const char *name)
{
    MysqlAsync *a = handle;
    if (!async_idle(a)) return -1;
    if (!name) return 0;
    MysqlStatement **slot = async_find(a, name);
    MysqlStatement *selected = *slot;
    if (!selected) return 0;
    *slot = selected->next;
    selected->next = a->statement;
    a->statement = selected;
    return 1;
}

static int async_statement_call(MysqlAsync *a, int events)
{
    MYSQL_STMT *stmt = a->statement->stmt;
    switch (a->op) {
    case ASYNC_PREPARE:
        return events ? mysql_stmt_prepare_cont(&a->rc, stmt, events)
                      : mysql_stmt_prepare_start(&a->rc, stmt, a->input, a->length);
    case ASYNC_EXECUTE:
    case ASYNC_STMT_BATCH:
        return events ? mysql_stmt_execute_cont(&a->rc, stmt, events)
                      : mysql_stmt_execute_start(&a->rc, stmt);
    case ASYNC_STMT_RESET:
        return events ? mysql_stmt_reset_cont(&a->flag, stmt, events)
                      : mysql_stmt_reset_start(&a->flag, stmt);
    case ASYNC_LONG_DATA:
        return events ? mysql_stmt_send_long_data_cont(&a->flag, stmt, events)
                      : mysql_stmt_send_long_data_start(&a->flag, stmt, a->parameter, a->input, a->length);
    case ASYNC_STMT_CLOSE:
        return events ? mysql_stmt_close_cont(&a->flag, stmt, events)
                      : mysql_stmt_close_start(&a->flag, stmt);
    case ASYNC_STMT_STORE:
        return events ? mysql_stmt_store_result_cont(&a->rc, stmt, events)
                      : mysql_stmt_store_result_start(&a->rc, stmt);
    case ASYNC_STMT_NEXT:
        return events ? mysql_stmt_next_result_cont(&a->rc, stmt, events)
                      : mysql_stmt_next_result_start(&a->rc, stmt);
    case ASYNC_STMT_FETCH:
        return events ? mysql_stmt_fetch_cont(&a->rc, stmt, events)
                      : mysql_stmt_fetch_start(&a->rc, stmt);
    case ASYNC_STMT_FREE:
        return events ? mysql_stmt_free_result_cont(&a->flag, stmt, events)
                      : mysql_stmt_free_result_start(&a->flag, stmt);
    default:
        return 0;
    }
}

static void async_statement_release(MysqlAsync *a)
{
    // Connector/C has already destroyed the native statement, including on error.
    MysqlStatement *s = a->statement;
    a->statement = s->next;
    s->stmt = NULL;
    xl_mysql_statement_close(s);
}

static void async_copy_error(MysqlQuery *to, const MysqlQuery *from)
{
    if (!to->error_code) copy_error(to, from->error_code, from->sqlstate, from->error);
}

/* Finish exactly one driver operation. Return 1 to enter a dependent
 * operation immediately. Never consume the next result set implicitly. */
static int async_statement_finish(MysqlAsync *a)
{
    MysqlStatement *s = a->statement;
    MysqlQuery *q = a->result;
    if (a->op == ASYNC_STMT_CLOSE) {
        async_statement_release(a);
        if (a->flag && !a->status.error_code) text_error(&a->status, a->client);
        if (a->end_after_stmt) {
            a->flag = 0;
            a->op = a->statement ? ASYNC_STMT_CLOSE : ASYNC_END;
            return 1;
        }
        return 0;
    }
    MYSQL_STMT *stmt = s->stmt;
    if (a->op == ASYNC_STMT_FETCH) {
        if (!a->rc || a->rc == MYSQL_DATA_TRUNCATED) {
            a->row_ready = 1;
            return 0;
        }
        if (a->rc != MYSQL_NO_DATA) statement_error(q, stmt);
        a->op = ASYNC_STMT_FREE;
        return 1;
    }
    if (a->op == ASYNC_STMT_FREE) {
        if (a->flag) {
            statement_error(q, stmt);
            a->ready = 0;
        }
        if (q->rows) mysql_free_result(q->rows);
        q->rows = NULL;
        q->stmt = NULL;
        a->row_ready = 0;
        q->warnings = (unsigned int)mysql_stmt_warning_count(stmt);
        if (q->error_code) async_copy_error(&a->status, q);
        a->more = a->ready && mysql_stmt_more_results(stmt);
        return 0;
    }
    if (a->op == ASYNC_STMT_BATCH) {
        // Preserve the original server diagnostic before restoring bindings.
        if (a->rc) statement_error(q, stmt);
        restore_batch(s, q, &a->batch);
        if (q->error_code) {
            async_copy_error(&a->status, q);
            if (mysql_get_socket(a->client) == (my_socket)-1) a->ready = 0;
            return 0;
        }
    }
    if (a->rc || a->flag) {
        statement_error(&a->status, stmt);
        if (q) async_copy_error(q, &a->status);
        if (a->op == ASYNC_STMT_STORE || mysql_get_socket(a->client) == (my_socket)-1) a->ready = 0;
        if (a->op != ASYNC_PREPARE) return 0;
    }
    if (a->op == ASYNC_PREPARE) {
        if (!a->rc && allocate_parameters(s)) return 0;
        if (!a->rc) async_copy_error(&a->status, &s->diagnostic);
        a->op = ASYNC_STMT_CLOSE;
        return 1;
    }
    if (a->op == ASYNC_LONG_DATA || a->op == ASYNC_STMT_RESET) {
        s->sending = a->op == ASYNC_LONG_DATA;
        return 0;
    }
    unsigned fields = mysql_stmt_field_count(stmt);
    if (fields && q->buffered && a->op != ASYNC_STMT_STORE) {
        a->op = ASYNC_STMT_STORE;
        return 1;
    }
    q->stmt = stmt;
    // Only a buffered result can release stored rows synchronously on disposal.
    q->single_set = 1;
    q->executed = q->buffered && fields;
    describe_statement_result(q, stmt);
    if (q->error_code) {
        async_copy_error(&a->status, q);
        if (fields && !q->buffered) {
            a->op = ASYNC_STMT_FREE;
            return 1;
        }
    }
    a->more = (q->buffered || !fields) && mysql_stmt_more_results(stmt);
    return 0;
}

// The statement belongs to this connection. No raw statement handle is
// retained by xlang across operations, completion, reset or cancellation.
API void *xl_mysql_async_statement(void *handle)
{
    MysqlAsync *a = handle;
    return async_idle(a) ? a->statement : NULL;
}

API int xl_mysql_async_supports_batch(void *handle)
{
    MysqlAsync *a = handle;
    return async_idle(a) ? supports_batch(a->client) : -1;
}

API int xl_mysql_async_add_batch(void *handle, int skip)
{
    MysqlAsync *a = handle;
    if (!async_idle(a) || !a->statement) return -1;
    memset(&a->status, 0, sizeof(a->status));
    if (xl_mysql_add_batch(a->statement, skip)) return 1;
    async_copy_error(&a->status, &a->statement->diagnostic);
    return 0;
}

static int start_statement(MysqlAsync *a, int command, const char *data, size_t size, unsigned index,
                           const char *name)
{
    if (!async_idle(a) || command < ASYNC_PREPARE ||
        (command > ASYNC_STMT_CLOSE && command != ASYNC_STMT_BATCH)) return 0;
    MysqlStatement *s = a->statement;
    size_t length = 0;
    if (command == ASYNC_PREPARE) {
        if (!name && s) return 0;  /* Preserve the original single-statement contract. */
        if (name) {
            if (!*name || *async_find(a, name)) return -3;
            length = strlen(name);
            if (length >= SIZE_MAX - sizeof(MysqlNamedStatement)) return -2;
        }
    } else if (!s) return 0;
    if (command == ASYNC_PREPARE || command == ASYNC_LONG_DATA) {
        if (size > ULONG_MAX) return -2;
        a->input = async_copy(data, size);
        if (!a->input) return -1;
        a->length = (unsigned long)size;
    }
    if (command == ASYNC_PREPARE) {
        MysqlNamedStatement *entry = calloc(1, sizeof(*entry) + length + 1);
        if (!entry || !(entry->base.stmt = mysql_stmt_init(a->client))) {
            free(entry);
            async_release_args(a);
            return -1;
        }
        if (length) memcpy(entry->name, name, length);
        s = &entry->base;
        s->next = a->statement;
        a->statement = s;
    } else if (command == ASYNC_EXECUTE || command == ASYNC_STMT_BATCH) {
        a->result = calloc(1, sizeof(*a->result));
        if (!a->result) return -1;
        a->result->buffered = command == ASYNC_STMT_BATCH || !index;
        a->prepared_result = 1;
    }
    memset(&a->status, 0, sizeof(a->status));
    if (command == ASYNC_LONG_DATA) {
        if (index >= s->count || (s->bind[index].buffer_type != MYSQL_TYPE_BLOB &&
                                 s->bind[index].buffer_type != MYSQL_TYPE_STRING)) {
            copy_error(&a->status, 1, "07006", "Expected a bound text or binary parameter");
            async_release_args(a);
            return 1;
        }
        if (!s->sending && !bind_inputs(s, &a->status)) {
            async_release_args(a);
            return 1;
        }
        a->parameter = index;
    } else if (command == ASYNC_STMT_BATCH) {
        if (!bind_batch(s, a->result, a->client, &a->batch, index)) {
            async_copy_error(&a->status, a->result);
            return 1;
        }
    } else if (command == ASYNC_EXECUTE) {
        if (!s->sending && !bind_inputs(s, &a->status)) {
            async_copy_error(a->result, &a->status);
            return 1;
        }
        s->sending = 0;
    }
    a->flag = a->rc = 0;
    a->op = (MysqlAsyncOp)command;
    async_drive(a, 0);
    return 1;
}

API int xl_mysql_async_statement_start(void *handle, int command, const char *data, size_t size, unsigned index)
{
    return start_statement(handle, command, data, size, index, NULL);
}

API int xl_mysql_async_prepare_named(void *handle, const char *name, const char *sql, size_t size)
{
    if (!name) return -3;
    return start_statement(handle, ASYNC_PREPARE, sql, size, 0, name);
}
