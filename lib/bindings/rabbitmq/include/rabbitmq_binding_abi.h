#ifndef XLANG_RABBITMQ_BINDING_ABI_H
#define XLANG_RABBITMQ_BINDING_ABI_H

#include <stddef.h>
#include <stdint.h>
#include <__xl_runtime/xrt_decl.h>
#include "rabbitmq_fields_abi.h"

void *xl_rabbit_open(const char *host, int port, const char *user, const char *password,
                    const char *vhost, int timeout_ms);
void xl_rabbit_close(void *connection);
int xl_rabbit_ready(void *channel);
void xl_rabbit_failure(void *handle, int *response, int *library_error, unsigned int *close_method,
                      unsigned short *reply_code, unsigned int *failed_method, xbytesview *text);
void xl_rabbit_failure_for(void *handle, int connection_only, int *response, int *library_error, unsigned int *close_method,
                      unsigned short *reply_code, unsigned int *failed_method, xbytesview *text);
const char *xl_rabbit_error(void *channel);
int xl_rabbit_is_blocked(void *handle);
void xl_rabbit_poll_block(void *handle, int timeout_ms, int *status, int *blocked, xbytesview *reason);
const char *xl_rabbit_connection_error(void *connection);
void *xl_rabbit_channel_open(void *connection, unsigned int requested);
unsigned int xl_rabbit_channel_number(void *channel);
unsigned int xl_rabbit_channel_max(void *connection);
int xl_rabbit_channel_close(void *channel);
void xl_rabbit_channel_free(void *channel);

enum {
    XL_RABBIT_CONSUMER_ACTIVE = 0,
    XL_RABBIT_CONSUMER_CANCELLED = 1,
    XL_RABBIT_CONSUMER_BROKER_CANCELLED = 2,
    XL_RABBIT_CONSUMER_CHANNEL_CLOSED = 3,
};

int xl_rabbit_qos(void *channel, unsigned int prefetch_size, unsigned short prefetch_count, int global);
void *xl_rabbit_consume(void *channel, const char *queue, const char *tag, int no_local,
                       int no_ack, int exclusive, void *arguments);
void xl_rabbit_consumer_tag(void *consumer, xstrview *tag);
int xl_rabbit_consumer_state(void *consumer);
const char *xl_rabbit_consumer_error(void *consumer);
int xl_rabbit_consumer_poll(void *consumer, int timeout_ms, void **delivery);
int xl_rabbit_consumer_cancel(void *consumer);
void xl_rabbit_consumer_free(void *consumer);
int xl_rabbit_poll_return(void *channel, int timeout_ms, void **message);
void xl_rabbit_return_details(void *message, unsigned short *reply_code, xstrview *reply_text,
                             xstrview *exchange, xstrview *routing_key);
int xl_rabbit_recover(void *channel, int requeue);
int xl_rabbit_recover_async(void *channel, int requeue);
void xl_rabbit_dispose(void *delivery);
int xl_rabbit_ack_selected(void *channel, uint64_t tag, int multiple);
int xl_rabbit_nack(void *channel, uint64_t tag, int multiple, int requeue);
int xl_rabbit_reject(void *channel, uint64_t tag, int requeue);
int xl_rabbit_confirm_select(void *channel);
int xl_rabbit_poll_confirmation(void *channel, int timeout_ms, uint64_t *sequence, int *acknowledged,
                                int *multiple, int *requeue);
uint64_t xl_rabbit_publish_tracked(void *channel, const char *exchange, const char *routing_key,
                                 const char *body, size_t size);
int xl_rabbit_tx_select(void *channel);
int xl_rabbit_tx_commit(void *channel);
int xl_rabbit_tx_rollback(void *channel);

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

void xl_rabbit_declare_queue_args(void *channel, const char *name, int passive, int durable,
                                int exclusive, int auto_delete, void *arguments,
                                xstrview *declared_name, unsigned int *message_count, unsigned int *consumer_count);
int xl_rabbit_declare_exchange_args(void *channel, const char *exchange, const char *kind,
                                  int passive, int durable, int auto_delete, int internal,
                                  void *arguments);
int xl_rabbit_bind_queue_args(void *channel, const char *queue, const char *exchange, const char *routing_key,
                             void *arguments);
int xl_rabbit_unbind_queue_args(void *channel, const char *queue, const char *exchange, const char *routing_key,
                               void *arguments);
int xl_rabbit_bind_exchange_args(void *channel, const char *destination, const char *source, const char *routing_key,
                                void *arguments);
int xl_rabbit_unbind_exchange_args(void *channel, const char *destination, const char *source, const char *routing_key,
                                  void *arguments);

#endif
