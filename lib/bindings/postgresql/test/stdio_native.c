#include "pg_stdio.h"

#include <libpq-fe.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void same_bytes(FILE *expected, FILE *actual)
{
    assert(fflush(expected) == 0 && xl_pg_flush_output(actual) == 0);
    rewind(expected);
    rewind(actual);
    int byte;
    int count = 0;
    while ((byte = fgetc(expected)) != EOF) {
        assert(fgetc(actual) == byte);
        ++count;
    }
    assert(count > 0 && fgetc(actual) == EOF && !ferror(expected) && !ferror(actual));
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    PGresult *result = PQmakeEmptyPGresult(NULL, PGRES_TUPLES_OK);
    assert(result);
    PGresAttDesc columns[] = {
        {.name = "label", .typid = 25, .typlen = -1, .atttypmod = -1},
        {.name = "number", .typid = 23, .typlen = 4, .atttypmod = -1},
    };
    assert(PQsetResultAttrs(result, 2, columns));
    assert(PQsetvalue(result, 0, 0, "hello", 5) && PQsetvalue(result, 0, 1, "42", 2));
    assert(PQsetvalue(result, 1, 0, NULL, -1) && PQsetvalue(result, 1, 1, "", 0));

    FILE *expected = tmpfile();
    FILE *actual = tmpfile();
    assert(expected && actual);

    char *names[] = {"new label", "", NULL};
    PQprintOpt options = {
        .header = 1, .align = 1, .standard = 1, .pager = 1,
        .fieldSep = "::", .tableOpt = "class=example", .caption = "test caption", .fieldName = names,
    };
    xl_pg_print_options bridge = {1, 1, 1, 0, 0, 1, "::", "class=example", "test caption"};
    PQprint(expected, result, &options);
    assert(xl_pg_print(result, actual, &bridge, (const char *const *)names, 3) == 0);
    options.html3 = options.expanded = 1;
    bridge.html = bridge.expanded = 1;
    PQprint(expected, result, &options);
    assert(xl_pg_print(result, actual, &bridge, (const char *const *)names, 3) == 0);
    PQdisplayTuples(result, expected, 1, NULL, 1, 0);
    assert(xl_pg_display_tuples(result, actual, 1, NULL, 1, 0) == 0);
    PQprintTuples(result, expected, 0, 1, 12);
    assert(xl_pg_print_tuples(result, actual, 0, 1, 12) == 0);
    same_bytes(expected, actual);
    assert(fclose(expected) == 0 && xl_pg_close_output(actual) == 0);

    FILE *read_only = fopen(argv[1], "rb");
    assert(read_only);
    assert(xl_pg_print_tuples(result, read_only, 1, 0, 0) != 0);
    assert(xl_pg_output_status(read_only) != 0 && xl_pg_flush_output(read_only) != 0);
    assert(xl_pg_close_output(read_only) != 0);

    actual = tmpfile();
    assert(actual);
    assert(xl_pg_print(result, actual, &bridge, (const char *const *)names, 2) != 0);
    assert(ftell(actual) == 0);
    assert(xl_pg_close_output(actual) == 0);
    PQclear(result);
    puts("PostgreSQL matched native stdio and write errors ok");
    return 0;
}
