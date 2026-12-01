#ifndef XLANG_RABBITMQ_BINDING_ABI_H
#define XLANG_RABBITMQ_BINDING_ABI_H

#include <stddef.h>

int xl_rabbit_publish(void *connection, const char *queue, const char *body, size_t size);

#endif
