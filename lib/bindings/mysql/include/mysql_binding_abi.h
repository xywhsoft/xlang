#ifndef XLANG_MYSQL_BINDING_ABI_H
#define XLANG_MYSQL_BINDING_ABI_H

#include <stddef.h>

void *xl_mysql_query(void *connection, const char *sql, size_t length);
void *xl_mysql_execute_text(void *connection, const char *sql, const char *const *parameters, int count);

#endif
