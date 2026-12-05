#ifndef XLANG_RABBITMQ_PROPERTIES_ABI_H
#define XLANG_RABBITMQ_PROPERTIES_ABI_H

#include <stddef.h>
#include <stdint.h>
#include <__xl_runtime/xrt_decl.h>

typedef struct xl_rabbit_properties_input {
    unsigned int numeric_flags;
    uint8_t delivery_mode;
    uint8_t priority;
    uint64_t timestamp;
    xstrview content_type;
    xstrview content_encoding;
    xstrview correlation_id;
    xstrview reply_to;
    xstrview expiration;
    xstrview message_id;
    xstrview type;
    xstrview user_id;
    xstrview app_id;
    xstrview cluster_id;
} xl_rabbit_properties_input;

int xl_rabbit_publish_properties(void *channel, const char *exchange, const char *routing_key,
                                 const char *body, size_t length, int tracked, void *headers,
                                 const xl_rabbit_properties_input *input, uint64_t *sequence);
int xl_rabbit_publish_options(void *channel, const char *exchange, const char *routing_key,
                              const char *body, size_t length, int tracked, void *headers,
                              const xl_rabbit_properties_input *input, int mandatory, int immediate,
                              uint64_t *sequence);
void *xl_rabbit_get_auto_ack(void *channel, const char *queue);
void xl_rabbit_delivery_route(void *delivery, xstrview *exchange, xstrview *routing_key,
                              unsigned int *remaining_messages, int *redelivered);
void xl_rabbit_delivery_property_numbers(void *delivery, unsigned int *flags, uint8_t *delivery_mode,
                                          uint8_t *priority, uint64_t *timestamp);
void xl_rabbit_delivery_property_text(void *delivery,
                                     xstrview *content_type,
                                     xstrview *content_encoding,
                                     xstrview *correlation_id,
                                     xstrview *reply_to,
                                     xstrview *expiration,
                                     xstrview *message_id,
                                     xstrview *type,
                                     xstrview *user_id,
                                     xstrview *app_id,
                                     xstrview *cluster_id);
int xl_rabbit_delivery_headers(void *delivery, void **out);

#endif
