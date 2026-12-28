/* Build alone from the development tree. Only fail allocations in the bridge,
 * never in Connector/C, the C runtime, or the test server. */
#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#endif
#include <mysql.h>

static int reject_reconnect, reconnect_calls;
static my_bool test_reconnect_driver(MYSQL *client)
{
    my_bool enabled = 0;
    assert(!mysql_get_option(client, MYSQL_OPT_RECONNECT, &enabled) && enabled);
    reconnect_calls++;
    return reject_reconnect ? 1 : mariadb_reconnect(client);
}

static unsigned int fail_after;
static void *owned[64];
static size_t live;

static void *record_alloc(void *address)
{
    if (address) {
        assert(live < sizeof(owned) / sizeof(*owned));
        owned[live++] = address;
    }
    return address;
}

static void *test_malloc(size_t size)
{
    if (fail_after && !--fail_after) return NULL;
    return record_alloc(malloc(size));
}

static void *test_calloc(size_t n, size_t size)
{
    if (fail_after && !--fail_after) return NULL;
    return record_alloc(calloc(n, size));
}

static void test_free(void *address)
{
    for (size_t i = 0; i < live; ++i) {
        if (address == owned[i]) {
            owned[i] = owned[--live];
            owned[live] = NULL;
            break;
        }
    }
    free(address);
}

static int failed_thread_start, thread_starts, thread_ends;

static my_bool test_thread_init(void)
{
    ++thread_starts;
    return failed_thread_start ? 1 : mysql_thread_init();
}

static void test_thread_end(void)
{
    ++thread_ends;
    mysql_thread_end();
}

#define mysql_thread_init test_thread_init
#define mysql_thread_end test_thread_end
#define malloc test_malloc
#define calloc test_calloc
#define free test_free
#define mariadb_reconnect test_reconnect_driver
#include "mysql_binding.c"
#undef mysql_thread_init
#undef mysql_thread_end
#undef mariadb_reconnect
#undef malloc
#undef calloc
#undef free

static const char *setting(const char *name, const char *fallback)
{
    const char *value = getenv(name);
    return value ? value : fallback;
}

static void assert_roundtrip(void *stmt, const char *expected, size_t size)
{
    void *result = xl_mysql_statement_execute(stmt);
    assert(result && !xl_mysql_code(result) && xl_mysql_next(result));
    assert(!xl_mysql_null(result, 0) && xl_mysql_length(result, 0) == size);
    void *value = xl_mysql_copy(result, 0);
    assert(value && !memcmp(value, expected, size));
    xl_mysql_free(value);
    assert(!xl_mysql_next(result));
    xl_mysql_finish(result);
    assert(!xl_mysql_code(result));
    xl_mysql_dispose(result);
}

static MysqlAsync *open_async(void)
{
    return xl_mysql_async_open(setting("XLANG_MYSQL_HOST", "localhost"),
                               (unsigned int)atoi(setting("XLANG_MYSQL_PORT", "3306")),
                               getenv("XLANG_MYSQL_USER"), setting("XLANG_MYSQL_PASSWORD", ""),
                               "mysql", setting("XLANG_MYSQL_SOCKET", ""), 5);
}

static void settle_async(MysqlAsync *a)
{
    while (xl_mysql_async_events(a)) {
        int events = xl_mysql_async_poll(a, 500);
        assert(events >= 0);
        if (events) assert(xl_mysql_async_resume(a, events));
    }
}

static void wait_async(MysqlAsync *a)
{
    settle_async(a);
    assert(!xl_mysql_code(xl_mysql_async_status(a)));
}

static void test_reconnect(void *db)
{
    MYSQL *client = xl_mysql_client(db);
    my_bool option = 0;
    size_t baseline = live;
    assert(!mysql_get_option(client, MYSQL_OPT_RECONNECT, &option) && !option);
    unsigned long original = mysql_thread_id(client);
    assert(xl_mysql_reconnect(NULL) == -1);
    assert(!mysql_query(client, "START TRANSACTION"));
    assert(xl_mysql_reconnect(db) == -2);
    assert(xl_mysql_reconnect(db) == -2);
    assert(!reconnect_calls && (client->server_status & SERVER_STATUS_IN_TRANS));
    assert(!mysql_rollback(client));
    reject_reconnect = 1;
    assert(xl_mysql_reconnect(db) == 1 && reconnect_calls == 1);
    assert(!mysql_get_option(client, MYSQL_OPT_RECONNECT, &option) && !option);
    assert(!mysql_ping(client) && mysql_thread_id(client) == original);
    reject_reconnect = 0;
    assert(xl_mysql_reconnect(db) == 0 && reconnect_calls == 2);
    assert(!mysql_get_option(client, MYSQL_OPT_RECONNECT, &option) && !option);
    assert(!mysql_ping(client) && mysql_thread_id(client) != original);
    assert(live == baseline);
    puts("MySQL explicit reconnect option restoration ok");
}

static void test_change_user(void *db)
{
    size_t baseline = live;
    const char *user = getenv("XLANG_MYSQL_USER");
    const char *password = setting("XLANG_MYSQL_PASSWORD", "");
    assert(user);
    void *stmt = xl_mysql_prepare(db, "SELECT 1", 8);
    assert(stmt && xl_mysql_statement_ready(stmt));
    assert(xl_mysql_change_user(db, user, password, "mysql") == -1);
    assert(xl_mysql_statement_ready(stmt));
    xl_mysql_statement_close(stmt);
    assert(!xl_mysql_change_user(db, user, password, "mysql"));
    assert(live == baseline);

    MysqlAsync *a = open_async();
    wait_async(a);
    size_t connected = live;
    unsigned long original = mysql_thread_id(a->client);
    for (unsigned int n = 1; n <= 3; ++n) {
        fail_after = n;
        assert(xl_mysql_async_change_user(a, user, password, "mysql") == -4);
        assert(!fail_after && live == connected && !a->user && !a->password && !a->database);
        assert(a->op == ASYNC_IDLE && !a->events && a->ready);
    }

    char database[] = "mysql";
    assert(!xl_mysql_async_change_user(a, user, password, database));
    if (a->events) {
        assert(a->user != user && a->password != password && a->database != database);
        memset(database, 'x', 5);
        assert(!strcmp(a->database, "mysql"));
        assert(xl_mysql_async_change_user(a, user, password, "mysql") == -1);
    }
    wait_async(a);
    assert(live == connected && !a->user && !a->password && !a->database);
    assert(mysql_thread_id(a->client) == original);
    assert(a->client->db && !strcmp(a->client->db, "mysql"));
    assert(!xl_mysql_async_change_user(a, user, password, NULL));
    /* Release the handle while the connector can still own a suspended stack. */
    xl_mysql_async_destroy(a);
    assert(live == baseline);
    puts("MySQL session switch argument rollback and close ok");
}

static void test_reset_and_statistics(void *db)
{
    size_t baseline = live;
    const char sql[] = "SELECT 1";
    assert(xl_mysql_statistics(db));
    void *stmt = xl_mysql_prepare(db, sql, sizeof(sql) - 1);
    assert(stmt && xl_mysql_statement_ready(stmt));
    assert(xl_mysql_reset_connection(db) == -1);
    xl_mysql_statement_close(stmt);
    assert(!xl_mysql_reset_connection(db) && live == baseline);

    MysqlAsync *a = open_async();
    assert(a);
    wait_async(a);
    size_t connected = live;
    assert(!xl_mysql_async_statistics(a));
    fail_after = 1;
    assert(xl_mysql_async_start(a, ASYNC_STATISTICS, NULL, 0, 0) == 1);
    settle_async(a);
    assert(!fail_after && live == connected && !xl_mysql_async_statistics(a));
    assert(!strcmp(xl_mysql_state(xl_mysql_async_status(a)), "HY001"));
    for (int i = 0; i < 2; ++i) {
        assert(xl_mysql_async_start(a, ASYNC_STATISTICS, NULL, 0, 0) == 1);
        wait_async(a);
        const char *info = xl_mysql_async_statistics(a);
        assert(info && *info && live == connected + 1);
        assert(xl_mysql_async_start(a, ASYNC_RESET_CONNECTION, NULL, 0, 0) == 1);
        wait_async(a);
        assert(info == xl_mysql_async_statistics(a) && *info && live == connected + 1);
    }
    xl_mysql_async_destroy(a);
    assert(live == baseline);
    puts("MySQL statistics allocation recovery and reset ok");
}

static void test_async_statement(void)
{
    MysqlAsync *a = open_async();
    assert(a);
    wait_async(a);
    size_t baseline = live;
    const char sql[] = "SELECT ?, REPEAT('t',95000)";
    // SQL copy, statement, two independent arrays for the parameter.
    for (unsigned n = 1; n <= 4; ++n) {
        fail_after = n;
        int rc = xl_mysql_async_statement_start(a, ASYNC_PREPARE, sql, sizeof(sql) - 1, 0);
        if (n < 3) assert(rc == -1);
        else {
            assert(rc == 1);
            settle_async(a);
            assert(!strcmp(xl_mysql_state(xl_mysql_async_status(a)), "HY001"));
        }
        assert(!fail_after && !xl_mysql_async_statement(a) && live == baseline);
    }
    assert(xl_mysql_async_statement_start(a, ASYNC_PREPARE, sql, sizeof(sql) - 1, 0) == 1);
    wait_async(a);
    void *s = xl_mysql_async_statement(a);
    assert(s && xl_mysql_bind_bytes(s, 0, "A\0B", 3));
    size_t bound = live;
    fail_after = 1;
    assert(xl_mysql_async_statement_start(a, ASYNC_LONG_DATA, "drop", 4, 0) == -1);
    assert(!fail_after && live == bound);
    for (unsigned stream = 0; stream < 2; ++stream) {
        // Failure before start and during construction of the field bindings.
        for (unsigned n = 1; n <= 3; ++n) {
            fail_after = n;
            int rc = xl_mysql_async_statement_start(a, ASYNC_EXECUTE, NULL, 0, stream);
            if (n == 1) assert(rc == -1);
            else {
                assert(rc == 1);
                settle_async(a);
                void *q = xl_mysql_async_take(a);
                assert(q && !strcmp(xl_mysql_state(q), "HY001"));
                xl_mysql_dispose(q);
            }
            assert(!fail_after && xl_mysql_async_statement(a) == s && live == bound);
        }
        assert(xl_mysql_async_statement_start(a, ASYNC_EXECUTE, NULL, 0, stream) == 1);
        wait_async(a);
        if (stream) {
            assert(xl_mysql_async_start(a, ASYNC_FETCH, NULL, 0, 0));
            wait_async(a);
        }
        void *q = stream ? xl_mysql_async_stream(a) : xl_mysql_async_take(a);
        assert(q && (stream ? xl_mysql_async_row(a, 0) : xl_mysql_next(q)));
        assert(xl_mysql_length(q, 0) == 3 && xl_mysql_length(q, 1) == 95000);
        fail_after = 1;
        assert(!xl_mysql_copy(q, 1) && !fail_after);
        void *copy = xl_mysql_copy(q, 1);
        assert(copy && ((char *)copy)[94999] == 't');
        xl_mysql_free(copy);
        if (stream) {
            assert(xl_mysql_async_start(a, ASYNC_DISCARD, NULL, 0, 0));
            wait_async(a);
            assert(!xl_mysql_async_row(a, 0) && xl_mysql_async_take(a) == q);
        }
        xl_mysql_dispose(q);
        assert(live == bound);
    }
    assert(xl_mysql_async_statement_start(a, ASYNC_STMT_CLOSE, NULL, 0, 0) == 1);
    wait_async(a);
    assert(live == baseline);
    const char cancel[] = "SELECT SLEEP(2)";
    assert(xl_mysql_async_statement_start(a, ASYNC_PREPARE, cancel, sizeof(cancel) - 1, 0) == 1);
    wait_async(a);
    assert(xl_mysql_async_statement_start(a, ASYNC_EXECUTE, NULL, 0, 0) == 1);
    assert(xl_mysql_async_events(a));
    xl_mysql_async_destroy(a);
    assert(!live);
    puts("MySQL async statement allocation and cancellation ok");
}

static void test_async_batch(int required, unsigned int row_budget)
{
    size_t base = live;
    MysqlAsync *a = open_async();
    assert(a);
    wait_async(a);
    int available = xl_mysql_async_supports_batch(a);
    assert(available >= 0 && (!required || available));
    assert(xl_mysql_async_add_batch(a, 0) == -1);
    const char create[] = "CREATE TEMPORARY TABLE xl_async_alloc(k VARBINARY(64)) ENGINE=InnoDB";
    assert(xl_mysql_async_start(a, ASYNC_QUERY, create, sizeof(create) - 1, 0) == 1);
    wait_async(a);
    MysqlQuery *q = xl_mysql_async_take(a);
    assert(q && !q->error_code);
    xl_mysql_dispose(q);
    const char insert[] = "INSERT INTO xl_async_alloc VALUES(?)";
    assert(xl_mysql_async_prepare_named(a, "save", insert, sizeof(insert) - 1) == 1);
    wait_async(a);
    MysqlStatement *s = xl_mysql_async_statement(a);
    assert(s && xl_mysql_bind_bytes(s, 0, "A\0B", 3));
    for (int n = 1; n <= 2; ++n) {
        size_t retained = live;
        fail_after = n;
        assert(!xl_mysql_async_add_batch(a, 0) && !fail_after && live == retained);
        assert(!strcmp(xl_mysql_state(xl_mysql_async_status(a)), "HY001"));
    }
    assert(xl_mysql_async_add_batch(a, 0) && xl_mysql_async_add_batch(a, 0));
    size_t bound = live;
    fail_after = 1;
    assert(xl_mysql_async_statement_start(a, ASYNC_STMT_BATCH, NULL, 0, row_budget) == -1);
    assert(!fail_after && live == bound && !a->batch.params);
    if (available) {
        for (unsigned int n = 2; n <= (row_budget ? 3u : 2u); ++n) {
            fail_after = n;
            assert(xl_mysql_async_statement_start(a, ASYNC_STMT_BATCH, NULL, 0, row_budget) == 1);
            assert(!fail_after && !a->batch.params && !a->batch.rows && !xl_mysql_async_events(a));
            q = xl_mysql_async_take(a);
            assert(q && !strcmp(xl_mysql_state(q), "HY001"));
            xl_mysql_dispose(q);
            assert(live == bound);
        }
    }
    assert(xl_mysql_async_statement_start(a, ASYNC_STMT_BATCH, NULL, 0, row_budget) == 1);
    assert(xl_mysql_async_add_batch(a, 0) == -1 && xl_mysql_async_supports_batch(a) == -1);
    settle_async(a);
    q = xl_mysql_async_take(a);
    assert(q && !a->batch.params && !a->batch.cursor.next && !a->batch.rows);
    assert(!s->stmt->row_size && !s->stmt->param_callback && !s->stmt->array_size);
    if (available) assert(!q->error_code && q->affected == 2);
    else assert(!strcmp(xl_mysql_state(q), "HYC00"));
    xl_mysql_dispose(q);
    assert(live == bound && xl_mysql_batch_size(s) == 2);
    assert(xl_mysql_async_statement_start(a, ASYNC_EXECUTE, NULL, 0, 0) == 1);
    wait_async(a);
    q = xl_mysql_async_take(a);
    assert(q && !q->error_code && q->affected == 1);
    xl_mysql_dispose(q);
    if (available) {
        // Keep the server busy until the suspended execute is cancelled.
        const char delayed[] = "INSERT INTO xl_async_alloc VALUES(IF(SLEEP(2),NULL,?))";
        assert(xl_mysql_async_prepare_named(a, "slow", delayed, sizeof(delayed) - 1) == 1);
        wait_async(a);
        assert(xl_mysql_bind_bytes(xl_mysql_async_statement(a), 0, "later", 5));
        assert(xl_mysql_async_add_batch(a, 0) && xl_mysql_async_add_batch(a, 0));
        assert(xl_mysql_async_statement_start(a, ASYNC_STMT_BATCH, NULL, 0, row_budget) == 1);
        assert(xl_mysql_async_events(a) && a->batch.params && !xl_mysql_async_statement(a));
        if (row_budget) {
            assert(a->batch.rows && a->batch.stride && !a->statement->stmt->param_callback);
            assert(a->statement->stmt->row_size == a->batch.stride);
            assert(a->batch.params->buffer_length == 5);
            assert(!memcmp((char *)a->batch.params->buffer + a->batch.stride, "later", 5));
        } else {
            assert(!a->batch.rows && !a->batch.stride && a->statement->stmt->param_callback);
        }
    }
    xl_mysql_async_destroy(a);
    assert(live == base);
}

static void test_named_statements(void)
{
    const char sql[] = "SELECT ?";
    for (int cancel = 0; cancel < 2; ++cancel) {
        MysqlAsync *a = open_async();
        assert(a);
        wait_async(a);
        assert(xl_mysql_async_prepare_named(a, "original", sql, sizeof(sql) - 1) == 1);
        wait_async(a);
        MysqlStatement *first = xl_mysql_async_statement(a);
        assert(first && xl_mysql_bind_bytes(first, 0, "A\0B", 3));
        size_t bound = live;
        assert(xl_mysql_async_prepare_named(a, "original", sql, sizeof(sql) - 1) == -3);
        for (unsigned n = 1; n <= 4; ++n) {
            fail_after = n;
            int rc = xl_mysql_async_prepare_named(a, "new", sql, sizeof(sql) - 1);
            if (n < 3) assert(rc == -1);
            else {
                assert(rc == 1);
                settle_async(a);
                assert(!strcmp(xl_mysql_state(xl_mysql_async_status(a)), "HY001"));
            }
            assert(!fail_after && live == bound && xl_mysql_async_statement(a) == first);
            assert(!strcmp(xl_mysql_async_statement_name(a), "original"));
            assert(xl_mysql_async_statement_count(a) == 1 && !xl_mysql_async_select_statement(a, "new"));
        }
        char name[32];
        for (int i = 0; i < 10; ++i) {
            snprintf(name, sizeof(name), "s%d", i);
            assert(xl_mysql_async_prepare_named(a, name, sql, sizeof(sql) - 1) == 1);
            wait_async(a);
            assert(xl_mysql_bind_bytes(xl_mysql_async_statement(a), 0, name, strlen(name)));
        }
        assert(xl_mysql_async_statement_count(a) == 11);
        assert(xl_mysql_async_select_statement(a, "original") == 1);
        assert(xl_mysql_async_statement(a) == first && xl_mysql_async_select_statement(a, "original") == 1);
        if (cancel) {
            const char slow[] = "SELECT SLEEP(2)";
            assert(xl_mysql_async_prepare_named(a, "slow", slow, sizeof(slow) - 1) == 1);
            wait_async(a);
            assert(xl_mysql_async_statement_start(a, ASYNC_EXECUTE, NULL, 0, 0) == 1);
            assert(xl_mysql_async_events(a) && xl_mysql_async_select_statement(a, "s1") < 0);
        } else {
            assert(xl_mysql_async_start(a, ASYNC_END, NULL, 0, 0));
            wait_async(a);
            assert(!a->statement && !a->client);
        }
        xl_mysql_async_destroy(a);
        assert(!live);
    }
    puts("MySQL named statement allocation, close and cancellation ok");
}

static void test_async(void)
{
    /* One state object and five owned arguments. All may fail independently. */
    for (unsigned int n = 1; n <= 6; ++n) {
        fail_after = n;
        MysqlAsync *a = open_async();
        assert(!fail_after);
        if (n == 1) assert(!a);
        else assert(a && !xl_mysql_async_events(a) && xl_mysql_code(xl_mysql_async_status(a)));
        xl_mysql_async_destroy(a);
        assert(!live);
    }
    MysqlAsync *a = open_async();
    assert(a);
    wait_async(a);
    assert(xl_mysql_async_ready(a));
    size_t baseline = live;
    char sql[] = "SELECT SLEEP(0.05), 71";
    for (unsigned int n = 1; n <= 2; ++n) {
        fail_after = n;
        assert(xl_mysql_async_start(a, ASYNC_QUERY, sql, sizeof(sql) - 1, 0) == -1);
        assert(!fail_after && live == baseline && !xl_mysql_async_events(a));
    }
    assert(xl_mysql_async_start(a, ASYNC_QUERY, sql, sizeof(sql) - 1, 0) == 1);
    memset(sql, 'x', sizeof(sql));
    wait_async(a);
    void *q = xl_mysql_async_take(a);
    assert(q && !xl_mysql_async_take(a));
    assert(xl_mysql_next(q) && xl_mysql_length(q, 1) == 2);
    xl_mysql_dispose(q);
    assert(live == baseline);
    const char invalid[] = "SELECT 1\0; SELECT 2";
    assert(xl_mysql_async_start(a, ASYNC_QUERY_TEXT, NULL, 8, 0) == -5);
    assert(xl_mysql_async_start(a, ASYNC_QUERY_TEXT, invalid, sizeof(invalid) - 1, 0) == -5);
    char text[] = "SELECT SLEEP(0.05), 72!";
    for (unsigned int n = 1; n <= 2; ++n) {
        fail_after = n;
        assert(xl_mysql_async_start(a, ASYNC_QUERY_TEXT, text, sizeof(text) - 2, 0) == -1);
        assert(!fail_after && live == baseline && !a->input && !a->result && async_idle(a));
    }
    assert(xl_mysql_async_start(a, ASYNC_QUERY_TEXT, text, sizeof(text) - 2, 0) == 1);
    memset(text, 'x', sizeof(text));
    assert(!xl_mysql_async_start(a, ASYNC_QUERY_TEXT, NULL, 0, 0));
    wait_async(a);
    q = xl_mysql_async_take(a);
    assert(q && xl_mysql_next(q) && xl_mysql_length(q, 1) == 2);
    char *number = xl_mysql_copy(q, 1);
    assert(number && !memcmp(number, "72", 2));
    xl_mysql_free(number);
    xl_mysql_dispose(q);
    assert(live == baseline && async_idle(a));
    puts("MySQL text span and allocation retries ok");
    const char stream[] = "SELECT X'410042' UNION ALL SELECT REPEAT('a', 91000)";
    assert(xl_mysql_async_start(a, ASYNC_QUERY, stream, sizeof(stream) - 1, 1) == 1);
    wait_async(a);
    q = xl_mysql_async_stream(a);
    assert(q && xl_mysql_columns(q) == 1 && !xl_mysql_async_take(a));
    assert(xl_mysql_async_start(a, ASYNC_FETCH, NULL, 0, 0));
    wait_async(a);
    assert(xl_mysql_async_row(a, 0) && xl_mysql_length(q, 0) == 3);
    fail_after = 1;
    assert(!xl_mysql_copy(q, 0) && !fail_after);
    void *bytes = xl_mysql_copy(q, 0);
    assert(bytes && !memcmp(bytes, "A\0B", 3));
    xl_mysql_free(bytes);
    assert(xl_mysql_async_row(a, 1) && !xl_mysql_async_row(a, 0));
    assert(xl_mysql_async_start(a, ASYNC_DISCARD, NULL, 0, 0));
    wait_async(a);
    assert(!xl_mysql_async_stream(a) && xl_mysql_async_take(a) == q);
    xl_mysql_dispose(q);
    assert(live == baseline);
    const char cancel[] = "SELECT SLEEP(1)";
    assert(xl_mysql_async_start(a, ASYNC_QUERY, cancel, sizeof(cancel) - 1, 0) == 1);
    assert(xl_mysql_async_events(a));
    xl_mysql_async_destroy(a);
    assert(!live);
    puts("MySQL async allocation and cancellation ok");
}

static void test_connection_attributes(void)
{
    MYSQL *labels = xl_mysql_attributes_new();
    MYSQL *client = xl_mysql_attributes_new();
    assert(labels && client);
    assert(xl_mysql_attribute_add(labels, "batch", "Q-72") == 1);
    assert(xl_mysql_attribute_add(labels, "batch", "Q-73") == -1);
    assert(!install_attributes(client, labels));
    assert(xl_mysql_attribute_remove(labels, "batch"));
    assert(xl_mysql_attributes_reset(labels));
    xl_mysql_attributes_close(labels);
    MysqlAttributeList *entries = xl_mysql_attributes_snapshot(client);
    assert(entries && entries->count == 1);
    assert(!strcmp(xl_mysql_attribute_text(entries, 0, 0), "batch"));
    assert(!strcmp(xl_mysql_attribute_text(entries, 0, 1), "Q-72"));
    assert(!xl_mysql_attribute_text(entries, 1, 0));
    xl_mysql_attributes_free(entries);
    assert(install_attributes(client, NULL) == 0);
    xl_mysql_attributes_close(client);
    assert(!xl_mysql_attributes_snapshot(NULL) && !xl_mysql_async_attributes(NULL));
    xl_mysql_attributes_free(NULL);
    xl_mysql_attributes_close(NULL);
}

typedef struct {
    int calls;
    int fail;
    void *session;
} LocalTestSource;

static int read_local_block(void *user, void *block, int capacity)
{
    LocalTestSource *source = user;
    assert(capacity >= 3);
    if (source->session) assert(xl_mysql_busy(source->session));
    ++source->calls;
    if (source->calls > 1) return 0;
    if (source->fail) return -1;
    assert(xl_mysql_local_chunk(block, "xyz", (size_t)capacity + 1) == -1);
    assert(xl_mysql_local_chunk(block, NULL, 1) == -1);
    assert(xl_mysql_local_chunk(block, "", 0) == -1);
    int sent = xl_mysql_local_chunk(block, "A\0B", 3);
    assert(xl_mysql_local_chunk(block, "C", 1) == -1);
    return sent;
}

static void test_local_blocks(void *db, int transfer)
{
    LocalTestSource source = {0};
    MysqlLocalInput input = {.name = "input", .reader = read_local_block, .user = &source};
    char buffer[] = "-----";
    void *info;
    assert(!local_input_init(&info, "input", &input));
    assert(local_input_read(info, buffer + 1, 3) == 3);
    assert(!memcmp(buffer, "-A\0B-", 5));
    assert(!local_input_read(info, buffer, 3) && input.eof && source.calls == 2);
    assert(!local_input_read(info, buffer, 3) && source.calls == 2);
    local_input_end(info);
    assert(local_input_read(info, buffer, 3) == -1);

    source = (LocalTestSource){.fail = 1};
    input = (MysqlLocalInput){.name = "input", .reader = read_local_block, .user = &source};
    assert(!local_input_init(&info, "input", &input));
    assert(local_input_read(info, buffer, 3) == -1 && input.callback_failed);
    assert(local_input_read(info, buffer, 3) == -1 && source.calls == 1);
    local_input_end(info);

    source = (LocalTestSource){.session = db};
    size_t before = live;
    fail_after = 1;
    assert(!xl_mysql_load_local_stream(db, "SELECT 1", 8, "input", read_local_block, &source));
    assert(!fail_after && live == before && !source.calls && !xl_mysql_busy(db));
    void *result = xl_mysql_load_local_stream(db, "SELECT 1", 8, "input", read_local_block, &source);
    assert(result && xl_mysql_code(result) && !source.calls && !xl_mysql_busy(db));
    xl_mysql_dispose(result);
    assert(live == before);
    if (!transfer) return;

    const char ddl[] = "CREATE TEMPORARY TABLE xl_stream_alloc(label VARBINARY(8))";
    const char load[] = "LOAD DATA LOCAL INFILE 'input' INTO TABLE xl_stream_alloc";
    result = xl_mysql_query(db, ddl, sizeof(ddl) - 1);
    assert(result && !xl_mysql_code(result));
    xl_mysql_dispose(result);
    MYSQL *client = ((MysqlConnection *)db)->client;
    const struct st_mysql_options saved = client->options;
    for (int i = 0; i < 8; ++i) {
        source = (LocalTestSource){.session = db, .fail = i % 2};
        result = xl_mysql_load_local_stream(db, load, sizeof(load) - 1, "input", read_local_block, &source);
        if (source.fail) {
            assert(!result && source.calls == 1);
        } else {
            assert(result && !xl_mysql_code(result) && source.calls == 2 && xl_mysql_affected(result) == 1);
            xl_mysql_dispose(result);
        }
        assert(!xl_mysql_busy(db) && live == before);
        assert(client->options.local_infile_init == saved.local_infile_init &&
               client->options.local_infile_read == saved.local_infile_read &&
               client->options.local_infile_end == saved.local_infile_end &&
               client->options.local_infile_error == saved.local_infile_error &&
               client->options.local_infile_userdata == saved.local_infile_userdata);
        assert(!mysql_ping(client));
    }
}

static void test_local_input(void *db)
{
    const char data[] = "A\0BC";
    MysqlLocalInput input = {.name = "rows.tsv", .data = data, .length = sizeof(data) - 1};
    void *info = NULL;
    char buffer[8] = {0};
    assert(!local_input_init(&info, "rows.tsv", &input) && info == &input);
    assert(local_input_read(info, buffer, 2) == 2);
    assert(local_input_read(info, buffer + 2, 6) == 2);
    assert(!memcmp(buffer, data, 4) && !local_input_read(info, buffer, 1));
    local_input_end(info);
    assert(local_input_read(info, buffer, 1) == -1);
    assert(local_input_init(&info, "rows.tsv", &input));
    assert(local_input_error(info, buffer, sizeof(buffer)) && buffer[7] == 0);
    local_input_end(NULL);
    assert(local_input_read(NULL, buffer, 1) == -1);

    MYSQL *client = ((MysqlConnection *)db)->client;
    const struct st_mysql_options previous = client->options;
    mysql_set_local_infile_handler(client, local_input_init, local_input_read,
                                   local_input_end, local_input_error, &input);
    size_t baseline = live;
    fail_after = 1;
    assert(!xl_mysql_load_local(db, "SELECT 1", 8, "rows.tsv", data, sizeof(data) - 1));
    assert(!fail_after && live == baseline);
    assert(client->options.local_infile_init == local_input_init &&
           client->options.local_infile_read == local_input_read &&
           client->options.local_infile_end == local_input_end &&
           client->options.local_infile_error == local_input_error &&
           client->options.local_infile_userdata == &input);

    // Compare all callback addresses with the actual connector defaults.
    MYSQL defaults = {0};
    mysql_set_local_infile_default(&defaults);
    assert(xl_mysql_local_file_policy(NULL, 0) == -1);
    assert(xl_mysql_local_file_policy(client, 0) == 0);
    for (int i = 0; i < 32; ++i) {
        assert(xl_mysql_local_file_policy(client, 1) == 1);
        assert(xl_mysql_local_file_policy(client, 3) == -1);
        assert(xl_mysql_local_file_policy(client, 0) == 1);
        info = &input;
        assert(client->options.local_infile_init(&info, "unused", client->options.local_infile_userdata));
        assert(!info && client->options.local_infile_read(info, buffer, sizeof(buffer)) < 0);
        assert(client->options.local_infile_error(info, buffer, sizeof(buffer)) == 2000);
        client->options.local_infile_end(info);
        fail_after = 1;
        assert(!xl_mysql_load_local(db, "SELECT 1", 8, "rows.tsv", data, sizeof(data) - 1));
        assert(!fail_after && live == baseline && xl_mysql_local_file_policy(client, 0) == 1);
        client->options.local_infile_userdata = &input;
        assert(xl_mysql_local_file_policy(client, 2) == 0);
        assert(client->options.local_infile_init == defaults.options.local_infile_init &&
               client->options.local_infile_read == defaults.options.local_infile_read &&
               client->options.local_infile_end == defaults.options.local_infile_end &&
               client->options.local_infile_error == defaults.options.local_infile_error &&
               client->options.local_infile_userdata == client);
    }
    mysql_set_local_infile_handler(client, previous.local_infile_init, previous.local_infile_read,
                                   previous.local_infile_end, previous.local_infile_error,
                                   previous.local_infile_userdata);
}

static void test_bulk(void *db, int required)
{
    size_t base = live;
    const char ddl[] = "CREATE TEMPORARY TABLE xl_bulk_alloc (v VARBINARY(32))";
    const char sql[] = "INSERT INTO xl_bulk_alloc VALUES (?)";
    void *query = xl_mysql_query(db, ddl, sizeof(ddl) - 1);
    assert(query && !xl_mysql_code(query));
    xl_mysql_dispose(query);
    MysqlStatement *s = xl_mysql_prepare(db, sql, sizeof(sql) - 1);
    assert(xl_mysql_statement_ready(s) && xl_mysql_bind_bytes(s, 0, "a\0b", 3));
    if (required) assert(xl_mysql_supports_batch(s));
    size_t retained = live;
    for (unsigned int n = 1; n <= 2; ++n) {
        fail_after = n;
        assert(!xl_mysql_add_batch(s, 0) && !fail_after && live == retained);
        assert(!xl_mysql_batch_size(s) && !strcmp(xl_mysql_state(&s->diagnostic), "HY001"));
    }
    assert(xl_mysql_add_batch(s, 0));
    assert(xl_mysql_bind_text(s, 0, "x", 1));
    assert(!xl_mysql_add_batch(s, 0) && xl_mysql_batch_size(s) == 1);
    assert(xl_mysql_bind_bytes(s, 0, "other", 5));
    fail_after = 1;
    assert(!xl_mysql_add_batch(s, 0) && !fail_after && xl_mysql_batch_size(s) == 1);
    MYSQL_BIND input = {0};
    MysqlBatchCursor cursor = {s->batch.first, 0, s->count};
    assert(batch_parameters(&cursor, &input, 1));
    assert(!batch_parameters(&cursor, &input, 0));
    assert(!*input.u.indicator && *input.length == 3 && !memcmp(input.buffer, "a\0b", 3));
    assert(batch_parameters(&cursor, &input, 1));
    fail_after = 1;
    assert(!xl_mysql_execute_batch(s) && !fail_after);
    if (xl_mysql_supports_batch(s)) {
        fail_after = 2;
        query = xl_mysql_execute_batch(s);
        assert(query && !fail_after && !strcmp(xl_mysql_state(query), "HY001"));
        xl_mysql_dispose(query);
    }
    if (xl_mysql_supports_batch(s)) {
        size_t bound = live;
        const unsigned int stride = sizeof(MysqlBatchCell) + _Alignof(MysqlBatchCell);
        query = xl_mysql_execute_row_batch(s, stride - 1);
        assert(query && !strcmp(xl_mysql_state(query), "22001") && !s->stmt->row_size);
        xl_mysql_dispose(query);
        fail_after = 3;
        query = xl_mysql_execute_row_batch(s, stride);
        assert(query && !fail_after && !strcmp(xl_mysql_state(query), "HY001"));
        xl_mysql_dispose(query);
        assert(live == bound && !s->stmt->row_size && !s->stmt->array_size);
        query = xl_mysql_execute_row_batch(s, stride);
        assert(query && !xl_mysql_code(query) && !s->stmt->row_size && !s->stmt->array_size);
        xl_mysql_dispose(query);
        assert(live == bound && s->stmt->params[0].buffer == s->bind[0].buffer);
    }
    query = xl_mysql_execute_batch(s);
    assert(query);
    if (xl_mysql_supports_batch(s)) {
        assert(!xl_mysql_code(query));
        unsigned int size = 1;
        assert(!mysql_stmt_attr_get(s->stmt, STMT_ATTR_ARRAY_SIZE, &size) && !size);
        assert(!s->stmt->user_data && !s->stmt->param_callback);
        assert(s->stmt->params[0].buffer == s->bind[0].buffer);
    } else {
        assert(!strcmp(xl_mysql_state(query), "HYC00"));
    }
    xl_mysql_dispose(query);
    xl_mysql_clear_batch(s);
    assert(live == retained);
    assert(xl_mysql_add_batch(s, 0));
    xl_mysql_statement_close(s);
    assert(live == base);
}

static void test_catalog(void *db)
{
    size_t before = live;
    fail_after = 1;
    assert(!xl_mysql_list(db, 0, "", "%") && !fail_after);
    MYSQL_FIELD field = {0};
    field.def = "blue";
    void *copy = &field;
    size_t size = 1;
    fail_after = 1;
    assert(xl_mysql_field_data(&field, 0, &copy, &size) == -1 && !fail_after);
    assert(!copy && !size);
    assert(xl_mysql_field_data(&field, 0, &copy, &size) == 1);
    assert(size == 4 && !memcmp(copy, "blue", 4));
    xl_mysql_free(copy);
    assert(!xl_mysql_field_data(&field, 1, &copy, &size) && !copy && !size);
    assert(!xl_mysql_field_data(&field, 2, &copy, &size) && !copy && !size);
    char pattern[237];
    memset(pattern, 'q', sizeof(pattern));
    for (int kind = 0; kind < 3; ++kind) {
        int max = kind == 0 ? 232 : kind == 1 ? 235 : 125;
        pattern[max + 1] = 0;
        MysqlQuery *q = xl_mysql_list(db, kind, "x", pattern);
        assert(q && q->error_code && !strcmp(q->error, "Invalid MySQL catalog request"));
        xl_mysql_dispose(q);
        pattern[max + 1] = 'q';
    }
    for (int kind = 3; kind <= 4; ++kind) {
        fail_after = 1;
        assert(!xl_mysql_list(db, kind, "", "") && !fail_after);
        MysqlQuery *bad = xl_mysql_list(db, kind, "", "unused");
        assert(bad && bad->error_code && !strcmp(bad->error, "Invalid MySQL catalog request"));
        xl_mysql_dispose(bad);
        MysqlQuery *sessions = xl_mysql_list(db, kind, "", "");
        assert(sessions && !xl_mysql_field_list(sessions));
        MYSQL *client = xl_mysql_client(db);
        if (kind == 4 && !xl_mysql_is_mariadb(client) &&
                (mysql_get_server_version(client) == 80413 || sessions->error_code)) {
            assert(sessions->error_code == 1047 && !strcmp(sessions->sqlstate, "08S01"));
            assert(!xl_mysql_columns(sessions) && !sessions->rows);
            assert(!mysql_ping(client));
            puts("MySQL legacy process command rejected 1047 08S01 and recovered");
        } else {
            assert(!sessions->error_code && xl_mysql_columns(sessions) >= 5 && xl_mysql_next(sessions));
        }
        xl_mysql_dispose(sessions);
        assert(live == before);
    }
    MysqlQuery *items = xl_mysql_list(db, 0, "", "mysql");
    assert(!xl_mysql_field_list(NULL) && !xl_mysql_field_list(items));
    assert(items && !items->error_code && xl_mysql_columns(items) == 1);
    assert(xl_mysql_next(items) && xl_mysql_length(items, 0) == 5);
    xl_mysql_dispose(items);

    // A server can supply an implicit default even without a DEFAULT clause.
    // Compare the actual protocol response with the copy for every column.
    MYSQL *client = xl_mysql_client(db);
    assert(!mysql_query(client, "CREATE TEMPORARY TABLE xl_probe_default("
        "id INT PRIMARY KEY, item VARCHAR(10) DEFAULT 'blue', code VARCHAR(8) DEFAULT '', qty INT DEFAULT 0)"));
    MYSQL_RES *raw = mysql_list_fields(client, "xl_probe_default", "");
    assert(raw && mysql_num_fields(raw) == 4);
    MysqlQuery *columns = xl_mysql_list(db, 2, "xl_probe_default", "");
    assert(xl_mysql_field_list(columns));
    assert(columns && !columns->error_code && xl_mysql_columns(columns) == 4);
    for (unsigned int i = 0; i < 4; ++i) {
        const MYSQL_FIELD *source = mysql_fetch_field_direct(raw, i);
        assert(!strcmp(source->name, xl_mysql_column(columns, i)));
        void *actual = xl_mysql_field(columns, i);
        for (int kind = 0; kind < 3; ++kind) {
            MARIADB_CONST_STRING value = {0};
            if (!kind) {
                value.str = source->def;
                value.length = value.str ? strlen(value.str) : 0;
            } else {
                mariadb_field_attr(&value, source, kind == 1 ? MARIADB_FIELD_ATTR_DATA_TYPE_NAME :
                                                            MARIADB_FIELD_ATTR_FORMAT_NAME);
            }
            int found = xl_mysql_field_data(actual, kind, &copy, &size);
            assert(found == (value.str != NULL) && size == value.length);
            if (found) {
                assert(copy && !memcmp(copy, value.str, size));
                xl_mysql_free(copy);
            } else assert(!copy);
        }
    }
    xl_mysql_dispose(columns);
    mysql_free_result(raw);
    assert(live == before);
}

static void check_field_headers(void)
{
    unsigned char row[10] = {0, 0, 1, 2, 3, 4, 5, 6, 7, 8};
    size_t next;
    uint64_t value;
    unsigned long raw;
    void *field;
    size_t before = live;
    assert(xl_mysql_field_length(NULL, 1, 0, 0, &next, &value, &raw, &field) == -2);
    for (unsigned marker = 0; marker <= 254; ++marker) {
        row[1] = (unsigned char)marker;
        unsigned char *p = row + 1;
        unsigned long oracle = mysql_net_field_length(&p);
        size_t used = (size_t)(p - row);
        assert(used >= 2 && used <= sizeof(row));
        for (size_t n = 0; n < used; ++n) {
            assert(xl_mysql_field_length((const char *)row, n, 1, 0, &next, &value, &raw, &field) == -2);
            assert(!next && !value && !raw && !field);
        }
        assert(xl_mysql_field_length((const char *)row, used, 1, 0, &next, &value, &raw, &field)
               == (marker != 251));
        assert(raw == oracle && next == used && !field);
        if (marker == 254) assert(value == UINT64_C(0x0807060504030201));
        else if (marker == 251) assert(!value);
        else assert(value == raw);
    }
    row[1] = 255;
    assert(xl_mysql_field_length((const char *)row, sizeof(row), 1, 0, &next, &value, &raw, &field) == -2);
    fail_after = 1;
    assert(xl_mysql_field_length("\x02OK", 3, 0, 1, &next, &value, &raw, &field) == -1);
    assert(!field && !next && !value && !raw && !fail_after && live == before);
    assert(xl_mysql_field_length("\x02OK", 3, 0, 1, &next, &value, &raw, &field) == 1);
    assert(next == 3 && value == 2 && raw == 2 && field && !memcmp(field, "OK", 2));
    xl_mysql_free(field);
    assert(live == before);
    puts("MySQL field prefix SDK comparison and allocation retry ok");
}

static void check_charset_buffers(void)
{
    size_t before = live, written, consumed;
    void *buffer = NULL;
    int code;
    assert(xl_mysql_escape(NULL, NULL, 1, &buffer, &written) == -2);
    assert(xl_mysql_escape(NULL, "x", SIZE_MAX, &buffer, &written) == -2);
    assert(xl_mysql_escape(NULL, "x", (size_t)ULONG_MAX / 2 + 1, &buffer, &written) == -2);
    fail_after = 1;
    assert(xl_mysql_escape(NULL, "x", 1, &buffer, &written) == -1 && !buffer && !written);
    assert(!xl_mysql_escape(NULL, NULL, 0, &buffer, &written) && !written && buffer);
    xl_mysql_free(buffer);
    assert(!xl_mysql_escape(NULL, "\0'\n", 3, &buffer, &written));
    assert(written == 6 && !memcmp(buffer, "\\0\\'\\n", 6));
    xl_mysql_free(buffer);
    assert(xl_mysql_convert(NULL, 1, "latin1", "utf8mb4", 8, &buffer, &written, &consumed, &code) == -2);
    assert(xl_mysql_convert(NULL, 0, "", "utf8mb4", 8, &buffer, &written, &consumed, &code) == -2);
    fail_after = 1;
    assert(xl_mysql_convert("x", 1, "latin1", "utf8mb4", 8, &buffer, &written, &consumed, &code) == -1);
    assert(!buffer && !written && !consumed && !code);
    int status = xl_mysql_convert("A\0\xe9", 3, "latin1", "utf8mb4", 4, &buffer, &written, &consumed, &code);
    if (status == 2) assert(code == ENOTSUP && !consumed && !written);
    else assert(!status && !code && consumed == 3 && written == 4 && !memcmp(buffer, "A\0\xc3\xa9", 4));
    xl_mysql_free(buffer);
    assert(live == before);
}

static void check_hex_string(void)
{
    size_t before = live;
    assert(!xl_mysql_hex_string(NULL, 1));
    assert(!xl_mysql_hex_string("x", SIZE_MAX));
    assert(!xl_mysql_hex_string("x", (size_t)ULONG_MAX / 2 + 1));
    fail_after = 1;
    assert(!xl_mysql_hex_string("x", 1));
    char *hex = xl_mysql_hex_string("\x00\xaf\xff", 3);
    assert(hex && !strcmp(hex, "00AFFF"));
    xl_mysql_free(hex);
    hex = xl_mysql_hex_string(NULL, 0);
    assert(hex && !*hex);
    xl_mysql_free(hex);
    assert(live == before);
}

static void test_async_catalog(void)
{
    size_t initial = live;
    MysqlAsync *a = open_async();
    assert(a);
    wait_async(a);
    const char create[] = "CREATE TEMPORARY TABLE xl_fields_alloc (sku INT, label VARCHAR(8))";
    assert(xl_mysql_async_start(a, ASYNC_QUERY, create, sizeof(create) - 1, 0) == 1);
    wait_async(a);
    xl_mysql_dispose(xl_mysql_async_take(a));
    size_t baseline = live;
    char args[] = "xl_fields_alloc\0la%";
    assert(xl_mysql_async_start(a, ASYNC_LIST_FIELDS, NULL, 3, 0) == -4);
    assert(xl_mysql_async_start(a, ASYNC_LIST_FIELDS, "ab", 2, 0) == -4);
    assert(xl_mysql_async_start(a, ASYNC_LIST_FIELDS, "a\0b\0", 4, 0) == -4);
    assert(xl_mysql_async_start(a, ASYNC_LIST_FIELDS, args, sizeof(args) - 1, 1) == -4);
    for (int step = 1; step <= 2; ++step) {
        fail_after = step;
        assert(xl_mysql_async_start(a, ASYNC_LIST_FIELDS, args, sizeof(args) - 1, 0) == -1);
        assert(!fail_after && live == baseline && async_idle(a));
    }
    assert(xl_mysql_async_start(a, ASYNC_LIST_FIELDS, args, sizeof(args) - 1, 0) == 1);
    memset(args, 'x', sizeof(args));
    wait_async(a);
    assert(!xl_mysql_async_start(a, ASYNC_MULTI_STATEMENTS, NULL, 0, 1));
    MysqlQuery *q = xl_mysql_async_take(a);
    assert(q && !q->error_code && xl_mysql_columns(q) == 1);
    assert(xl_mysql_field_list(q));
    assert(!strcmp(xl_mysql_column(q, 0), "label"));
    xl_mysql_dispose(q);
    assert(async_idle(a) && live == baseline);
    xl_mysql_async_destroy(a);
    assert(live == initial);
    puts("MySQL async field ownership and retry ok");
}

static void test_async_cancel(void)
{
    size_t initial = live;
    assert(xl_mysql_async_cancel_and_close(NULL) == mariadb_cancel(NULL));
    for (int mode = 0; mode < 6; ++mode) {
        MysqlAsync *a = open_async();
        assert(a);
        if (mode != 0) wait_async(a);
        const char sql[] = "SELECT SLEEP(2)";
        if (mode == 1) {
            assert(xl_mysql_async_start(a, ASYNC_QUERY, sql, sizeof(sql) - 1, 0) == 1);
            assert(a->events);
        } else if (mode == 2) {
            assert(xl_mysql_async_prepare_named(a, "slow", sql, sizeof(sql) - 1) == 1);
            wait_async(a);
            assert(xl_mysql_async_statement_start(a, ASYNC_EXECUTE, NULL, 0, 0) == 1);
            assert(a->events);
        } else if (mode == 3) {
            assert(xl_mysql_async_start(a, ASYNC_SEND, "SELECT 1", 8, 0) == 1);
            wait_async(a);
            assert(a->awaiting_reply);
        } else if (mode == 4) {
            assert(xl_mysql_async_start(a, ASYNC_QUERY, "SELECT 2", 8, 1) == 1);
            wait_async(a);
            assert(a->result->rows && !a->result->buffered);
        } else if (mode == 5) {
            assert(xl_mysql_async_start(a, ASYNC_END, NULL, 0, 0) == 1);
            wait_async(a);
            assert(!a->client);
        }
        int rc = xl_mysql_async_cancel_and_close(a);
        if (mode == 5) assert(rc == mariadb_cancel(NULL));
        assert(live == initial);
    }
    puts("MySQL async cancel and close cleanup ok");
}

static void test_async_split(void)
{
    size_t initial = live;
    MysqlAsync *a = open_async();
    assert(a);
    wait_async(a);
    size_t baseline = live;
    char sql[] = "SELECT 17 UNION ALL SELECT 23";
    assert(!xl_mysql_async_start(a, ASYNC_READ_REPLY, NULL, 0, 0));
    fail_after = 1;
    assert(xl_mysql_async_start(a, ASYNC_SEND, sql, sizeof(sql) - 1, 0) == -1);
    assert(!fail_after && !xl_mysql_async_awaiting_reply(a) && live == baseline);
    assert(xl_mysql_async_start(a, ASYNC_SEND, sql, sizeof(sql) - 1, 0) == 1);
    memset(sql, 'z', sizeof(sql) - 1);
    wait_async(a);
    assert(xl_mysql_async_awaiting_reply(a) && !xl_mysql_async_take(a));
    assert(!async_idle(a) && !xl_mysql_async_start(a, ASYNC_PING, NULL, 0, 0));
    assert(!xl_mysql_async_start(a, ASYNC_END, NULL, 0, 0));
    fail_after = 1;
    assert(xl_mysql_async_start(a, ASYNC_READ_REPLY, NULL, 0, 0) == -1);
    assert(!fail_after && xl_mysql_async_awaiting_reply(a) && live == baseline);
    assert(xl_mysql_async_start(a, ASYNC_READ_REPLY, NULL, 0, 0) == 1);
    wait_async(a);
    assert(!xl_mysql_async_awaiting_reply(a));
    MysqlQuery *q = xl_mysql_async_take(a);
    assert(q && xl_mysql_next(q) && xl_mysql_length(q, 0) == 2);
    xl_mysql_dispose(q);
    assert(async_idle(a) && live == baseline);
    const char discard[] = "SELECT 31";
    assert(xl_mysql_async_start(a, ASYNC_SEND, discard, sizeof(discard) - 1, 0) == 1);
    wait_async(a);
    assert(xl_mysql_async_awaiting_reply(a));
    xl_mysql_async_destroy(a);
    assert(live == initial);
    puts("MySQL async split retry and close ok");
}

static void test_split_query(void *db)
{
    const char select_rows[] = "SELECT 1 UNION ALL SELECT 2";
    size_t retained = live;
    fail_after = 1;
    assert(!xl_mysql_send_query(db, select_rows, sizeof(select_rows) - 1));
    assert(!fail_after && !xl_mysql_busy(db) && live == retained);
    for (int buffered = 0; buffered <= 1; ++buffered) {
        void *pending = xl_mysql_send_query(db, select_rows, sizeof(select_rows) - 1);
        assert(pending && !xl_mysql_code(pending) && xl_mysql_busy(db));
        assert(!xl_mysql_send_query(db, select_rows, sizeof(select_rows) - 1));
        assert(xl_mysql_advance(pending) == -1);
        assert(xl_mysql_read_query_result(pending, buffered));
        assert(!xl_mysql_read_query_result(pending, buffered));
        assert(xl_mysql_next(pending));
        fail_after = 1;
        assert(!xl_mysql_copy(pending, 0) && !fail_after);
        xl_mysql_dispose(pending);
        assert(!xl_mysql_busy(db) && live == retained);
        assert(!mysql_ping(xl_mysql_client(db)));
    }
    void *unread = xl_mysql_send_query(db, select_rows, sizeof(select_rows) - 1);
    assert(unread && !xl_mysql_code(unread));
    xl_mysql_dispose(unread);
    assert(!xl_mysql_busy(db) && live == retained);
    assert(!mysql_ping(xl_mysql_client(db)));
    puts("MySQL split query allocation recovery ok");
}

static void test_direct(void *db)
{
    size_t before = live;
    const char *params[] = {"west", NULL};
    /* Query, input array, output descriptors, and output cells. A failed
     * allocation after execute must drain the result before the next call. */
    for (unsigned int n = 1; n <= 4; ++n) {
        fail_after = n;
        MysqlQuery *q = xl_mysql_execute_direct(db, "SELECT ?, ?", params, 2);
        assert(!fail_after && (n == 1 ? !q : q && q->error_code));
        xl_mysql_dispose(q);
        assert(live == before);
    }
    MysqlQuery *q = xl_mysql_execute_direct(db, "SELECT ? AS zone, ?", params, 2);
    assert(q && !q->error_code && xl_mysql_columns(q) == 2);
    assert(!xl_mysql_field_list(q));
    assert(!strcmp(xl_mysql_column(q, 0), "zone") && xl_mysql_field(q, 0));
    xl_mysql_dispose(q);
    q = xl_mysql_execute_direct(db, "SELECT ?", NULL, 1);
    assert(q && !strcmp(q->sqlstate, "07001"));
    xl_mysql_dispose(q);
    const char sql[] = "SELECT ? AS amount";
    void *s = xl_mysql_prepare(db, sql, sizeof(sql) - 1);
    assert(xl_mysql_statement_ready(s));
    fail_after = 1;
    assert(!xl_mysql_statement_metadata(s, 0) && !fail_after);
    q = xl_mysql_statement_metadata(s, 0);
    assert(q && xl_mysql_columns(q) == 1 && !strcmp(xl_mysql_column(q, 0), "amount"));
    xl_mysql_dispose(q);
    q = xl_mysql_statement_metadata(s, 1);
    assert(q && !q->rows && !q->error_code);
    xl_mysql_dispose(q);
    xl_mysql_statement_close(s);
    assert(live == before);
    puts("MySQL direct and metadata allocation recovery ok");
}

static void test_driver_threads(void)
{
    assert(!xl_mysql_thread_depth());
    failed_thread_start = 1;
    assert(!xl_mysql_thread_enter() && !xl_mysql_thread_depth());
    xl_mysql_thread_leave();
    assert(thread_starts == 1 && thread_ends == 0);
    failed_thread_start = 0;
    assert(xl_mysql_thread_enter() && xl_mysql_thread_enter());
    assert(thread_starts == 2 && xl_mysql_thread_depth() == 2);
    xl_mysql_thread_leave();
    assert(!thread_ends && xl_mysql_thread_depth() == 1);
    xl_mysql_thread_leave();
    xl_mysql_thread_leave();
    assert(thread_ends == 1 && !xl_mysql_thread_depth());
    thread_depth = INT_MAX;
    assert(!xl_mysql_thread_enter() && thread_depth == INT_MAX);
    thread_depth = 0;
    assert(xl_mysql_thread_enter());
    xl_mysql_thread_leave();
    assert(thread_starts == 3 && thread_ends == 2);
}

static void test_metrics(void *db)
{
    MYSQL empty = {0};
    unsigned status;
    unsigned long server, extended, requested, packet, buffer;
    size_t received, sent;
    int thread_safe, embedded;
    assert(xl_mysql_driver_info(&thread_safe, &embedded, &packet, &buffer));
    assert(thread_safe == !!mysql_thread_safe() && embedded == !!mysql_embedded());
    assert(packet && buffer);
    assert(!xl_mysql_metrics(&empty, &status, &server, &extended, &requested, &received, &sent));
    assert(!status && !server && !extended && !requested && !received && !sent);
    MYSQL *c = xl_mysql_client(db);
    empty.extension = c->extension;
    assert(!xl_mysql_metrics(&empty, &status, &server, &extended, &requested, &received, &sent));
    assert(xl_mysql_metrics(c, &status, &server, &extended, &requested, &received, &sent));
    assert(status == c->server_status && server == c->server_capabilities && requested == c->client_flag);
    assert(received && sent);
}

int main(int argc, char **argv)
{
    test_driver_threads();
    check_field_headers();
    check_charset_buffers();
    check_hex_string();
    const char *user = getenv("XLANG_MYSQL_USER");
    assert(user && *user);
    void *db = xl_mysql_open(setting("XLANG_MYSQL_HOST", "localhost"),
                             (unsigned int)atoi(setting("XLANG_MYSQL_PORT", "3306")), user,
                             setting("XLANG_MYSQL_PASSWORD", ""), "mysql",
                             setting("XLANG_MYSQL_SOCKET", ""), 5);
    if (!xl_mysql_ready(db)) fprintf(stderr, "MySQL fixture connection: %s\n", xl_mysql_connection_error(db));
    assert(xl_mysql_ready(db));
    if (argc == 2 && !strcmp(argv[1], "--local-only")) {
        test_local_input(db);
        test_local_blocks(db, 1);
        assert(!((MysqlConnection *)db)->statements);
        xl_mysql_close(db);
        assert(!live);
        mysql_library_end();
        puts("MySQL local callbacks restored after success and failure");
        return 0;
    }
    int bulk_only = argc == 2 && !strcmp(argv[1], "--bulk-only");
    assert(argc == 1 || bulk_only);
    test_metrics(db);
    test_reconnect(db);
    test_change_user(db);
    test_reset_and_statistics(db);
    test_direct(db);
    test_async_catalog();
    test_async_cancel();
    test_async_split();
    test_split_query(db);
    if (!bulk_only) test_catalog(db);
    test_connection_attributes();
    test_local_blocks(db, 0);
    test_local_input(db);
    test_bulk(db, bulk_only);
    test_async_batch(bulk_only, 0);
    test_async_batch(bulk_only, 65536);
    if (bulk_only) {
        assert(!((MysqlConnection *)db)->statements);
        xl_mysql_close(db);
        assert(!live);
        mysql_library_end();
        puts("MySQL bulk allocation failures and statement cleanup ok");
        return 0;
    }
    size_t baseline = live;
    const char sql[] = "SELECT ?";
    for (unsigned int n = 1; n <= 3; ++n) {
        fail_after = n;
        void *failed = xl_mysql_prepare(db, sql, sizeof(sql) - 1);
        assert(!fail_after && !xl_mysql_statement_ready(failed));
        if (n == 1) assert(!failed);
        else assert(failed && !strcmp(xl_mysql_state(xl_mysql_statement_status(failed)), "HY001"));
        xl_mysql_statement_close(failed);
        assert(live == baseline);
    }
    void *s = xl_mysql_prepare(db, sql, sizeof(sql) - 1);
    char payload[257];
    memset(payload, 'Q', sizeof(payload));
    payload[64] = 0;
    assert(xl_mysql_statement_ready(s) && xl_mysql_bind_bytes(s, 0, payload, sizeof(payload)));
    memset(payload, 'R', sizeof(payload));
    fail_after = 1;
    assert(!xl_mysql_bind_bytes(s, 0, payload, sizeof(payload)) && !fail_after);
    memset(payload, 'Q', sizeof(payload));
    payload[64] = 0;
    size_t retained = live;
    for (unsigned int n = 1; n <= 4; ++n) {
        fail_after = n;
        void *result = xl_mysql_statement_execute(s);
        if (n == 1) assert(!result);
        else if (n <= 3) assert(result && !strcmp(xl_mysql_state(result), "HY001"));
        else assert(result && xl_mysql_next(result) && !xl_mysql_copy(result, 0));
        assert(!fail_after);
        xl_mysql_dispose(result);
        assert_roundtrip(s, payload, sizeof(payload));
        assert(live == retained);
    }
    for (unsigned int n = 0; n < 128; ++n) {
        void *result = xl_mysql_statement_execute(s);
        assert(result && !xl_mysql_code(result));
        xl_mysql_dispose(result); /* Simulate an exception before the first fetch. */
        assert_roundtrip(s, payload, sizeof(payload));
        assert(live == retained);
    }
    for (unsigned int n = 1; n <= 4; ++n) {
        fail_after = n;
        void *cursor = xl_mysql_statement_rows(db, s);
        assert(xl_mysql_busy(db) == (cursor != NULL));
        if (n == 1) assert(!cursor);
        else if (n <= 3) assert(!strcmp(xl_mysql_state(cursor), "HY001"));
        else {
            assert(xl_mysql_row_count(cursor) == 1 && xl_mysql_next(cursor));
            assert(!xl_mysql_copy(cursor, 0));
        }
        assert(!fail_after);
        xl_mysql_dispose(cursor);
        assert(!xl_mysql_busy(db) && live == retained);
        assert_roundtrip(s, payload, sizeof(payload));
    }
    const char select_rows[] = "SELECT 1 UNION ALL SELECT 2";
    for (unsigned int i = 0; i < 8; ++i) {
        void *owner = xl_mysql_prepare(db, select_rows, sizeof(select_rows) - 1);
        void *cursor = xl_mysql_statement_rows(db, owner);
        assert(cursor && !xl_mysql_code(cursor) && xl_mysql_row_count(cursor) == 2);
        assert(!xl_mysql_statement_rows(db, owner) && !xl_mysql_statement_rows(db, s));
        xl_mysql_statement_close(owner);
        assert(xl_mysql_bookmark(cursor, 0));
        assert(xl_mysql_seek(cursor, 1) && xl_mysql_next(cursor) && !xl_mysql_next(cursor));
        assert(xl_mysql_bookmark(cursor, 1) && xl_mysql_next(cursor));
        char *cell = xl_mysql_copy(cursor, 0);
        assert(cell && *cell == '1');
        xl_mysql_free(cell);
        xl_mysql_finish(cursor);
        assert(!xl_mysql_busy(db) && !xl_mysql_rows_open(cursor));
        xl_mysql_dispose(cursor);
        assert(live == retained);
    }
    for (int buffered = 0; buffered <= 1; ++buffered) {
        fail_after = 1;
        assert(!xl_mysql_rows(db, select_rows, sizeof(select_rows) - 1, buffered));
        assert(!xl_mysql_busy(db) && !fail_after && live == retained);
        void *later = xl_mysql_prepare(db, sql, sizeof(sql) - 1);
        assert(xl_mysql_statement_ready(later));
        void *rows = xl_mysql_rows(db, select_rows, sizeof(select_rows) - 1, buffered);
        assert(rows && xl_mysql_busy(db) && xl_mysql_statement_busy(later));
        xl_mysql_statement_close(later);
        assert(xl_mysql_next(rows));
        fail_after = 1;
        assert(!xl_mysql_copy(rows, 0) && !fail_after);
        xl_mysql_dispose(rows);
        assert(!xl_mysql_busy(db) && live == retained);
        assert_roundtrip(s, payload, sizeof(payload));
    }
    if (getenv("XLANG_MYSQL_PROCEDURES")) {
        const char call[] = "CALL xl_mysql_fixture.two_sets(?)";
        void *sets = xl_mysql_prepare(db, call, sizeof(call) - 1);
        assert(xl_mysql_statement_ready(sets) && xl_mysql_bind_text(sets, 0, "41", 2));
        size_t before = live;
        for (unsigned int n = 1; n <= 2; ++n) {
            void *q = xl_mysql_statement_execute(sets);
            assert(q && !xl_mysql_code(q) && xl_mysql_next(q));
            fail_after = n;
            assert(xl_mysql_advance(q) == -1 && !fail_after);
            assert(!strcmp(xl_mysql_state(q), "HY001"));
            xl_mysql_dispose(q);
            assert(live == before);
            assert_roundtrip(sets, "41", 2);
        }
        xl_mysql_statement_close(sets);
        assert(live == retained);
    }
    const char use_schema[] = "USE information_schema";
    void *schema = xl_mysql_query(db, use_schema, sizeof(use_schema) - 1);
    assert(schema && !xl_mysql_code(schema));
    xl_mysql_dispose(schema);
    void *item = NULL;
    size_t size = 0;
    assert(xl_mysql_track(db, -1, 1, &item, &size) < 0);
    fail_after = 1;
    assert(xl_mysql_track(db, SESSION_TRACK_SCHEMA, 1, &item, &size) < 0 && !fail_after);
    assert(xl_mysql_track(db, SESSION_TRACK_SCHEMA, 1, &item, &size) == 1);
    assert(size == 18 && !memcmp(item, "information_schema", size));
    xl_mysql_free(item);
    assert(live == retained);
    void *other = xl_mysql_prepare(db, sql, sizeof(sql) - 1);
    assert(other && xl_mysql_bind_text(other, 0, "", 0));
    assert(xl_mysql_send_long_data(other, 0, "open", 4));
    void *active = xl_mysql_rows(db, select_rows, sizeof(select_rows) - 1, 0);
    assert(active && xl_mysql_rows_open(active));
    xl_mysql_close(db);
    assert(!xl_mysql_rows_open(active));
    xl_mysql_dispose(active);
    assert(!xl_mysql_statement_ready(s) && !xl_mysql_statement_ready(other));
    xl_mysql_statement_close(s);
    xl_mysql_statement_close(other);
    assert(!live);
    test_async();
    test_async_statement();
    test_named_statements();
    mysql_library_end();
    puts("MySQL bridge allocation failures and statement cleanup ok");
    return 0;
}
