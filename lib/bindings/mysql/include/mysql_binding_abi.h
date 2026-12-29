#ifndef XLANG_MYSQL_BINDING_ABI_H
#define XLANG_MYSQL_BINDING_ABI_H

#include <stddef.h>
#include <stdint.h>

void *xl_mysql_plugin_open(const char *, int, const char *, int, const char *);
void *xl_mysql_plugin_register(const char *, int, const char *);
void xl_mysql_plugin_close(void *);
int xl_mysql_plugin_status(void *);
unsigned int xl_mysql_plugin_number(void *, int);
const char *xl_mysql_plugin_text(void *, int);

void *xl_mysql_open_tls(const char *host, unsigned int port, const char *user, const char *password,
                        const char *database, const char *socket_path, unsigned int timeout, void *attributes,
                        const char *ca, const char *directory, const char *cert,
                        const char *key, const char *ciphers);
void *xl_mysql_async_open_tls(const char *host, unsigned int port, const char *user, const char *password,
                              const char *db, const char *path, unsigned int timeout, void *attributes,
                              const char *ca, const char *directory, const char *cert,
                              const char *key, const char *ciphers);
int xl_mysql_field_length(const char *row, size_t length, size_t offset, int copy,
                          size_t *next, uint64_t *value, unsigned long *raw, void **field);
void *xl_mysql_replica_new(void);
void xl_mysql_replica_close(void *handle);
int xl_mysql_replica_set(void *handle, const char *name, unsigned position,
                         unsigned replica, unsigned flags, int semi);
int xl_mysql_replica_get(void *handle, unsigned long *position, unsigned *replica,
                         unsigned *flags, unsigned *semi);
const char *xl_mysql_replica_name(void *handle);
unsigned xl_mysql_replica_errno(void *handle);
const char *xl_mysql_replica_error(void *handle);
int xl_mysql_replica_ready(void *connection);
int xl_mysql_replica_start(void *client, const char *name, unsigned position,
                           unsigned replica, unsigned flags, void **out);
void *xl_mysql_replica_filter(const char *database, const char *table);
void xl_mysql_replica_clear(void *filter);
void xl_mysql_replica_dispose(void *filter);
int xl_mysql_replica_read(void *stream, void *filter, unsigned *kind, unsigned *timestamp,
                          unsigned *server, unsigned *length, unsigned *position,
                          unsigned *flags, uint64_t *xid);
int xl_mysql_replica_image(void *filter, unsigned *columns, uint64_t *table_id);
int xl_mysql_replica_value(void *filter, unsigned column, unsigned *type, uint64_t *bits,
                           int64_t *number, double *real, void **data, size_t *size);
int xl_mysql_replica_next(void *stream, unsigned *kind, unsigned *timestamp,
                          unsigned *server, unsigned *length, unsigned *position,
                          unsigned *flags, uint64_t *xid);
int xl_mysql_binlog_header(const char *data, size_t size, size_t offset,
                           unsigned *timestamp, unsigned *server, unsigned *length,
                           unsigned *next, unsigned *flags, uint64_t *transaction);
int xl_mysql_binlog_verify(const char *data, size_t size, size_t offset,
                           int policy, unsigned *checksum);
int xl_mysql_dyn_restore(void *handle, const char *data, size_t size);
int xl_mysql_dyn_available(void);
void *xl_mysql_dyn_new(int named, unsigned slots);
void xl_mysql_dyn_close(void *handle);
int xl_mysql_dyn_set(void *handle, int number, const char *key, size_t size, int type,
                     int64_t integer, uint64_t positive, double real, const char *data, size_t length,
                     unsigned charset, int date, int time, int micros, int negative, void *child);
int xl_mysql_dyn_apply(void *handle, void *edits, int replace);
int xl_mysql_dyn_check(void *handle);
int xl_mysql_dyn_named(void *handle);
int xl_mysql_dyn_count(void *handle);
int xl_mysql_dyn_compare(const char *a, size_t alen, const char *b, size_t blen);
int xl_mysql_dyn_find(void *handle, int number, const char *key, size_t size, int exists, void **result);
int xl_mysql_dyn_list(void *handle, int mode, void **result);
int xl_mysql_dyn_key(void *list, unsigned index, int *number, void **key, size_t *size);
int xl_mysql_dyn_value(void *list, unsigned index, int64_t *integer, uint64_t *positive, double *real,
                       void **data, size_t *size, unsigned *charset, int *date, int *time, int *micros, int *negative);
int xl_mysql_dyn_output(void *handle, int json, void **data, size_t *size);
int xl_mysql_dyn_convert(void *item, int conversion, int64_t *integer, double *real, void **text, size_t *size);

int xl_mysql_thread_enter(void);
void xl_mysql_thread_leave(void);
int xl_mysql_thread_depth(void);
int xl_mysql_driver_info(int *thread_safe, int *embedded, unsigned long *packet, unsigned long *buffer);
int xl_mysql_metrics(void *client, unsigned *status, unsigned long *server, unsigned long *extended,
                     unsigned long *requested, size_t *received, size_t *sent);
void *xl_mysql_async_idle_client(void *handle);
int64_t xl_mysql_async_timeout_seconds(void *handle);
void *xl_mysql_attributes_new(void);
void xl_mysql_attributes_close(void *client);
int xl_mysql_attribute_add(void *client, const char *key, const char *value);
int xl_mysql_attribute_remove(void *client, const char *key);
int xl_mysql_attributes_reset(void *client);
void *xl_mysql_attributes_snapshot(void *client);
void *xl_mysql_async_attributes(void *connection);
unsigned xl_mysql_attributes_count(void *list);
const char *xl_mysql_attribute_text(void *list, unsigned index, int value);
void xl_mysql_attributes_free(void *list);

void xl_mysql_character_set_info(void *client, const char *lookup, unsigned number, int *status,
                                unsigned *id, unsigned *state, unsigned *min_bytes, unsigned *max_bytes,
                                unsigned *code_page, const char **name, const char **collation,
                                const char **directory, const char **encoding, const char **comment);
int xl_mysql_convert(const char *data, size_t length, const char *source, const char *target,
                     size_t capacity, void **output, size_t *written, size_t *consumed, int *code);
int xl_mysql_escape(void *client, const char *data, size_t length, void **output, size_t *written);
void *xl_mysql_hex_string(const char *data, size_t length);
const char *xl_mysql_last_info(void *client);
const char *xl_mysql_tls_cipher(void *client);
int xl_mysql_is_mariadb(void *client);

const char *xl_mysql_async_statement_name(void *connection);
int xl_mysql_async_statement_count(void *connection);
int xl_mysql_async_select_statement(void *connection, const char *name);
int xl_mysql_async_prepare_named(void *connection, const char *name, const char *sql, size_t size);
int xl_mysql_async_statement_start(void *connection, int command, const char *data, size_t size, unsigned index);
int xl_mysql_reconnect(void *connection);
int xl_mysql_change_user(void *handle, const char *user, const char *password, const char *database);
int xl_mysql_async_change_user(void *handle, const char *user, const char *password, const char *database);
int xl_mysql_reset_connection(void *connection);
const char *xl_mysql_statistics(void *connection);
const char *xl_mysql_async_statistics(void *connection);
int xl_mysql_async_awaiting_reply(void *connection);
int xl_mysql_async_start(void *connection, int command, const char *text, size_t length, int enabled);
int xl_mysql_track(void *connection, int kind, int first, void **data, size_t *length);
void *xl_mysql_statement_rows(void *connection, void *statement);
void *xl_mysql_rows(void *connection, const char *sql, size_t length, int buffered);
int xl_mysql_multi_statements(void *client, int enabled);
void *xl_mysql_list(void *connection, int kind, const char *table, const char *pattern);
int xl_mysql_field_data(void *field, int kind, void **data, size_t *size);
void *xl_mysql_send_query(void *connection, const char *sql, size_t length);
int xl_mysql_read_query_result(void *request, int buffered);
int xl_mysql_local_file_policy(void *client, int operation);
int xl_mysql_local_input_enabled(void *connection);
typedef int (*XlMysqlLocalRead)(void *, void *, int);
int xl_mysql_local_chunk(void *block, const char *data, size_t bytes);
void *xl_mysql_load_local_stream(void *connection, const char *sql, size_t length, const char *name,
                                 XlMysqlLocalRead reader, void *user);
void *xl_mysql_load_local(void *connection, const char *sql, size_t length, const char *name,
                          const char *data, size_t bytes);
void *xl_mysql_query_text(void *connection, const char *sql);
void *xl_mysql_query(void *connection, const char *sql, size_t length);
void *xl_mysql_execute_text(void *connection, const char *sql, const char *const *parameters, int count);
void *xl_mysql_execute_direct(void *connection, const char *sql, const char *const *parameters, int count);
void *xl_mysql_statement_metadata(void *statement, int parameters);
void *xl_mysql_prepare(void *connection, const char *sql, size_t length);
int xl_mysql_bind_bytes(void *statement, unsigned int index, const char *data, size_t length);
int xl_mysql_bind_text(void *statement, unsigned int index, const char *data, size_t length);
int xl_mysql_bind_decimal(void *statement, unsigned int index, const char *data, size_t length);
int xl_mysql_send_long_data(void *statement, unsigned int index, const char *data, size_t length);

#endif
