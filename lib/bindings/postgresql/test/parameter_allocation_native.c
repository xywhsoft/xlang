#include "pg_binding.h"

#include <libpq-fe.h>
#include <libpq/libpq-fs.h>
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>

_Static_assert(INV_READ == 0x00040000 && INV_WRITE == 0x00020000, "Large object access flags");
_Static_assert(SEEK_SET == 0 && SEEK_CUR == 1 && SEEK_END == 2, "Large object seek origins");
_Static_assert(_Generic(&lo_read, int (*)(PGconn *, int, char *, size_t): 1, default: 0),
               "Large object read ABI");
_Static_assert(_Generic(&lo_lseek64, int64_t (*)(PGconn *, int, int64_t, int): 1, default: 0),
               "Large object seek ABI");

static unsigned allocation_attempts;
static bool reject_allocation;

void *__real_malloc(size_t size);

void *__wrap_malloc(size_t size)
{
    if (!reject_allocation)
        return __real_malloc(size);
    assert(size > 0);
    ++allocation_attempts;
    return NULL;
}

int main(void)
{
    xl_pg_parameter parameters[17] = {{0}};
    void *result = parameters;
    reject_allocation = true;

    /* The adapter must exit before calling libpq with the null connection. */
    assert(xl_pg_exec_params(NULL, "SELECT 1", parameters, 17, 0, &result) == -1);
    assert(result == NULL);
    result = parameters;
    assert(xl_pg_exec_prepared(NULL, "x", parameters, 17, 0, &result) == -1);
    assert(result == NULL);
    assert(xl_pg_send_params(NULL, "SELECT 1", parameters, 17, 0) == -1);
    assert(xl_pg_send_prepared(NULL, "x", parameters, 17, 0) == -1);
    assert(allocation_attempts == 4);

    assert(xl_pg_send_params(NULL, "SELECT 1", parameters, 65536, 0) == -1);
    assert(xl_pg_send_prepared(NULL, "x", NULL, 1, 0) == -1);
    assert(allocation_attempts == 4);

    const char *keywords[] = {"dbname"};
    const char *values[] = {"postgres"};
    assert(xl_pg_connect_params(keywords, values, 1, 0) == NULL);
    assert(xl_pg_connect_start_params(keywords, values, 0, 0) == NULL);

    size_t length = 42;
    result = parameters;
    assert(xl_pg_escape_string(NULL, "x", SIZE_MAX, &result, &length) == -1);
    assert(result == NULL && length == 0 && allocation_attempts == 4);
    assert(xl_pg_escape_string(NULL, "x", 1, &result, &length) == -1);
    assert(result == NULL && length == 0);
    assert(xl_pg_escape_string_legacy("x", 1, &result, &length) == -1);
    assert(result == NULL && length == 0 && allocation_attempts == 6);
    reject_allocation = false;
    puts("PostgreSQL parameter allocation rollback ok");
    return 0;
}
