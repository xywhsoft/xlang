/* Connector/C switches to a private stack while a nonblocking operation is
 * running. Keep both the arguments and output slots alive across suspends.
 * A dedicated connection prevents entry through the synchronous API. */
#ifndef _WIN32
#include <errno.h>
#include <poll.h>
#include <sys/socket.h>
#include <time.h>
#endif

typedef enum {
    ASYNC_IDLE, ASYNC_CONNECT, ASYNC_CHARSET, ASYNC_QUERY, ASYNC_STORE,
    ASYNC_NEXT, ASYNC_PING, ASYNC_COMMIT, ASYNC_ROLLBACK, ASYNC_AUTOCOMMIT,
    ASYNC_DATABASE, ASYNC_END, ASYNC_FETCH, ASYNC_DISCARD,
    ASYNC_PREPARE, ASYNC_EXECUTE, ASYNC_STMT_RESET, ASYNC_LONG_DATA, ASYNC_STMT_CLOSE,
    ASYNC_STMT_STORE, ASYNC_STMT_NEXT, ASYNC_STMT_FETCH, ASYNC_STMT_FREE,
    ASYNC_STMT_BATCH,
    /* Keep the opcodes for existing AOT clients unchanged. */
    ASYNC_RESET_CONNECTION = 24, ASYNC_STATISTICS = 25,
    ASYNC_SEND = 26, ASYNC_READ_REPLY = 27,
    ASYNC_MULTI_STATEMENTS = 28, ASYNC_LIST_FIELDS = 29, ASYNC_QUERY_TEXT = 30,
    ASYNC_CHANGE_USER = 31, ASYNC_DUMP_DEBUG = 32, ASYNC_REFRESH = 33
} MysqlAsyncOp;

typedef struct {
    MYSQL *client;
    MysqlAsyncOp op;
    int events;
    uint64_t deadline;
    int require_tls;
    int ready;
    char *host, *user, *password, *database, *path;
    unsigned int port;
    char *input;
    unsigned long length;
    int enabled;
    MYSQL *connected;
    int rc;
    my_bool flag;
    MysqlQuery status;
    MysqlQuery *result;
    int more;
    int awaiting_reply;
    MysqlStatement *statement;
    MysqlBatchBinding batch;
    unsigned parameter;
    int prepared_result, row_ready, end_after_stmt;
    const char *statistics_input;
    char *statistics;
} MysqlAsync;

static uint64_t async_now(void)
{
#ifdef _WIN32
    return GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000;
#endif
}

static char *async_copy(const char *data, size_t length)
{
    if (length == SIZE_MAX) return NULL;
    char *copy = malloc(length + 1);
    if (copy) {
        if (length) memcpy(copy, data, length);
        copy[length] = 0;
    }
    return copy;
}

static void async_release_args(MysqlAsync *a)
{
    free(a->host);
    free(a->user);
    free(a->password);
    free(a->database);
    free(a->path);
    free(a->input);
    a->host = a->user = a->password = a->database = a->path = a->input = NULL;
}

#include "mysql_async_statement.inc"

static int async_call(MysqlAsync *a, int events)
{
    MYSQL *c = a->client;
    if (a->op >= ASYNC_PREPARE && a->op <= ASYNC_STMT_BATCH) return async_statement_call(a, events);
    switch (a->op) {
    case ASYNC_CONNECT:
        return events ? mysql_real_connect_cont(&a->connected, c, events)
                      : mysql_real_connect_start(&a->connected, c, a->host, a->user, a->password,
                            *a->database ? a->database : NULL, a->port, *a->path ? a->path : NULL,
                            CLIENT_MULTI_RESULTS | CLIENT_PS_MULTI_RESULTS);
    case ASYNC_CHANGE_USER:
        return events ? mysql_change_user_cont(&a->flag, c, events)
                      : mysql_change_user_start(&a->flag, c, a->user, a->password,
                            *a->database ? a->database : NULL);
    case ASYNC_CHARSET:
        return events ? mysql_set_character_set_cont(&a->rc, c, events)
                      : mysql_set_character_set_start(&a->rc, c, a->input ? a->input : "utf8mb4");
    case ASYNC_SEND:
        return events ? mysql_send_query_cont(&a->rc, c, events)
                      : mysql_send_query_start(&a->rc, c, a->input, a->length);
    case ASYNC_READ_REPLY:
        return events ? mysql_read_query_result_cont(&a->flag, c, events)
                      : mysql_read_query_result_start(&a->flag, c);
    case ASYNC_QUERY_TEXT:
        return events ? mysql_query_cont(&a->rc, c, events)
                      : mysql_query_start(&a->rc, c, a->input);
    case ASYNC_QUERY:
        return events ? mysql_real_query_cont(&a->rc, c, events)
                      : mysql_real_query_start(&a->rc, c, a->input, a->length);
    case ASYNC_STORE:
        return events ? mysql_store_result_cont(&a->result->rows, c, events)
                      : mysql_store_result_start(&a->result->rows, c);
    case ASYNC_NEXT:
        return events ? mysql_next_result_cont(&a->rc, c, events)
                      : mysql_next_result_start(&a->rc, c);
    case ASYNC_RESET_CONNECTION:
        return events ? mysql_reset_connection_cont(&a->rc, c, events)
                      : mysql_reset_connection_start(&a->rc, c);
    case ASYNC_DUMP_DEBUG:
        return events ? mysql_dump_debug_info_cont(&a->rc, c, events)
                      : mysql_dump_debug_info_start(&a->rc, c);
    case ASYNC_REFRESH:
        return events ? mysql_refresh_cont(&a->rc, c, events)
                      : mysql_refresh_start(&a->rc, c, (unsigned int)a->enabled);
    case ASYNC_STATISTICS:
        return events ? mysql_stat_cont(&a->statistics_input, c, events)
                      : mysql_stat_start(&a->statistics_input, c);
    case ASYNC_PING:
        return events ? mysql_ping_cont(&a->rc, c, events) : mysql_ping_start(&a->rc, c);
    case ASYNC_COMMIT:
        return events ? mysql_commit_cont(&a->flag, c, events) : mysql_commit_start(&a->flag, c);
    case ASYNC_ROLLBACK:
        return events ? mysql_rollback_cont(&a->flag, c, events) : mysql_rollback_start(&a->flag, c);
    case ASYNC_AUTOCOMMIT:
        return events ? mysql_autocommit_cont(&a->flag, c, events)
                      : mysql_autocommit_start(&a->flag, c, (my_bool)a->enabled);
    case ASYNC_MULTI_STATEMENTS:
        return events ? mysql_set_server_option_cont(&a->rc, c, events)
                      : mysql_set_server_option_start(&a->rc, c, multi_option(a->enabled));
    case ASYNC_LIST_FIELDS:
        return events ? mysql_list_fields_cont(&a->result->rows, c, events)
                      : mysql_list_fields_start(&a->result->rows, c, a->input, a->input + strlen(a->input) + 1);
    case ASYNC_DATABASE:
        return events ? mysql_select_db_cont(&a->rc, c, events)
                      : mysql_select_db_start(&a->rc, c, a->input);
    case ASYNC_FETCH:
        return events ? mysql_fetch_row_cont(&a->result->row, a->result->rows, events)
                      : mysql_fetch_row_start(&a->result->row, a->result->rows);
    case ASYNC_DISCARD:
        return events ? mysql_free_result_cont(a->result->rows, events)
                      : mysql_free_result_start(a->result->rows);
    case ASYNC_END:
        return events ? mysql_close_cont(c, events) : mysql_close_start(c);
    default:
        return 0;
    }
}

/* Connect and the default charset are one public operation. A buffered
 * query finishes one set. An unbuffered one stops at its column metadata. */
static void async_drive(MysqlAsync *a, int events)
{
    MYSQL *c = a->client;
    for (;;) {
        a->events = async_call(a, events);
        events = 0;
        if (a->events) {
            if (a->events & MYSQL_WAIT_TIMEOUT)
                a->deadline = async_now() + mysql_get_timeout_value_ms(c);
            return;
        }
        if (a->op >= ASYNC_PREPARE && a->op <= ASYNC_STMT_BATCH) {
            if (async_statement_finish(a)) continue;
        } else if (a->op == ASYNC_END) {
            a->client = NULL;
            a->ready = 0;
        } else if (a->op == ASYNC_FETCH || a->op == ASYNC_DISCARD) {
            MysqlQuery *q = a->result;
            if (a->op == ASYNC_FETCH && q->row) {
                q->lengths = mysql_fetch_lengths(q->rows);
            } else {
                // A completed discard already freed the result. After EOF
                // Connector/C has detached it and freeing cannot need I/O.
                if (a->op == ASYNC_FETCH) mysql_free_result(q->rows);
                q->rows = NULL;
                if (mysql_errno(c)) {
                    text_error(&a->status, c);
                    text_error(q, c);
                    if (mysql_get_socket(c) == (my_socket)-1) a->ready = 0;
                } else {
                    a->more = mysql_more_results(c);
                    q->warnings = mysql_warning_count(c);
                }
            }
        } else if (a->op == ASYNC_LIST_FIELDS) {
            // COM_FIELD_LIST already returns a complete MYSQL_RES, even for
            // zero matches. There is no row stream or subsequent store step.
            if (!a->result->rows) {
                text_error(&a->status, c);
                text_error(a->result, c);
                if (mysql_get_socket(c) == (my_socket)-1) a->ready = 0;
            } else {
                a->result->field_list = 1;
                a->result->warnings = mysql_warning_count(c);
            }
        } else if (a->op == ASYNC_STATISTICS) {
            if (mysql_errno(c) || !a->statistics_input) {
                text_error(&a->status, c);
                if (mysql_get_socket(c) == (my_socket)-1) a->ready = 0;
            } else {
                a->statistics = async_copy(a->statistics_input, strlen(a->statistics_input));
                if (!a->statistics) copy_error(&a->status, 1, "HY001", "Unable to copy MySQL server statistics");
            }
            a->statistics_input = NULL;
        } else if (a->op == ASYNC_CONNECT && a->connected) {
            if (!a->require_tls || negotiated_tls(c)) {
                a->op = ASYNC_CHARSET;
                continue;
            }
            copy_error(&a->status, 1, "HY000", "MySQL TLS was not negotiated");
        } else if (a->op == ASYNC_CONNECT || a->rc || a->flag ||
                   (a->op == ASYNC_STORE && !a->result->rows)) {
            text_error(&a->status, c);
            if (a->result) text_error(a->result, c);
            a->more = 0;
            if (a->op == ASYNC_CONNECT || a->op == ASYNC_STORE || mysql_get_socket(c) == (my_socket)-1) a->ready = 0;
        } else if (a->op == ASYNC_SEND) {
            // The wire remains reserved even when no socket events are pending.
            a->awaiting_reply = 1;
        } else if (a->result) {
            MysqlQuery *q = a->result;
            if (a->op != ASYNC_STORE && mysql_field_count(c)) {
                if (q->buffered) {
                    a->op = ASYNC_STORE;
                    continue;
                }
                q->rows = mysql_use_result(c);
                if (!q->rows) {
                    text_error(q, c);
                    text_error(&a->status, c);
                    a->ready = 0;
                }
            }
            if (!q->rows && !q->error_code) q->affected = mysql_affected_rows(c);
            q->insert_id = mysql_insert_id(c);
            q->warnings = mysql_warning_count(c);
            a->more = !q->error_code && (q->buffered || !q->rows) && mysql_more_results(c);
        } else if (a->op == ASYNC_CHARSET) {
            a->ready = 1;
        }
        a->op = ASYNC_IDLE;
        async_release_args(a);
        return;
    }
}

static void *async_open_configured(const char *host, unsigned int port, const char *user, const char *password,
                                   const char *db, const char *path, unsigned int timeout, void *attributes,
                                   const MysqlTls *tls)
{
    MysqlAsync *a = calloc(1, sizeof(*a));
    if (!a) return NULL;
    if (ensure_library() || !(a->client = mysql_init(NULL))) {
        copy_error(&a->status, 1, "HY000", "Unable to initialize MySQL Connector/C");
        return a;
    }
    MYSQL *c = a->client;
    a->require_tls = tls != NULL;
    if (tls && install_tls(c, host, path, tls)) {
        copy_error(&a->status, 1, "HY000", "Cannot configure MySQL TLS");
        return a;
    }
    if (mysql_options(c, MYSQL_OPT_NONBLOCK, NULL) ||
        mysql_options(c, MYSQL_OPT_CONNECT_TIMEOUT, &timeout) ||
        mysql_options(c, MYSQL_OPT_READ_TIMEOUT, &timeout) ||
        mysql_options(c, MYSQL_OPT_WRITE_TIMEOUT, &timeout)
#ifndef _WIN32
        || configure_plugins(c)
#endif
    ) {
        text_error(&a->status, c);
        return a;
    }
    if (install_attributes(c, attributes)) {
        copy_error(&a->status, 1, "HY001", "Cannot copy MySQL connection attributes");
        return a;
    }
    a->port = port;
    a->host = async_copy(host, strlen(host));
    a->user = async_copy(user, strlen(user));
    a->password = async_copy(password, strlen(password));
    a->database = async_copy(db, strlen(db));
    a->path = async_copy(path, strlen(path));
    if (!a->host || !a->user || !a->password || !a->database || !a->path) {
        async_release_args(a);
        copy_error(&a->status, 1, "HY001", "Unable to copy MySQL connection arguments");
        return a;
    }
    a->op = ASYNC_CONNECT;
    async_drive(a, 0);
    return a;
}

API void *xl_mysql_async_open_attributes(const char *host, unsigned int port, const char *user, const char *password,
                              const char *db, const char *path, unsigned int timeout, void *attributes)
{
    return async_open_configured(host, port, user, password, db, path, timeout, attributes, NULL);
}

API void *xl_mysql_async_open_tls(const char *host, unsigned int port, const char *user, const char *password,
                                  const char *db, const char *path, unsigned int timeout, void *attributes,
                                  const char *ca, const char *directory, const char *cert,
                                  const char *key, const char *ciphers)
{
    const MysqlTls tls = {ca, directory, cert, key, ciphers};
    return async_open_configured(host, port, user, password, db, path, timeout, attributes, &tls);
}

API void *xl_mysql_async_open(const char *host, unsigned int port, const char *user, const char *password,
                              const char *db, const char *path, unsigned int timeout)
{
    return xl_mysql_async_open_attributes(host, port, user, password, db, path, timeout, NULL);
}

API int xl_mysql_async_change_user(void *handle, const char *user, const char *password, const char *database)
{
    MysqlAsync *a = handle;
    if (!a || !a->ready || a->op != ASYNC_IDLE || a->events || a->awaiting_reply ||
        a->result || a->more || a->statement) return -1;
    int status = session_change_status(a->client);
    if (status) return status;

    if (!user) user = "";
    if (!password) password = "";
    if (!database) database = "";
    /* These pointers can be used again by the driver after a socket wait.
     * Copy all three before starting, including an empty database name. */
    a->user = async_copy(user, strlen(user));
    a->password = async_copy(password, strlen(password));
    a->database = async_copy(database, strlen(database));
    if (!a->user || !a->password || !a->database) {
        async_release_args(a);
        return -4;
    }
    memset(&a->status, 0, sizeof(a->status));
    a->flag = a->rc = a->prepared_result = 0;
    a->op = ASYNC_CHANGE_USER;
    async_drive(a, 0);
    return 0;
}

API int xl_mysql_async_start(void *handle, int command, const char *text, size_t length, int enabled)
{
    MysqlAsync *a = handle;
    if (!!a->awaiting_reply != (command == ASYNC_READ_REPLY)) return 0;
    if (command == ASYNC_FETCH || command == ASYNC_DISCARD) {
        MysqlQuery *q = a->result;
        if (!a->ready || a->events || !q || q->buffered || !q->rows ||
            (command == ASYNC_FETCH && (q->row || a->row_ready))) return 0;
        q->row = NULL;
        q->lengths = NULL;
        a->flag = a->rc = 0;
        a->op = q->stmt ? (command == ASYNC_FETCH ? ASYNC_STMT_FETCH : ASYNC_STMT_FREE)
                        : (MysqlAsyncOp)command;
        async_drive(a, 0);
        return 1;
    }
    if (!a->ready || a->events || a->result || (command != ASYNC_END && !!a->more != (command == ASYNC_NEXT)))
        return 0;
    if (command == ASYNC_QUERY || command == ASYNC_QUERY_TEXT || command == ASYNC_SEND ||
        command == ASYNC_DATABASE || command == ASYNC_CHARSET || command == ASYNC_LIST_FIELDS) {
        if (command == ASYNC_LIST_FIELDS) {
            // One counted span holds table + NUL + pattern. Keep both
            // C strings alive across waits, below the SDK's 128-byte cap.
            if (!text || length < 2 || length > 127 || !*text || enabled) return -4;
            const char *end = text + length;
            const char *sep = memchr(text, 0, length);
            if (!sep || memchr(sep + 1, 0, (size_t)(end - (sep + 1)))) return -4;
        }
        if (length > ULONG_MAX) return -2;
        // mysql_query_start takes a terminated C string. Reject truncated
        // commands before allocating or yielding to the connector.
        if (command == ASYNC_QUERY_TEXT && length && (!text || memchr(text, 0, length))) return -5;
        a->input = async_copy(text, length);
        if (!a->input) return -1;
        a->length = (unsigned long)length;
    } else if (command == ASYNC_RESET_CONNECTION) {
        if (a->statement) return -3;
        a->prepared_result = 0;
    } else if (command == ASYNC_REFRESH || command == ASYNC_DUMP_DEBUG) {
        if (length || enabled < 0 || enabled > 255 || (command == ASYNC_DUMP_DEBUG && enabled)) return -6;
    } else if (command == ASYNC_STATISTICS) {
        free(a->statistics);
        a->statistics = NULL;
        a->statistics_input = NULL;
    } else if (command != ASYNC_READ_REPLY && command != ASYNC_MULTI_STATEMENTS &&
               (command < ASYNC_NEXT || command > ASYNC_END)) {
        return 0;
    }
    if (command == ASYNC_QUERY || command == ASYNC_QUERY_TEXT || command == ASYNC_NEXT || command == ASYNC_READ_REPLY ||
        command == ASYNC_LIST_FIELDS) {
        a->result = calloc(1, sizeof(*a->result));
        if (!a->result) {
            async_release_args(a);
            return -1;
        }
        a->result->buffered = !enabled;
        if (command == ASYNC_READ_REPLY) a->awaiting_reply = 0;
        if (command != ASYNC_NEXT) a->prepared_result = 0;
        if (a->prepared_result) command = ASYNC_STMT_NEXT;
    }
    memset(&a->status, 0, sizeof(a->status));
    a->flag = a->rc = a->more = 0;
    if (command == ASYNC_END && a->statement) {
        a->end_after_stmt = 1;
        command = ASYNC_STMT_CLOSE;
    }
    a->enabled = enabled;
    a->op = (MysqlAsyncOp)command;
    async_drive(a, 0);
    return 1;
}

API void *xl_mysql_async_take(void *handle)
{
    MysqlAsync *a = handle;
    if (a->events) return NULL;
    MysqlQuery *q = a->result;
    if (q && !q->buffered && q->rows) return NULL;
    a->result = NULL;
    return q;
}

API void *xl_mysql_async_stream(void *handle)
{
    MysqlAsync *a = handle;
    MysqlQuery *q = a->result;
    return !a->events && q && !q->buffered && q->rows ? q : NULL;
}

API int xl_mysql_async_row(void *handle, int consume)
{
    MysqlQuery *q = xl_mysql_async_stream(handle);
    MysqlAsync *a = handle;
    if (!q || (!q->row && !a->row_ready)) return 0;
    if (consume) {
        a->row_ready = 0;
        q->row = NULL;
        q->lengths = NULL;
    }
    return 1;
}

API const char *xl_mysql_async_statistics(void *handle) { return ((MysqlAsync *)handle)->statistics; }
API void *xl_mysql_async_status(void *handle) { return &((MysqlAsync *)handle)->status; }
API void *xl_mysql_async_attributes(void *handle)
{
    MysqlAsync *a = handle;
    if (!a || !a->ready || a->events) return NULL;
    return xl_mysql_attributes_snapshot(a->client);
}

API void *xl_mysql_async_idle_client(void *handle)
{
    MysqlAsync *a = handle;
    if (!a || !a->ready || a->events || a->awaiting_reply || a->more || a->result) return NULL;
    return a->client;
}

API int64_t xl_mysql_async_timeout_seconds(void *handle)
{
    MysqlAsync *a = handle;
    if (!a || !(a->events & MYSQL_WAIT_TIMEOUT)) return -1;
    return mysql_get_timeout_value(a->client);
}

API int xl_mysql_async_ready(void *handle) { return ((MysqlAsync *)handle)->ready; }
API int xl_mysql_async_awaiting_reply(void *handle) { return ((MysqlAsync *)handle)->awaiting_reply; }
API int xl_mysql_async_more(void *handle) { return ((MysqlAsync *)handle)->more; }
API int xl_mysql_async_events(void *handle) { return ((MysqlAsync *)handle)->events; }

API int64_t xl_mysql_async_socket(void *handle)
{
    MysqlAsync *a = handle;
    return a->events ? (int64_t)mysql_get_socket(a->client) : -1;
}

API int64_t xl_mysql_async_timeout(void *handle)
{
    MysqlAsync *a = handle;
    if (!(a->events & MYSQL_WAIT_TIMEOUT)) return -1;
    uint64_t now = async_now();
    return a->deadline > now ? (int64_t)(a->deadline - now) : 0;
}

API int xl_mysql_async_resume(void *handle, int events)
{
    MysqlAsync *a = handle;
    if (!events || (events & ~a->events)) return 0;
    async_drive(a, events);
    return 1;
}

/* A caller's short polling interval is not a Connector/C timeout. Only
 * report TIMEOUT when the driver's own monotonic deadline expires. */
API int xl_mysql_async_poll(void *handle, int milliseconds)
{
    MysqlAsync *a = handle;
    int wanted = a->events, ready = 0;
    if (!wanted) return 0;
    int64_t remaining = xl_mysql_async_timeout(a);
    if (!remaining) return MYSQL_WAIT_TIMEOUT;
    if (remaining > 0 && remaining < milliseconds) milliseconds = (int)remaining;
    my_socket fd = mysql_get_socket(a->client);
    if (fd == (my_socket)-1 || milliseconds < 0) return -1;
#ifdef _WIN32
    fd_set reads, writes, errors;
    FD_ZERO(&reads);
    FD_ZERO(&writes);
    FD_ZERO(&errors);
    if (wanted & MYSQL_WAIT_READ) FD_SET(fd, &reads);
    if (wanted & MYSQL_WAIT_WRITE) FD_SET(fd, &writes);
    if (wanted & MYSQL_WAIT_EXCEPT) FD_SET(fd, &errors);
    struct timeval timeout = {milliseconds / 1000, (milliseconds % 1000) * 1000};
    int rc = select(0, &reads, &writes, &errors, &timeout);
    if (rc < 0) return WSAGetLastError() == WSAEINTR ? 0 : -1;
    if (FD_ISSET(fd, &reads)) ready |= MYSQL_WAIT_READ;
    if (FD_ISSET(fd, &writes)) ready |= MYSQL_WAIT_WRITE;
    if (FD_ISSET(fd, &errors)) ready |= MYSQL_WAIT_EXCEPT;
#else
    struct pollfd p = {fd, 0, 0};
    if (wanted & MYSQL_WAIT_READ) p.events |= POLLIN;
    if (wanted & MYSQL_WAIT_WRITE) p.events |= POLLOUT;
    if (wanted & MYSQL_WAIT_EXCEPT) p.events |= POLLPRI;
    int rc = poll(&p, 1, milliseconds);
    if (rc < 0) return errno == EINTR ? 0 : -1;
    if (p.revents & POLLNVAL) return -1;
    if (p.revents & POLLIN) ready |= MYSQL_WAIT_READ;
    if (p.revents & POLLOUT) ready |= MYSQL_WAIT_WRITE;
    if (p.revents & POLLPRI) ready |= MYSQL_WAIT_EXCEPT;
    if (p.revents & (POLLERR | POLLHUP))
        ready |= wanted & (MYSQL_WAIT_READ | MYSQL_WAIT_WRITE | MYSQL_WAIT_EXCEPT);
#endif
    if (!ready && xl_mysql_async_timeout(a) == 0) return MYSQL_WAIT_TIMEOUT;
    return ready;
}

API void xl_mysql_async_destroy(void *handle)
{
    MysqlAsync *a = handle;
    if (!a) return;
    if (a->events || a->awaiting_reply || (a->result && !a->result->buffered && a->result->rows)) {
        // Abandon unread replies and streams without synchronously draining the wire.
        my_socket fd = mysql_get_socket(a->client);
        if (fd != (my_socket)-1) shutdown(fd, 2);
    }
    if (a->events) {
        /* Interrupt I/O, then unwind the suspended stack before releasing
         * its input buffers or calling mysql_close. Do not start another
         * operation when a cancelled connect or query returns. */
        do {
            int events = a->events;
            a->events = async_call(a, events & MYSQL_WAIT_TIMEOUT ? MYSQL_WAIT_TIMEOUT : events);
        } while (a->events);
        if (a->op == ASYNC_END) a->client = NULL;
        if (a->op == ASYNC_DISCARD) a->result->rows = NULL;
        if (a->op == ASYNC_STMT_CLOSE) async_statement_release(a);
        if (a->op == ASYNC_STMT_BATCH) restore_batch(a->statement, a->result, &a->batch);
    }
    xl_mysql_dispose(a->result);
    while (a->statement) {
        MysqlStatement *s = a->statement;
        a->statement = s->next;
        xl_mysql_statement_close(s);
    }
    if (a->client) mysql_close(a->client);
    free(a->statistics);
    async_release_args(a);
    free(a);
}

// Consume the handle on every path. The socket backend in Connector/C 3.4.11
// returns -1 even after shutdown. Preserve its result and still unwind the
// suspended operation and dispose all owned objects through normal teardown.
API int xl_mysql_async_cancel_and_close(void *handle)
{
    MysqlAsync *a = handle;
    int rc = mariadb_cancel(a ? a->client : NULL);
    xl_mysql_async_destroy(a);
    return rc;
}
