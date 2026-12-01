#include "pg_binding.h"

#include <libpq-fe.h>
#include <stddef.h>

void *xl_pg_exec_text(void *connection, const char *sql,
                      const char *const *parameters, int count)
{
    return PQexecParams(connection, sql, count, NULL, parameters, NULL, NULL, 0);
}
