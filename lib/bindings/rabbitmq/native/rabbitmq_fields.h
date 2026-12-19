#ifndef XLANG_RABBITMQ_FIELDS_H
#define XLANG_RABBITMQ_FIELDS_H

#include <rabbitmq-c/amqp.h>
#include "../include/rabbitmq_fields_abi.h"

typedef struct xl_rabbit_field xl_rabbit_field;

/* The table borrows an immutable, complete field for one synchronous API call. */
#ifndef _WIN32
__attribute__((visibility("hidden")))
#endif
int xl_rabbit_field_table(const xl_rabbit_field *field, amqp_table_t *out);

#ifndef _WIN32
__attribute__((visibility("hidden")))
#endif
size_t xl_rabbit_field_size(const xl_rabbit_field *field);

#ifndef _WIN32
__attribute__((visibility("hidden")))
#endif
int xl_rabbit_field_snapshot_table(const amqp_table_t *table, void **out);

#endif
