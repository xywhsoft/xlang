// Compare the deprecated SDK entry points with their documented replacements.
// The harness supplies a disposable local instance with a stable catalog.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#endif
#include <mongoc/mongoc.h>

#ifdef __GNUC__
// The deprecated declarations are the reference under test in this file.
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif

static size_t length(char **names)
{
    size_t n = 0;
    while (names[n]) ++n;
    return n;
}

static bool contains(char **names, const char *name)
{
    for (size_t i = 0; names[i]; ++i)
        if (!strcmp(names[i], name)) return true;
    return false;
}

static void enumerate(mongoc_cursor_t *cursor, char **names)
{
    const bson_t *row;
    bson_error_t error = {0};
    size_t n = 0;
    assert(cursor);
    while (mongoc_cursor_next(cursor, &row)) {
        bson_iter_t field;
        assert(bson_iter_init_find(&field, row, "name") && BSON_ITER_HOLDS_UTF8(&field));
        assert(contains(names, bson_iter_utf8(&field, NULL)));
        ++n;
    }
    assert(!mongoc_cursor_error(cursor, &error) && n == length(names));
    mongoc_cursor_destroy(cursor);
}

static void compare_catalog(mongoc_client_t *client)
{
    bson_error_t error = {0};
    char **old = mongoc_client_get_database_names(client, &error);
    assert(old && length(old) > 0);
    char **current = mongoc_client_get_database_names_with_opts(client, NULL, &error);
    assert(current && current != old && length(current) == length(old));
    for (size_t i = 0; old[i]; ++i)
        assert(contains(current, old[i]));
    bson_strfreev(old);

    // The old cursor constructor ignores its error output. Errors are
    // returned by the cursor, in contrast to the names function.
    error.code = 73;
    mongoc_cursor_t *cursor = mongoc_client_find_databases(client, &error);
    assert(error.code == 73);
    enumerate(cursor, current);
    enumerate(mongoc_client_find_databases_with_opts(client, NULL), current);
    bson_strfreev(current);

    bson_t invalid = BSON_INITIALIZER;
    assert(BSON_APPEND_INT32(&invalid, "filter", 42));
    error.code = 0;
    assert(!mongoc_client_get_database_names_with_opts(client, &invalid, &error) && error.code);
    cursor = mongoc_client_find_databases_with_opts(client, &invalid);
    bson_destroy(&invalid);
    const bson_t *row;
    assert(cursor && !mongoc_cursor_next(cursor, &row));
    assert(mongoc_cursor_error(cursor, &error) && error.code);
    mongoc_cursor_destroy(cursor);
}

static void compare_arrays(void)
{
    bson_t a = BSON_INITIALIZER, b = BSON_INITIALIZER;
    bson_t left, right;
    assert(bson_append_array_begin(&a, "items", -1, &left));
    assert(bson_append_array_unsafe_begin(&b, "items", -1, &right));
    for (uint32_t i = 0; i < 512; ++i) {
        const char *key;
        char text[16];
        size_t len = bson_uint32_to_string(i, &key, text, sizeof(text));
        assert(bson_append_int32(&left, key, (int)len, (int32_t)i));
        assert(bson_append_int32(&right, key, (int)len, (int32_t)i));
    }
    assert(bson_append_array_end(&a, &left));
    assert(bson_append_array_end(&b, &right));
    assert(a.len == b.len && !memcmp(bson_get_data(&a), bson_get_data(&b), a.len));
    bson_destroy(&a);
    bson_destroy(&b);
}

int main(void)
{
    const char *location = getenv("XLANG_MONGODB_URI");
    assert(location && *location);
    mongoc_init();
    compare_arrays();
    bson_error_t error = {0};
    mongoc_uri_t *uri = mongoc_uri_new_with_error(location, &error);
    assert(uri);
    const mongoc_host_list_t *host = mongoc_uri_get_hosts(uri);
    struct in_addr address;
    assert(host && !host->next && inet_pton(AF_INET, host->host, &address) == 1);
    assert(ntohl(address.s_addr) == INADDR_LOOPBACK);
    mongoc_client_t *direct = mongoc_client_new(location);
    mongoc_client_t *parsed = mongoc_client_new_from_uri(uri);
    mongoc_client_t *checked = mongoc_client_new_from_uri_with_error(uri, &error);
    mongoc_client_pool_t *legacy = mongoc_client_pool_new(uri);
    mongoc_client_pool_t *pool = mongoc_client_pool_new_with_error(uri, &error);
    assert(direct && parsed && checked && legacy && pool);
    mongoc_uri_destroy(uri);
    compare_catalog(direct);
    compare_catalog(parsed);
    compare_catalog(checked);
    mongoc_client_destroy(direct);
    mongoc_client_destroy(parsed);
    mongoc_client_destroy(checked);
    mongoc_client_t *one = mongoc_client_pool_pop(legacy);
    mongoc_client_t *two = mongoc_client_pool_pop(pool);
    assert(one && two);
    compare_catalog(one);
    compare_catalog(two);
    mongoc_client_pool_push(legacy, one);
    mongoc_client_pool_push(pool, two);
    mongoc_client_pool_destroy(legacy);
    mongoc_client_pool_destroy(pool);
    mongoc_cleanup();
    puts("MongoDB catalog constructors, arrays and cursor errors ok");
}
