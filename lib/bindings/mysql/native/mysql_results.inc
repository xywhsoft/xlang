/* A live cursor reserves its connection across all result sets. */
API int xl_mysql_busy(void *handle)
{
    return ((MysqlConnection *)handle)->active != NULL;
}

API int xl_mysql_rows_open(void *handle)
{
    return ((MysqlQuery *)handle)->session != NULL;
}

static void text_error(MysqlQuery *q, MYSQL *client)
{
    if (!q->error_code)
        copy_error(q, mysql_errno(client), mysql_sqlstate(client), mysql_error(client));
}

static void read_text_result(MysqlQuery *q, MYSQL *client)
{
    if (mysql_field_count(client)) {
        q->rows = q->buffered ? mysql_store_result(client) : mysql_use_result(client);
        if (!q->rows) text_error(q, client);
    } else {
        q->affected = mysql_affected_rows(client);
    }
    q->insert_id = mysql_insert_id(client);
    q->warnings = mysql_warning_count(client);
}

/* The same cursor reserves the session from send until all replies are
 * consumed. Allocate it before sending so allocation failure leaves no debt. */
API void *xl_mysql_send_query(void *handle, const char *sql, size_t length)
{
    MysqlConnection *connection = handle;
    if (!connection || !connection->connected || connection->active || !sql) return NULL;
    MysqlQuery *q = calloc(1, sizeof(*q));
    if (!q) return NULL;
    q->session = connection;
    q->pending_read = 1;
    connection->active = q;
    if (length > ULONG_MAX) {
        copy_error(q, 1, "22001", "MySQL query exceeds Connector/C length range");
    } else if (mysql_send_query(connection->client, sql, (unsigned long)length)) {
        text_error(q, connection->client);
    }
    return q;
}

/* A consumed request is now a regular cursor, including a failed first
 * result. A failed send never has a server response to read. */
API int xl_mysql_read_query_result(void *handle, int buffered)
{
    MysqlQuery *q = handle;
    if (!q || !q->pending_read || !q->session || q->session->active != q) return 0;
    MYSQL *client = q->session->client;
    q->pending_read = 0;
    q->buffered = buffered != 0;
    if (!q->error_code && mysql_read_query_result(client)) text_error(q, client);
    if (q->error_code) q->exhausted = 1;
    else read_text_result(q, client);
    return 1;
}

API void *xl_mysql_rows(void *handle, const char *sql, size_t length, int buffered)
{
    MysqlConnection *connection = handle;
    if (connection->active) return NULL;
    MysqlQuery *q = calloc(1, sizeof(*q));
    if (!q) return NULL;
    q->buffered = buffered;
    q->session = connection;
    connection->active = q;
    MYSQL *client = connection->client;
    if (length > ULONG_MAX) {
        copy_error(q, 1, "22001", "MySQL query exceeds Connector/C length range");
    } else if (mysql_real_query(client, sql, (unsigned long)length)) {
        text_error(q, client);
    } else {
        read_text_result(q, client);
    }
    return q;
}

API void *xl_mysql_statement_rows(void *session, void *statement)
{
    MysqlConnection *connection = session;
    if (!connection || connection->active || !statement) return NULL;
    MysqlStatement *s = connection->statements;
    while (s && s != statement) s = s->next;
    if (!s || !s->stmt || s->pending_close) return NULL;
    MysqlQuery *q = xl_mysql_statement_execute(s);
    if (q) {
        q->buffered = 1;
        q->session = connection;
        connection->active = q;
    }
    return q;
}

/* This flag describes the driver's input, not the read position in
 * a buffered result. A prepared cursor only has a metadata MYSQL_RES. */
API int xl_mysql_input_complete(void *handle)
{
    MysqlQuery *q = handle;
    if (!q || q->stmt || q->error_code || !q->rows) return -1;
    return mysql_eof(q->rows) != 0;
}

API uint64_t xl_mysql_row_count(void *handle)
{
    MysqlQuery *q = handle;
    if (!q->buffered || !q->rows) return 0;
    return q->stmt ? mysql_stmt_num_rows(q->stmt) : mysql_num_rows(q->rows);
}

API int xl_mysql_seek(void *handle, uint64_t row)
{
    MysqlQuery *q = handle;
    if (q->error_code || row >= xl_mysql_row_count(q)) return 0;
    if (q->stmt) mysql_stmt_data_seek(q->stmt, row);
    else mysql_data_seek(q->rows, row);
    q->row = NULL;
    q->lengths = NULL;
    return 1;
}

API int xl_mysql_bookmark(void *handle, int restore)
{
    MysqlQuery *q = handle;
    if (!q->buffered || !q->rows || q->error_code) return 0;
    if (restore) {
        if (!q->marked) return 0;
        if (q->stmt) {
            /* Connector/C row_seek only changes result_cursor. Re-enable
             * fetching after MYSQL_NO_DATA, then restore even a NULL bookmark. */
            mysql_stmt_data_seek(q->stmt, 0);
            mysql_stmt_row_seek(q->stmt, q->bookmark);
        } else {
            mysql_row_seek(q->rows, q->bookmark);
        }
        q->row = NULL;
        q->lengths = NULL;
    } else {
        q->bookmark = q->stmt ? mysql_stmt_row_tell(q->stmt) : mysql_row_tell(q->rows);
        q->marked = 1; /* NULL denotes the valid end position. */
    }
    return 1;
}

API unsigned int xl_mysql_field_position(void *handle)
{
    MysqlQuery *q = handle;
    return q->rows ? mysql_field_tell(q->rows) : 0;
}

API int xl_mysql_position_field(void *handle, unsigned int index)
{
    MysqlQuery *q = handle;
    if (!q->rows || index > mysql_num_fields(q->rows)) return 0;
    mysql_field_seek(q->rows, index);
    return 1;
}

API int xl_mysql_step_field(void *handle)
{
    MysqlQuery *q = handle;
    return q->rows && mysql_fetch_field(q->rows) != NULL;
}

/* The SDK's session state array is indexed without checking the type.
 * Values point into its last server reply and are not NUL-terminated. */
API int xl_mysql_track(void *handle, int kind, int first, void **data, size_t *length)
{
    MYSQL *client = ((MysqlConnection *)handle)->client;
    *data = NULL;
    *length = 0;
    if (kind < SESSION_TRACK_BEGIN || kind > SESSION_TRACK_END) return -1;
    const char *value = NULL;
    int rc = first ? mysql_session_track_get_first(client, kind, &value, length)
                   : mysql_session_track_get_next(client, kind, &value, length);
    if (rc) return 0;
    *data = malloc(*length ? *length : 1);
    if (!*data) return -1;
    if (*length) memcpy(*data, value, *length);
    return 1;
}

static void release_rows(MysqlQuery *q)
{
    q->marked = 0;
    q->bookmark = NULL;
    if (q->rows) mysql_free_result(q->rows);
    q->rows = NULL;
    q->row = NULL;
    q->lengths = NULL;
}

/* 1 indicates a new result, 0 indicates completion, -1 indicates failure.
 * Retain the previous diagnostic if discarding unread data also fails. */
API int xl_mysql_advance(void *handle)
{
    MysqlQuery *q = handle;
    if (q->pending_read || q->error_code) return -1;
    if (q->exhausted) return 0;
    release_rows(q);
    q->affected = q->insert_id = q->warnings = 0;
    q->exhausted = 1;
    if (q->stmt && q->executed) {
        MYSQL_STMT *stmt = q->stmt;
        q->executed = 0;
        if (mysql_stmt_field_count(stmt) && mysql_stmt_free_result(stmt)) {
            statement_error(q, stmt);
            return -1;
        }
        free(q->cells);
        q->cells = NULL;
        if (!mysql_stmt_more_results(stmt)) return 0;
        int rc = mysql_stmt_next_result(stmt);
        if (rc < 0) return 0;
        if (rc > 0) {
            statement_error(q, stmt);
            return -1;
        }
        q->executed = 1;
        read_statement_result(q, stmt);
    } else if (q->session) {
        MYSQL *client = q->session->client;
        if (!mysql_more_results(client)) return 0;
        int rc = mysql_next_result(client);
        if (rc < 0) return 0;
        if (rc > 0) {
            text_error(q, client);
            return -1;
        }
        read_text_result(q, client);
    } else {
        return 0;
    }
    q->exhausted = 0;
    return q->error_code ? -1 : 1;
}

static void finish_text(MysqlQuery *q)
{
    MysqlConnection *connection = q->session;
    MYSQL *client = connection->client;
    if (q->pending_read) xl_mysql_read_query_result(q, 0);
    release_rows(q);
    while (!q->exhausted && mysql_more_results(client)) {
        int rc = mysql_next_result(client);
        if (rc < 0) break;
        if (rc > 0) {
            text_error(q, client);
            break;
        }
        if (mysql_field_count(client)) {
            MYSQL_RES *extra = mysql_use_result(client);
            if (!extra) {
                text_error(q, client);
                break;
            }
            mysql_free_result(extra);
        }
    }
}

static void release_cursor(MysqlQuery *q)
{
    MysqlConnection *connection = q->session;
    q->session = NULL;
    connection->active = NULL;
    for (MysqlStatement *s = connection->statements; s;) {
        MysqlStatement *next = s->next;
        if (s->pending_close) xl_mysql_statement_close(s);
        s = next;
    }
}
