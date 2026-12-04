#include "pg_binding.h"

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>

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
    reject_allocation = false;
    puts("PostgreSQL parameter allocation rollback ok");
    return 0;
}
