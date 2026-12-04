#ifndef XLANG_RABBITMQ_BINDING_ABI_H
#define XLANG_RABBITMQ_BINDING_ABI_H

#include <stddef.h>
#include <__xl_runtime/xrt_decl.h>

int xl_rabbit_publish(void *connection, const char *queue, const char *body, size_t size);
int xl_rabbit_publish_to(void *connection, const char *exchange, const char *routing_key,
                         const char *body, size_t size);
void xl_rabbit_declare_queue(void *connection, const char *name, int passive, int durable,
                             int exclusive, int auto_delete, xstrview *declared_name,
                             unsigned int *message_count, unsigned int *consumer_count);
int xl_rabbit_purge_queue(void *connection, const char *queue, unsigned int *message_count);
int xl_rabbit_delete_queue(void *connection, const char *queue, int if_unused, int if_empty,
                           unsigned int *message_count);
int xl_rabbit_declare_exchange(void *connection, const char *exchange, const char *kind,
                              int passive, int durable, int auto_delete, int internal);
int xl_rabbit_delete_exchange(void *connection, const char *exchange, int if_unused);
int xl_rabbit_bind_queue(void *connection, const char *queue, const char *exchange, const char *routing_key);
int xl_rabbit_unbind_queue(void *connection, const char *queue, const char *exchange, const char *routing_key);
int xl_rabbit_bind_exchange(void *connection, const char *destination, const char *source, const char *routing_key);
int xl_rabbit_unbind_exchange(void *connection, const char *destination, const char *source, const char *routing_key);

#endif
