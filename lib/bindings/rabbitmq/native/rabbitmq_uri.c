#include <rabbitmq-c/amqp.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../include/rabbitmq_uri_abi.h"

#if defined(_WIN32) && defined(XL_SERVICE_BUILD_DLL)
#define API __declspec(dllexport)
#else
#define API
#endif

typedef struct {
    struct amqp_connection_info address;
    size_t length;
    char uri[];
} RabbitUri;

static int hex_digit(unsigned char digit)
{
    if (digit >= '0' && digit <= '9') return digit - '0';
    digit |= 0x20;
    return digit >= 'a' && digit <= 'f' ? digit - 'a' + 10 : -1;
}

static int copy_uri(char *out, const char *input, size_t length)
{
    for (size_t i = 0; i < length; ++i) {
        char current = input[i];
        if (!current) return 0;
        if (current == '%') {
            if (length - i < 3) return 0;
            int high = hex_digit((unsigned char)input[i + 1]);
            int low = hex_digit((unsigned char)input[i + 2]);
            if (high < 0 || low < 0 || (high == 0 && low == 0)) return 0;
            if (high >= 8) {
                /* The upstream parser rejects %XX above CHAR_MAX. These bytes
                   are outside ASCII and cannot become AMQP URI delimiters. */
                *out++ = (char)(high * 16 + low);
                i += 2;
                continue;
            }
        }
        *out++ = current;
    }
    *out = '\0';
    return 1;
}

API void xl_rabbit_release_uri(void *handle)
{
    RabbitUri *parsed = handle;
    if (!parsed) return;
    volatile char *bytes = parsed->uri;
    for (size_t i = 0; i < parsed->length; ++i) bytes[i] = 0;
    free(parsed);
}

API int xl_rabbit_parse_uri(const char *uri, size_t length, void **out)
{
    *out = NULL;
    if (!uri || !length || length > SIZE_MAX - sizeof(RabbitUri) - 1) return AMQP_STATUS_BAD_URL;
    RabbitUri *parsed = malloc(sizeof(*parsed) + length + 1);
    if (!parsed) return AMQP_STATUS_NO_MEMORY;
    parsed->length = length;
    int status = copy_uri(parsed->uri, uri, length) ? amqp_parse_url(parsed->uri, &parsed->address) : AMQP_STATUS_BAD_URL;
    if (status == AMQP_STATUS_OK) *out = parsed;
    else xl_rabbit_release_uri(parsed);
    return status;
}

static void uri_details(const struct amqp_connection_info *address, xstrview *host, int *port, xstrview *user,
                        xstrview *password, xstrview *vhost, int *tls)
{
    *host = (xstrview){address->host, strlen(address->host)};
    *port = address->port;
    *user = (xstrview){address->user, strlen(address->user)};
    *password = (xstrview){address->password, strlen(address->password)};
    *vhost = (xstrview){address->vhost, strlen(address->vhost)};
    *tls = address->ssl;
}

API void xl_rabbit_uri_details(void *handle, xstrview *host, int *port, xstrview *user, xstrview *password,
                               xstrview *vhost, int *tls)
{
    const RabbitUri *parsed = handle;
    uri_details(&parsed->address, host, port, user, password, vhost, tls);
}

API void xl_rabbit_default_uri(xstrview *host, int *port, xstrview *user, xstrview *password,
                               xstrview *vhost, int *tls)
{
    struct amqp_connection_info defaults;
    amqp_default_connection_info(&defaults);
    uri_details(&defaults, host, port, user, password, vhost, tls);
}
