#ifndef _WIN32
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#else
#include <winsock2.h>
#include <windows.h>
#endif

#include <mysql.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/mysql_binding_abi.h"

#if defined(_WIN32) && defined(XL_SERVICE_BUILD_DLL)
#define API __declspec(dllexport)
#else
#define API
#endif

typedef struct MysqlStatement MysqlStatement;
typedef struct MysqlQuery MysqlQuery;

typedef struct {
    MYSQL *client;
    MysqlStatement *statements;
    MysqlQuery *active;
    int connected;
    char error[512];
} MysqlConnection;

typedef struct {
    unsigned long length;
    my_bool is_null;
    my_bool truncated;
    char prefix[64];
} MysqlCell;

struct MysqlQuery {
    MysqlConnection *session;
    int buffered;
    int pending_read;
    MYSQL_ROW_OFFSET bookmark;
    int marked;
    int exhausted;
    MYSQL_RES *rows;
    MYSQL_ROW row;
    const unsigned long *lengths;
    uint64_t affected;
    uint64_t insert_id;
    unsigned int warnings;
    MYSQL_STMT *stmt;
    MysqlStatement *owner;
    MysqlCell *cells;
    int owns_stmt;
    int executed;
    int single_set;
    int field_list;
    unsigned int error_code;
    char sqlstate[6];
    char error[512];
};

static int library_error;

#ifdef _WIN32
static INIT_ONCE library_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK initialize_library(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
    (void)once;
    (void)parameter;
    (void)context;
    library_error = mysql_library_init(0, NULL, NULL);
    return TRUE;
}

static int ensure_library(void)
{
    return !InitOnceExecuteOnce(&library_once, initialize_library, NULL, NULL) || library_error;
}
#else
static pthread_once_t library_once = PTHREAD_ONCE_INIT;

static void initialize_library(void)
{
    library_error = mysql_library_init(0, NULL, NULL);
}

static int ensure_library(void)
{
    return pthread_once(&library_once, initialize_library) || library_error;
}
#endif

static void copy_error(MysqlQuery *query, unsigned int code, const char *state, const char *message)
{
    query->error_code = code ? code : 1;
    snprintf(query->sqlstate, sizeof(query->sqlstate), "%s", state);
    snprintf(query->error, sizeof(query->error), "%s", message);
}

#include "mysql_plugins.inc"
#include "mysql_attributes.inc"
#include "mysql_binlog.inc"
#include "mysql_dynamic.inc"
#include "mysql_charset.inc"
#include "mysql_statement.inc"

#ifndef _WIN32
static int configure_plugins(MYSQL *client)
{
    static const char module_anchor;
    Dl_info module;
    if (!dladdr(&module_anchor, &module)) return 0;
    const char *slash = strrchr(module.dli_fname, '/');
    if (!slash) return 0;
    char *directory = strndup(module.dli_fname, (size_t)(slash - module.dli_fname));
    if (!directory) return 1;
    int result = mysql_options(client, MYSQL_PLUGIN_DIR, directory);
    free(directory);
    return result;
}
#endif

typedef struct {
    const char *ca, *directory, *cert, *key, *ciphers;
} MysqlTls;

/* Connector/C copies these strings into its options before the first I/O.
 * Require a trust file even for local TCP, where the driver otherwise
 * applies its special local peer rules. */
static int install_tls(MYSQL *client, const char *host, const char *path, const MysqlTls *tls)
{
    if (!host || !*host || !path || *path || !tls->ca || !*tls->ca || !tls->directory ||
        !tls->cert || !tls->key || !tls->ciphers || ((tls->cert[0] == 0) != (tls->key[0] == 0))) return -1;
    const char *library = NULL;
    unsigned int protocol = MYSQL_PROTOCOL_TCP;
    my_bool verify = 1;
    if (mariadb_get_infov(client, MARIADB_TLS_LIBRARY, &library) ||
        !library || !*library || !strcmp(library, "Off")) return -1;
    return mysql_options(client, MYSQL_OPT_PROTOCOL, &protocol) ||
           mysql_ssl_set(client, *tls->key ? tls->key : NULL, *tls->cert ? tls->cert : NULL,
                         tls->ca, *tls->directory ? tls->directory : NULL,
                         *tls->ciphers ? tls->ciphers : NULL) ||
           mysql_options(client, MYSQL_OPT_SSL_VERIFY_SERVER_CERT, &verify);
}

static int negotiated_tls(MYSQL *client)
{
    const char *cipher = mysql_get_ssl_cipher(client);
    return cipher && *cipher;
}

static void *open_configured(const char *host, unsigned int port, const char *user, const char *password,
                             const char *database, const char *socket_path, unsigned int timeout, void *attributes,
                             const MysqlTls *tls)
{
    MysqlConnection *connection = calloc(1, sizeof(*connection));
    if (!connection) return NULL;
    if (ensure_library()) {
        snprintf(connection->error, sizeof(connection->error), "Unable to initialize MySQL Connector/C");
        return connection;
    }
    connection->client = mysql_init(NULL);
    if (!connection->client) return connection;
    MYSQL *client = connection->client;
    if (tls && install_tls(client, host, socket_path, tls)) {
        snprintf(connection->error, sizeof(connection->error), "Cannot configure MySQL TLS");
        return connection;
    }
    int option_error = mysql_options(client, MYSQL_OPT_CONNECT_TIMEOUT, &timeout);
#ifndef _WIN32
    if (!option_error) option_error = configure_plugins(client);
#endif
    if (install_attributes(client, attributes)) {
        snprintf(connection->error, sizeof(connection->error), "Cannot copy MySQL connection attributes");
        return connection;
    }
    if (option_error ||
        !mysql_real_connect(client, host, user, password, *database ? database : NULL,
                            port, *socket_path ? socket_path : NULL, CLIENT_MULTI_RESULTS | CLIENT_PS_MULTI_RESULTS) ||
        (tls && !negotiated_tls(client)) || mysql_set_character_set(client, "utf8mb4")) {
        const char *reason = mysql_error(client);
        snprintf(connection->error, sizeof(connection->error), "%s",
                 *reason ? reason : "MySQL connection setup failed");
        return connection;
    }
    connection->connected = 1;
    return connection;
}

API void *xl_mysql_open_attributes(const char *host, unsigned int port, const char *user, const char *password,
                        const char *database, const char *socket_path, unsigned int timeout, void *attributes)
{
    return open_configured(host, port, user, password, database, socket_path, timeout, attributes, NULL);
}

API void *xl_mysql_open_tls(const char *host, unsigned int port, const char *user, const char *password,
                            const char *database, const char *socket_path, unsigned int timeout, void *attributes,
                            const char *ca, const char *directory, const char *cert,
                            const char *key, const char *ciphers)
{
    const MysqlTls tls = {ca, directory, cert, key, ciphers};
    return open_configured(host, port, user, password, database, socket_path, timeout, attributes, &tls);
}

API void *xl_mysql_open(const char *host, unsigned int port, const char *user, const char *password,
                        const char *database, const char *socket_path, unsigned int timeout)
{
    return xl_mysql_open_attributes(host, port, user, password, database, socket_path, timeout, NULL);
}

API void xl_mysql_close(void *handle)
{
    MysqlConnection *connection = handle;
    if (!connection) return;
    if (connection->active) xl_mysql_finish(connection->active);
    while (connection->statements) detach_statement(connection->statements);
    if (connection->client) mysql_close(connection->client);
    free(connection);
}

API int xl_mysql_ready(void *handle)
{
    MysqlConnection *connection = handle;
    return connection && connection->connected;
}

/* Both operations replace server session state. Reject even a second
 * attempt before the driver can clear its transaction flags. */
static int session_change_status(MYSQL *client)
{
    unsigned int status = 0;
    if (!client || !client->extension ||
        mariadb_get_infov(client, MARIADB_CONNECTION_SERVER_STATUS, &status)) return -3;
    if ((status & (SERVER_STATUS_IN_TRANS | SERVER_STATUS_IN_TRANS_READONLY)) ||
        !(status & SERVER_STATUS_AUTOCOMMIT)) return -2;
    return 0;
}

API int xl_mysql_replica_ready(void *handle)
{
    MysqlConnection *connection = handle;
    if (!connection || !connection->connected || connection->active || connection->statements) return -1;
    return session_change_status(connection->client);
}

API int xl_mysql_change_user(void *handle, const char *user, const char *password, const char *database)
{
    MysqlConnection *connection = handle;
    /* The connector invalidates statements even when authentication fails. */
    if (!connection || !connection->connected || connection->active || connection->statements) return -1;
    int status = session_change_status(connection->client);
    if (status) return status;
    return mysql_change_user(connection->client, user, password, database && *database ? database : NULL) ? 1 : 0;
}

API int xl_mysql_reconnect(void *handle)
{
    MysqlConnection *connection = handle;
    if (!connection || !connection->connected || connection->active || connection->statements) return -1;
    MYSQL *client = connection->client;
    int status = session_change_status(client);
    if (status) return status;

    /* This option also controls automatic retries. Enable it only while
     * replacing the session and restore it on both driver return paths. */
    my_bool previous = 0, enable = 1;
    if (mysql_get_option(client, MYSQL_OPT_RECONNECT, &previous) ||
        mysql_options(client, MYSQL_OPT_RECONNECT, &enable)) return -3;
    int failed = mariadb_reconnect(client);
    if (mysql_options(client, MYSQL_OPT_RECONNECT, &previous)) return -3;
    return failed ? 1 : 0;
}

API int xl_mysql_reset_connection(void *handle)
{
    MysqlConnection *connection = handle;
    /* COM_RESET_CONNECTION invalidates every native prepared statement.
     * Do not leave an xlang statement or row stream pointing to stale data. */
    if (!connection || !connection->connected || connection->active || connection->statements) return -1;
    return mysql_reset_connection(connection->client);
}

API const char *xl_mysql_statistics(void *handle)
{
    MysqlConnection *connection = handle;
    if (!connection || !connection->connected || connection->active) return NULL;
    MYSQL *client = connection->client;
    const char *value = mysql_stat(client);
    /* Connector/C can return its error buffer even if the command failed. */
    return mysql_errno(client) ? NULL : value;
}

API void *xl_mysql_client(void *handle) { return ((MysqlConnection *)handle)->client; }

API const char *xl_mysql_connection_error(void *handle)
{
    MysqlConnection *connection = handle;
    return connection && connection->error[0] ? connection->error : "Unable to allocate MySQL connection";
}

static enum enum_mysql_set_option multi_option(int enabled)
{
    return enabled ? MYSQL_OPTION_MULTI_STATEMENTS_ON : MYSQL_OPTION_MULTI_STATEMENTS_OFF;
}

API int xl_mysql_multi_statements(void *client, int enabled)
{
    return mysql_set_server_option(client, multi_option(enabled));
}

// db/table listings use a 255-byte SQL buffer in the pinned Connector/C.
// A field listing sends table + NUL + pattern in a 128-byte protocol buffer.
API void *xl_mysql_list(void *handle, int kind, const char *table, const char *pattern)
{
    MysqlConnection *session = handle;
    MysqlQuery *q = calloc(1, sizeof(*q));
    if (!q) return NULL;
    if (!session || !session->connected || session->active || !table || !pattern ||
        kind < 0 || kind > 4 || (kind >= 3 && (*table || *pattern)) ||
        (kind == 2 && (!*table || strlen(table) > 126 || strlen(pattern) > 126 - strlen(table))) ||
        (kind != 2 && (strpbrk(pattern, "'\\") || strlen(pattern) > (kind == 0 ? 232u : 235u)))) {
        copy_error(q, 1, "HY000", "Invalid MySQL catalog request");
        return q;
    }
    MYSQL *client = session->client;
    if (kind == 0) q->rows = mysql_list_dbs(client, pattern);
    else if (kind == 1) q->rows = mysql_list_tables(client, pattern);
    else if (kind == 3) {
        // Fixed SQL only. User-supplied SQL always goes through a length-aware API.
        if (!mysql_query(client, "SHOW PROCESSLIST")) q->rows = mysql_store_result(client);
    } else if (kind == 4) {
        q->rows = mysql_list_processes(client);
    } else {
        q->rows = mysql_list_fields(client, table, pattern);
        q->field_list = q->rows != NULL;
    }
    if (q->rows) q->warnings = mysql_warning_count(client);
    else if (mysql_errno(client)) copy_error(q, mysql_errno(client), mysql_sqlstate(client), mysql_error(client));
    else copy_error(q, 1, "HY000", "Missing MySQL catalog result");
    return q;
}

// Copy immediately while MYSQL_FIELD is owned by the result. Defaults
// are C strings (Connector/C deliberately sets def_length to zero).
API int xl_mysql_field_data(void *handle, int kind, void **data, size_t *size)
{
    MYSQL_FIELD *field = handle;
    MARIADB_CONST_STRING value = {0};
    *data = NULL;
    *size = 0;
    if (!field || kind < 0 || kind > 2) return -1;
    if (kind == 0) {
        if (!field->def) return 0;
        value.str = field->def;
        value.length = strlen(value.str);
    } else {
        enum mariadb_field_attr_t type = kind == 1 ? MARIADB_FIELD_ATTR_DATA_TYPE_NAME : MARIADB_FIELD_ATTR_FORMAT_NAME;
        if (mariadb_field_attr(&value, field, type) || !value.str) return 0;
    }
    void *copy = malloc(value.length ? value.length : 1);
    if (!copy) return -1;
    memcpy(copy, value.str, value.length);
    *data = copy;
    *size = value.length;
    return 1;
}

static void *run_query(void *handle, const char *sql, size_t length, int terminated)
{
    MYSQL *client = ((MysqlConnection *)handle)->client;
    MysqlQuery *query = calloc(1, sizeof(*query));
    if (!query) return NULL;
    if (length > ULONG_MAX) {
        copy_error(query, 1, "HY000", "MySQL query exceeds Connector/C length range");
    } else if (terminated ? mysql_query(client, sql)
                          : mysql_real_query(client, sql, (unsigned long)length)) {
        copy_error(query, mysql_errno(client), mysql_sqlstate(client), mysql_error(client));
    } else if (mysql_field_count(client)) {
        query->rows = mysql_store_result(client);
        if (!query->rows) copy_error(query, mysql_errno(client), mysql_sqlstate(client), mysql_error(client));
    } else {
        query->affected = mysql_affected_rows(client);
    }
    if (!query->error_code) {
        query->insert_id = mysql_insert_id(client);
        query->warnings = mysql_warning_count(client);
    }
    while (mysql_more_results(client)) {
        int next = mysql_next_result(client);
        if (next < 0) break;
        if (next > 0) {
            copy_error(query, mysql_errno(client), mysql_sqlstate(client), mysql_error(client));
            break;
        }
        MYSQL_RES *extra = mysql_store_result(client);
        if (extra) {
            mysql_free_result(extra);
        } else if (mysql_field_count(client)) {
            copy_error(query, mysql_errno(client), mysql_sqlstate(client), mysql_error(client));
            break;
        }
    }
    return query;
}

API void *xl_mysql_query(void *handle, const char *sql, size_t length)
{
    return run_query(handle, sql, length, 0);
}

API void *xl_mysql_query_text(void *handle, const char *sql)
{
    return run_query(handle, sql, strlen(sql), 1);
}

#include "mysql_local_input.inc"

static MysqlQuery *execute_text_parameters(void *handle, const char *sql, const char *const *parameters,
                                           int count, int direct)
{
    MYSQL *client = ((MysqlConnection *)handle)->client;
    MysqlQuery *query = calloc(1, sizeof(*query));
    if (!query) return NULL;
    MYSQL_STMT *statement = mysql_stmt_init(client);
    if (!statement) {
        copy_error(query, mysql_errno(client), mysql_sqlstate(client), mysql_error(client));
        return query;
    }

    MYSQL_BIND *bind = NULL;
    size_t length = strlen(sql);
    if (length > ULONG_MAX) {
        copy_error(query, 1, "HY000", "MySQL query exceeds Connector/C length range");
        goto done;
    }
    if (count < 0 || count > 65535 || (count && !parameters)) {
        copy_error(query, 1, "07001", "Invalid MySQL parameter list");
        goto done;
    }
    if (direct) {
        /* The server has not described the placeholders yet. Connector/C
         * needs the prebind count before mysql_stmt_bind_param. */
        unsigned int n = (unsigned int)count;
        if (mysql_stmt_attr_set(statement, STMT_ATTR_PREBIND_PARAMS, &n)) goto failed;
    } else {
        if (mysql_stmt_prepare(statement, sql, (unsigned long)length)) goto failed;
        if ((unsigned long)count != mysql_stmt_param_count(statement)) {
            copy_error(query, 1, "07001", "MySQL parameter count does not match the prepared statement");
            goto done;
        }
    }
    if (count) {
        bind = calloc((size_t)count, sizeof(*bind));
        if (!bind) {
            copy_error(query, 1, "HY001", "Unable to allocate MySQL parameter descriptors");
            goto done;
        }
        for (int i = 0; i < count; ++i) {
            if (!parameters[i]) {
                bind[i].buffer_type = MYSQL_TYPE_NULL;
                continue;
            }
            size_t bytes = strlen(parameters[i]);
            if (bytes > ULONG_MAX) {
                copy_error(query, 1, "22001", "MySQL parameter exceeds Connector/C length range");
                goto done;
            }
            bind[i].buffer_type = MYSQL_TYPE_STRING;
            bind[i].buffer = (void *)parameters[i];
            bind[i].buffer_length = (unsigned long)bytes;
        }
        if (mysql_stmt_bind_param(statement, bind)) goto failed;
    }
    if (direct) {
        if (mariadb_stmt_execute_direct(statement, sql, length)) goto failed;
        query->stmt = statement;
        query->executed = 1;
        read_statement_result(query, statement);
    } else {
        execute_bound(query, statement);
    }
    goto done;

failed:
    copy_error(query, mysql_stmt_errno(statement), mysql_stmt_sqlstate(statement), mysql_stmt_error(statement));
done:
    query->stmt = statement;
    query->owns_stmt = 1;
    free(bind);
    return query;
}

API void *xl_mysql_execute_text(void *handle, const char *sql, const char *const *parameters, int count)
{
    return execute_text_parameters(handle, sql, parameters, count, 0);
}

API void *xl_mysql_execute_direct(void *handle, const char *sql, const char *const *parameters, int count)
{
    return execute_text_parameters(handle, sql, parameters, count, 1);
}

API unsigned int xl_mysql_code(void *handle) { return ((MysqlQuery *)handle)->error_code; }
API uint64_t xl_mysql_affected(void *handle) { return ((MysqlQuery *)handle)->affected; }
API uint64_t xl_mysql_insert_id(void *handle) { return ((MysqlQuery *)handle)->insert_id; }
API unsigned int xl_mysql_warnings(void *handle) { return ((MysqlQuery *)handle)->warnings; }
API const char *xl_mysql_state(void *handle) { return ((MysqlQuery *)handle)->sqlstate; }
API const char *xl_mysql_error(void *handle) { return ((MysqlQuery *)handle)->error; }

// Only COM_FIELD_LIST supplies default values. In particular a SELECT
// column can name a table column with a default but has no default itself.
API int xl_mysql_field_list(void *handle)
{
    MysqlQuery *query = handle;
    return query && query->field_list;
}

API unsigned int xl_mysql_columns(void *handle)
{
    MysqlQuery *query = handle;
    return query->rows && !query->error_code ? mysql_num_fields(query->rows) : 0;
}

API const char *xl_mysql_column(void *handle, unsigned int column)
{
    MysqlQuery *query = handle;
    return mysql_fetch_fields(query->rows)[column].name;
}

API void *xl_mysql_field(void *handle, unsigned int column)
{
    MysqlQuery *query = handle;
    if (query->stmt) {
        MYSQL_FIELD *fields = mariadb_stmt_fetch_fields(query->stmt);
        if (fields && column < mysql_stmt_field_count(query->stmt)) return fields + column;
    }
    return mysql_fetch_field_direct(query->rows, column);
}

API const char *xl_mysql_org_name(void *field) { return ((MYSQL_FIELD *)field)->org_name; }
API const char *xl_mysql_table(void *field) { return ((MYSQL_FIELD *)field)->table; }
API const char *xl_mysql_org_table(void *field) { return ((MYSQL_FIELD *)field)->org_table; }
API const char *xl_mysql_database(void *field) { return ((MYSQL_FIELD *)field)->db; }
API const char *xl_mysql_catalog(void *field) { return ((MYSQL_FIELD *)field)->catalog; }
API unsigned int xl_mysql_field_type(void *field) { return ((MYSQL_FIELD *)field)->type; }
API unsigned int xl_mysql_field_flags(void *field) { return ((MYSQL_FIELD *)field)->flags; }
API unsigned int xl_mysql_charset(void *field) { return ((MYSQL_FIELD *)field)->charsetnr; }
API unsigned int xl_mysql_decimals(void *field) { return ((MYSQL_FIELD *)field)->decimals; }
API uint64_t xl_mysql_width(void *field) { return ((MYSQL_FIELD *)field)->length; }
API uint64_t xl_mysql_max_length(void *field) { return ((MYSQL_FIELD *)field)->max_length; }

API int xl_mysql_next(void *handle)
{
    MysqlQuery *query = handle;
    if (!query->rows || query->error_code) return 0;
    if (query->stmt) {
        int rc = mysql_stmt_fetch(query->stmt);
        if (!rc || rc == MYSQL_DATA_TRUNCATED) return 1;
        if (rc != MYSQL_NO_DATA) statement_error(query, query->stmt);
        return 0;
    }
    query->row = mysql_fetch_row(query->rows);
    if (!query->row && query->session && !query->buffered) {
        MYSQL *client = query->session->client;
        if (mysql_errno(client)) copy_error(query, mysql_errno(client), mysql_sqlstate(client), mysql_error(client));
    }
    query->lengths = query->row ? mysql_fetch_lengths(query->rows) : NULL;
    return query->row != NULL;
}

API int xl_mysql_null(void *handle, unsigned int column)
{
    MysqlQuery *q = handle;
    return q->stmt ? q->cells[column].is_null : q->row[column] == NULL;
}

API size_t xl_mysql_length(void *handle, unsigned int column)
{
    MysqlQuery *q = handle;
    return q->stmt ? q->cells[column].length : q->lengths[column];
}

API void *xl_mysql_copy(void *handle, unsigned int column)
{
    MysqlQuery *query = handle;
    size_t length = xl_mysql_length(handle, column);
    void *copy = malloc(length ? length : 1);
    if (!copy || !length) return copy;
    if (!query->stmt) {
        memcpy(copy, query->row[column], length);
    } else if (length <= sizeof(query->cells[column].prefix)) {
        memcpy(copy, query->cells[column].prefix, length);
    } else {
        MYSQL_BIND full = {0};
        unsigned long received = 0;
        my_bool truncated = 0;
        full.buffer_type = MYSQL_TYPE_STRING;
        full.buffer = copy;
        full.buffer_length = (unsigned long)length;
        full.length = &received;
        full.error = &truncated;
        if (mysql_stmt_fetch_column(query->stmt, &full, column, 0)) {
            statement_error(query, query->stmt);
        } else if (truncated || received != length) {
            copy_error(query, 1, "22001", "Incomplete MySQL column");
        }
        if (query->error_code) {
            free(copy);
            return NULL;
        }
    }
    return copy;
}

API void xl_mysql_dispose(void *handle)
{
    MysqlQuery *query = handle;
    if (!query) return;
    xl_mysql_finish(query);
    if (query->owns_stmt) mysql_stmt_close(query->stmt);
    free(query->cells);
    free(query);
}

API void xl_mysql_free(void *data) { free(data); }

/* Only inspect a caller-provided text row, independent of any session.
 * The driver advances without a bound and returns the low 32 bits for 0xfe.
 * Give it a private header and recover the full unsigned wire length. */
API int xl_mysql_field_length(const char *row, size_t length, size_t offset, int copy,
                              size_t *next, uint64_t *value, unsigned long *raw, void **field)
{
    *field = NULL;
    *next = 0;
    *value = 0;
    *raw = 0;
    if (!row || offset >= length) return -2;
    unsigned marker = (unsigned char)row[offset];
    if (marker == 255) return -2;
    size_t width = marker < 252 ? 1 : marker == 252 ? 3 : marker == 253 ? 4 : 9;
    if (width > length - offset) return -2;
    unsigned char header[9] = {0};
    memcpy(header, row + offset, width);
    unsigned char *cursor = header;
    unsigned long driver = mysql_net_field_length(&cursor);
    if (cursor != header + width) return -1;

    size_t start = offset + width;
    uint64_t size = marker == 251 ? 0 : driver;
    if (width == 9) {
        size = (uint32_t)driver;
        for (unsigned i = 4; i < 8; ++i)
            size |= (uint64_t)header[i + 1] << (i * 8);
    }
    if (copy && marker != 251) {
        if (size > length - start) return -2;
        *field = malloc(size ? (size_t)size : 1);
        if (!*field) return -1;
        if (size) memcpy(*field, row + start, (size_t)size);
        start += (size_t)size;
    }
    *value = size;
    *raw = driver;
    *next = start;
    return marker == 251 ? 0 : 1;
}

// One driver scope per native thread, independent of the process-wide
// library initializer. Nested calls borrow the outer initialization.
static _Thread_local int thread_depth;

API int xl_mysql_thread_enter(void)
{
    if (thread_depth == INT_MAX) return 0;
    if (!thread_depth && (ensure_library() || mysql_thread_init())) return 0;
    ++thread_depth;
    return 1;
}

API void xl_mysql_thread_leave(void)
{
    if (thread_depth && !--thread_depth) mysql_thread_end();
}

API int xl_mysql_thread_depth(void)
{
    return thread_depth;
}

API int xl_mysql_driver_info(int *thread_safe, int *embedded, unsigned long *packet, unsigned long *buffer)
{
    *thread_safe = *embedded = 0;
    *packet = *buffer = 0;
    if (ensure_library()) return 0;
    const MYSQL_PARAMETERS *params = mysql_get_parameters();
    if (!params || !params->p_max_allowed_packet || !params->p_net_buffer_length) return 0;
    *thread_safe = mysql_thread_safe() != 0;
    *embedded = mysql_embedded() != 0;
    *packet = *params->p_max_allowed_packet;
    *buffer = *params->p_net_buffer_length;
    return 1;
}

API int xl_mysql_metrics(void *client, unsigned *status, unsigned long *server, unsigned long *extended,
                         unsigned long *requested, size_t *received, size_t *sent)
{
    MYSQL *c = client;
    *status = 0;
    *server = *extended = *requested = 0;
    *received = *sent = 0;
    /* Connector/C dereferences extension and pvio without checking for a lost connection. */
    if (!c || !c->extension || !c->net.pvio) return 0;
    return !mariadb_get_infov(c, MARIADB_CONNECTION_SERVER_STATUS, status) &&
           !mariadb_get_infov(c, MARIADB_CONNECTION_SERVER_CAPABILITIES, server) &&
           !mariadb_get_infov(c, MARIADB_CONNECTION_EXTENDED_SERVER_CAPABILITIES, extended) &&
           !mariadb_get_infov(c, MARIADB_CONNECTION_CLIENT_CAPABILITIES, requested) &&
           !mariadb_get_infov(c, MARIADB_CONNECTION_BYTES_READ, received) &&
           !mariadb_get_infov(c, MARIADB_CONNECTION_BYTES_SENT, sent);
}

#include "mysql_async.inc"
