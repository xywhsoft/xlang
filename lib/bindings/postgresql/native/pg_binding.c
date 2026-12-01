#include "pg_binding.h"

#include <libpq-fe.h>
#include <stddef.h>

void *xl_pg_exec_text(void *connection, const char *sql,
                      const char *const *parameters, int count)
{
    return PQexecParams(connection, sql, count, NULL, parameters, NULL, NULL, 0);
}

const char *xl_pg_error_field(void *result, int field)
{
    const char *text = PQresultErrorField(result, field);
    return text ? text : "";
}
