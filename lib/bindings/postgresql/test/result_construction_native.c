#include "pg_observers.h"

#include <libpq-fe.h>
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool reject_bridge_allocation;
static bool partial_attributes;
static unsigned attribute_calls;

#ifdef XL_PG_VENDOR_ALLOC_FAILURE
static unsigned vendor_malloc_countdown;
static unsigned vendor_failures;
void *__libc_malloc(size_t size);

void *malloc(size_t size)
{
    if (vendor_malloc_countdown && --vendor_malloc_countdown == 0) {
        ++vendor_failures;
        return NULL;
    }
    return __libc_malloc(size);
}
#endif

void *xl_pg_test_malloc(size_t size)
{
    return reject_bridge_allocation ? NULL : malloc(size);
}

int xl_pg_test_set_result_attrs(PGresult *result, int count, PGresAttDesc *attributes)
{
    ++attribute_calls;
    if (!partial_attributes)
        return PQsetResultAttrs(result, count, attributes);
#ifdef XL_PG_VENDOR_ALLOC_FAILURE
    /* Permit the descriptor block, then fail the allocation for the large column name. */
    vendor_malloc_countdown = 2;
    int status = PQsetResultAttrs(result, count, attributes);
    assert(vendor_failures == 1 && vendor_malloc_countdown == 0);
    return status;
#else
    /* Exercise the bridge's partial-result classification using a matched libpq result. */
    assert(PQsetResultAttrs(result, count, attributes));
    return 0;
#endif
}

int main(void)
{
    void *result = NULL;
    void *pin = NULL;
    assert(xl_pg_make_empty_result(NULL, PGRES_TUPLES_OK, &result, &pin));
    assert(result && !pin);

    char first_name[] = "first";
    char long_name[4096];
    char last_name[] = "last";
    memset(long_name, 'z', sizeof(long_name) - 1);
    long_name[sizeof(long_name) - 1] = '\0';
    const xl_pg_result_attribute attributes[] = {
        {first_name, 4000000001u, 7, 0, 1043, -1, 44},
        {long_name, 0, 0, 1, 17, -1, -1},
        {last_name, 13, 2, 1, 23, 4, -1},
    };
    reject_bridge_allocation = true;
    assert(xl_pg_set_result_attrs(result, attributes, 3) == 0);
    assert(attribute_calls == 0 && PQnfields(result) == 0);
    reject_bridge_allocation = false;
    assert(xl_pg_set_result_attrs(result, attributes, 3) == 1);
    assert(attribute_calls == 1 && PQnfields(result) == 3);
    assert(PQfname(result, 0) != first_name && strcmp(PQfname(result, 0), first_name) == 0);
    assert(PQftable(result, 0) == 4000000001u && PQftablecol(result, 0) == 7);
    assert(PQfformat(result, 1) == 1 && PQftype(result, 2) == 23);
    assert(PQfsize(result, 2) == 4 && PQfmod(result, 0) == 44);
    assert(xl_pg_set_result_attrs(result, attributes, 3) == 0 && attribute_calls == 1);

    assert(xl_pg_set_result_cell(result, 0, 0, NULL, 0, 0));
    assert(xl_pg_set_result_cell(result, 0, 1, NULL, 0, 1));
    assert(PQgetisnull(result, 0, 0) && !PQgetisnull(result, 0, 1));
    assert(!xl_pg_set_result_cell(result, 1, 0, "x", (size_t)INT_MAX + 1, 1));
    assert(PQntuples(result) == 1);

    assert(PQresultAlloc(result, SIZE_MAX) == NULL);
    unsigned char *memory = PQresultAlloc(result, 8192);
    assert(memory && (uintptr_t)memory % _Alignof(uint64_t) == 0);
    memory[0] = 11;
    memory[8191] = 22;
    assert(memory[0] + memory[8191] == 33);
    PQclear(result);

    assert(xl_pg_make_empty_result(NULL, PGRES_TUPLES_OK, &result, &pin));
    partial_attributes = true;
    assert(xl_pg_set_result_attrs(result, attributes, 3) == -1 && PQnfields(result) == 3);
#ifdef XL_PG_VENDOR_ALLOC_FAILURE
    assert(PQfname(result, 1) == NULL && PQfname(result, 2) == last_name);
#endif
    assert(xl_pg_set_result_attrs(result, attributes, 3) == 0 && attribute_calls == 2);
    PQclear(result);
    puts("PostgreSQL native result construction ok");
    return 0;
}
