/* Offline fixture. Count bridge allocations only, leaving the SDK's own
 * allocator and its packed values untouched. Compile in this directory. */
#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#endif
#include <mysql.h>

#if defined(_WIN32) && !defined(XL_MYSQL_NO_DYNCOL)
static unsigned calls, fail_at, live;
static void *tracked_malloc(size_t n)
{
    if (++calls == fail_at) return NULL;
    void *p = malloc(n);
    if (p) ++live;
    return p;
}

static void *tracked_calloc(size_t n, size_t width)
{
    if (++calls == fail_at) return NULL;
    void *p = calloc(n, width);
    if (p) ++live;
    return p;
}

static void tracked_free(void *p)
{
    if (p) {
        assert(live);
        --live;
    }
    free(p);
}

#define malloc tracked_malloc
#define calloc tracked_calloc
#define free tracked_free
#include "mysql_binding.c"
#undef free
#undef calloc
#undef malloc

static int batch(void *doc, int replace, const char *code)
{
    void *edits = xl_mysql_dyn_new(1, 2);
    if (!edits) return ER_DYNCOL_RESOURCE;
    int rc = xl_mysql_dyn_set(edits, -1, "sku", 3, DYN_COL_STRING, 0, 0, 0, code, strlen(code), 33,
                              0, 0, 0, 0, NULL);
    if (!rc) rc = xl_mysql_dyn_set(edits, -1, "pieces", 6, DYN_COL_INT, 19, 0, 0, NULL, 0, 0,
                                   0, 0, 0, 0, NULL);
    if (!rc) rc = xl_mysql_dyn_apply(doc, edits, replace);
    xl_mysql_dyn_close(edits);
    return rc;
}

static int lookup(void *doc)
{
    int rc, number, date, time, micros, negative;
    void *list = NULL, *key = NULL, *data = NULL;
    int64_t integer;
    uint64_t positive;
    double real;
    unsigned charset;
    size_t size;
    rc = xl_mysql_dyn_list(doc, 0, &list);
    if (rc < 0) return rc;
    assert(rc == 2);
    rc = xl_mysql_dyn_key(list, 0, &number, &key, &size);
    if (rc) goto done;
    assert(number == -1 && size == 3 && !memcmp(key, "sku", 3));
    xl_mysql_dyn_close(list);
    rc = xl_mysql_dyn_find(doc, -1, "sku", 3, 0, &list);
    if (rc < 0) goto done;
    assert(rc == 1);
    rc = xl_mysql_dyn_value(list, 0, &integer, &positive, &real, &data, &size, &charset,
                            &date, &time, &micros, &negative);
    if (rc < 0) goto done;
    assert(rc == DYN_COL_STRING && charset == 33 && size == 6 && !memcmp(data, "PACK-2", 6));
    xl_mysql_free(data);
    rc = xl_mysql_dyn_output(doc, 1, &data, &size);
    if (!rc) assert(size == 28 && !memcmp(data, "{\"sku\":\"PACK-2\",\"pieces\":19}", size));
done:
    xl_mysql_free(data);
    xl_mysql_free(key);
    xl_mysql_dyn_close(list);
    return rc;
}

static int exercise(unsigned failure)
{
    void *doc = xl_mysql_dyn_new(1, 0), *stored = NULL, *after = NULL;
    size_t length, n;
    assert(doc && !batch(doc, 1, "PACK-1"));
    assert(!xl_mysql_dyn_output(doc, 0, &stored, &length));
    calls = 0;
    fail_at = failure;
    int rc = xl_mysql_dyn_restore(doc, stored, length);
    if (!rc) rc = batch(doc, 0, "PACK-2");
    int committed = !rc;
    if (!rc) rc = lookup(doc);
    fail_at = 0;
    if (rc) assert(rc == ER_DYNCOL_RESOURCE && failure && calls >= failure);
    assert(!xl_mysql_dyn_output(doc, 0, &after, &n));
    assert(length == n && (memcmp(after, stored, length) != 0) == committed);
    if (committed) assert(!lookup(doc));
    xl_mysql_free(after);
    xl_mysql_free(stored);
    xl_mysql_dyn_close(doc);
    assert(live == 0);
    return rc;
}

int main(void)
{
    assert(xl_mysql_dyn_available());
    unsigned failure = 1;
    while (exercise(failure)) {
        assert(failure < 64);
        ++failure;
    }
    assert(failure > 10);
    for (unsigned i = 0; i < 32; ++i) assert(!exercise(0));
    printf("MySQL dynamic column allocation failures %u and 32 lifecycles ok\n", failure - 1);
    return 0;
}
#else
#include "mysql_binding.c"

int main(void)
{
    assert(!xl_mysql_dyn_available());
    assert(!xl_mysql_dyn_new(1, 0));
    xl_mysql_dyn_close(NULL);
    puts("MySQL dynamic columns unavailable ok");
    return 0;
}
#endif
