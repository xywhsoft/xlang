#ifndef XLANG_MYSQL_BINDING_ABI_H
#define XLANG_MYSQL_BINDING_ABI_H

#include <stddef.h>

void *xl_mysql_query(void *connection, const char *sql, size_t length);
void *xl_mysql_execute_text(void *connection, const char *sql, const char *const *parameters, int count);
void *xl_mysql_prepare(void *connection, const char *sql, size_t length);
int xl_mysql_bind_bytes(void *statement, unsigned int index, const char *data, size_t length);
int xl_mysql_bind_text(void *statement, unsigned int index, const char *data, size_t length);
int xl_mysql_bind_decimal(void *statement, unsigned int index, const char *data, size_t length);
int xl_mysql_send_long_data(void *statement, unsigned int index, const char *data, size_t length);

#endif
