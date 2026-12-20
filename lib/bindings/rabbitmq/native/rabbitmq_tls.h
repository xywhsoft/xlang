#ifndef XLANG_RABBITMQ_TLS_H
#define XLANG_RABBITMQ_TLS_H

#include <rabbitmq-c/amqp.h>
#include "../include/rabbitmq_connection_abi.h"

#ifndef _WIN32
__attribute__((visibility("hidden")))
#endif
int xl_rabbit_configure_tls(amqp_socket_t *socket, const xl_rabbit_tls_options *options,
                            const char *key, size_t key_length, const char **operation);

#ifndef _WIN32
__attribute__((visibility("hidden")))
#endif
int xl_rabbit_select_engine(const char *name);

#ifndef _WIN32
__attribute__((visibility("hidden")))
#endif
int xl_rabbit_configure_tls_ex(amqp_socket_t *socket, const xl_rabbit_tls_options *options,
                               const char *key, size_t key_length, const char *engine_key,
                               const char **operation);

#endif
