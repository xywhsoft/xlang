#include "pg_binding.h"

#include <libpq-fe.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int lookup(PGconn *connection, const char *signature)
{
    const char *values[] = {signature};
    PGresult *result = PQexecParams(connection, "SELECT $1::regprocedure::oid",
                                  1, NULL, values, NULL, NULL, 0);
    assert(PQresultStatus(result) == PGRES_TUPLES_OK && PQntuples(result) == 1);
    unsigned long oid = strtoul(PQgetvalue(result, 0, 0), NULL, 10);
    assert(oid > 0 && oid <= INT32_MAX);
    PQclear(result);
    return (int)oid;
}

static PGconn *connect_fixture(const char *options)
{
    PGconn *connection = PQconnectdb(options);
    if (PQstatus(connection) != CONNECTION_OK)
        fputs(PQerrorMessage(connection), stderr);
    assert(PQstatus(connection) == CONNECTION_OK);
    return connection;
}

static void verify_integer(PGconn *connection)
{
    int oid = lookup(connection, "pg_catalog.int4pl(integer,integer)");
    PQArgBlock integers[] = {
        {.len = 4, .isint = 1, .u.integer = -14},
        {.len = 4, .isint = 1, .u.integer = 56},
    };
    int expected = 0, length = 0;
    PGresult *result = PQfn(connection, oid, &expected, &length, 1, integers, 2);
    assert(PQresultStatus(result) == PGRES_COMMAND_OK && length == 4 && expected == 42);
    PQclear(result);

    unsigned char output[sizeof(int) + 2] = {'L'};
    output[sizeof(output) - 1] = 'R';
    result = PQfnBounded(connection, oid, output + 1, sizeof(int), &length, 1, integers, 2);
    int integer = 0;
    memcpy(&integer, output + 1, sizeof(integer));
    assert(PQresultStatus(result) == PGRES_COMMAND_OK && length == 4 && integer == expected);
    assert(output[0] == 'L' && output[sizeof(output) - 1] == 'R');
    PQclear(result);
}

static void verify_bytes(PGconn *connection)
{
    int oid = lookup(connection, "pg_catalog.byteacat(bytea,bytea)");
    xl_pg_fast_arg arguments[] = {
        {.data = "a\0", .data_size = 2},
        {.data = "cd", .data_size = 2},
    };
    char output[] = "L----R";
    void *result = NULL;
    int length = 0;
    assert(xl_pg_fast_path_bytes(connection, (uint32_t)oid, output + 1, 4,
                                 arguments, 2, &result, &length) == 0);
    assert(PQresultStatus(result) == PGRES_COMMAND_OK && length == 4);
    assert(memcmp(output, "La\0cdR", 6) == 0);
    PQclear(result);

    memcpy(output, "L----R", sizeof(output));
    assert(xl_pg_fast_path_bytes(connection, (uint32_t)oid, output + 1, 3,
                                 arguments, 2, &result, &length) == 0);
    assert(PQresultStatus(result) == PGRES_FATAL_ERROR && length == 4);
    assert(PQstatus(connection) == CONNECTION_BAD && memcmp(output, "L----R", 6) == 0);
    PQclear(result);
}

int main(void)
{
    char unused = 'x';
    void *result = &unused;
    int length = 0;
    assert(xl_pg_fast_path_bytes(NULL, 0, &unused, SIZE_MAX, NULL, 0, &result, &length) == -2);
    assert(result == NULL && length == 0 && unused == 'x');
    const char *options = getenv("XLANG_PG_CONNINFO");
    assert(options && *options);
    PGconn *connection = connect_fixture(options);
    verify_integer(connection);
    verify_bytes(connection);
    PQfinish(connection);
    puts("PostgreSQL native fast-path capacity and legacy integer ok");
    return 0;
}
