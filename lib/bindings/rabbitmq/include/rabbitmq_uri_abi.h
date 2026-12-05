#ifndef XLANG_RABBITMQ_URI_ABI_H
#define XLANG_RABBITMQ_URI_ABI_H

#include <stddef.h>
#include <__xl_runtime/xrt_decl.h>

int xl_rabbit_parse_uri(const char *uri, size_t length, void **parsed);
void xl_rabbit_release_uri(void *parsed);
void xl_rabbit_uri_details(void *parsed, xstrview *host, int *port, xstrview *user, xstrview *password,
                           xstrview *vhost, int *tls);
void xl_rabbit_default_uri(xstrview *host, int *port, xstrview *user, xstrview *password,
                           xstrview *vhost, int *tls);

#endif
