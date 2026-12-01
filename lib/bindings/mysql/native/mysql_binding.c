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

#if defined(_WIN32) && defined(XL_SERVICE_BUILD_DLL)
#define API __declspec(dllexport)
#else
#define API
#endif

typedef struct {
    MYSQL *client;
    int connected;
    char error[512];
} MysqlConnection;

typedef struct {
    MYSQL_RES *rows;
    MYSQL_ROW row;
    const unsigned long *lengths;
    uint64_t affected;
    unsigned int error_code;
    char sqlstate[6];
    char error[512];
} MysqlQuery;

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

API void *xl_mysql_open(const char *host, unsigned int port, const char *user, const char *password,
                        const char *database, const char *socket_path, unsigned int timeout)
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
    int option_error = mysql_options(client, MYSQL_OPT_CONNECT_TIMEOUT, &timeout);
#ifndef _WIN32
    if (!option_error) option_error = configure_plugins(client);
#endif
    if (option_error ||
        !mysql_real_connect(client, host, user, password, *database ? database : NULL,
                            port, *socket_path ? socket_path : NULL, 0) ||
        mysql_set_character_set(client, "utf8mb4")) {
        snprintf(connection->error, sizeof(connection->error), "%s", mysql_error(client));
        return connection;
    }
    connection->connected = 1;
    return connection;
}

API void xl_mysql_close(void *handle)
{
    MysqlConnection *connection = handle;
    if (!connection) return;
    if (connection->client) mysql_close(connection->client);
    free(connection);
}

API int xl_mysql_ready(void *handle)
{
    MysqlConnection *connection = handle;
    return connection && connection->connected;
}

API const char *xl_mysql_connection_error(void *handle)
{
    MysqlConnection *connection = handle;
    return connection && connection->error[0] ? connection->error : "Unable to allocate MySQL connection";
}

API void *xl_mysql_query(void *handle, const char *sql, size_t length)
{
    MYSQL *client = ((MysqlConnection *)handle)->client;
    MysqlQuery *query = calloc(1, sizeof(*query));
    if (!query) return NULL;
    if (length > ULONG_MAX) {
        copy_error(query, 1, "HY000", "MySQL query exceeds Connector/C length range");
    } else if (mysql_real_query(client, sql, (unsigned long)length)) {
        copy_error(query, mysql_errno(client), mysql_sqlstate(client), mysql_error(client));
    } else if (mysql_field_count(client)) {
        query->rows = mysql_store_result(client);
        if (!query->rows) copy_error(query, mysql_errno(client), mysql_sqlstate(client), mysql_error(client));
    } else {
        query->affected = mysql_affected_rows(client);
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

API void *xl_mysql_execute_text(void *handle, const char *sql, const char *const *parameters, int count)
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
    if (mysql_stmt_prepare(statement, sql, (unsigned long)length)) goto failed;
    if ((unsigned long)count != mysql_stmt_param_count(statement)) {
        copy_error(query, 1, "07001", "MySQL parameter count does not match the prepared statement");
        goto done;
    }
    if (mysql_stmt_field_count(statement)) {
        copy_error(query, 1, "HY000", "executePrepared accepts statements without a result set");
        goto done;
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
    if (mysql_stmt_execute(statement)) goto failed;
    query->affected = mysql_stmt_affected_rows(statement);
    goto done;

failed:
    copy_error(query, mysql_stmt_errno(statement), mysql_stmt_sqlstate(statement), mysql_stmt_error(statement));
done:
    mysql_stmt_close(statement);
    free(bind);
    return query;
}

API unsigned int xl_mysql_code(void *handle) { return ((MysqlQuery *)handle)->error_code; }
API uint64_t xl_mysql_affected(void *handle) { return ((MysqlQuery *)handle)->affected; }
API const char *xl_mysql_state(void *handle) { return ((MysqlQuery *)handle)->sqlstate; }
API const char *xl_mysql_error(void *handle) { return ((MysqlQuery *)handle)->error; }

API unsigned int xl_mysql_columns(void *handle)
{
    MysqlQuery *query = handle;
    return query->rows ? mysql_num_fields(query->rows) : 0;
}

API const char *xl_mysql_column(void *handle, unsigned int column)
{
    MysqlQuery *query = handle;
    return mysql_fetch_fields(query->rows)[column].name;
}

API int xl_mysql_next(void *handle)
{
    MysqlQuery *query = handle;
    query->row = query->rows ? mysql_fetch_row(query->rows) : NULL;
    query->lengths = query->row ? mysql_fetch_lengths(query->rows) : NULL;
    return query->row != NULL;
}

API int xl_mysql_null(void *handle, unsigned int column) { return ((MysqlQuery *)handle)->row[column] == NULL; }
API size_t xl_mysql_length(void *handle, unsigned int column) { return ((MysqlQuery *)handle)->lengths[column]; }

API void *xl_mysql_copy(void *handle, unsigned int column)
{
    MysqlQuery *query = handle;
    size_t length = query->lengths[column];
    void *copy = malloc(length ? length : 1);
    if (copy && length) memcpy(copy, query->row[column], length);
    return copy;
}

API void xl_mysql_dispose(void *handle)
{
    MysqlQuery *query = handle;
    if (query->rows) mysql_free_result(query->rows);
    free(query);
}

API void xl_mysql_free(void *data) { free(data); }
