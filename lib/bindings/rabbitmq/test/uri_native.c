#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail_allocation;
static int wiped;

static void *uri_malloc(size_t size)
{
    return fail_allocation ? NULL : malloc(size);
}

static void uri_free(void *memory);

#define malloc uri_malloc
#define free uri_free
#include "../native/rabbitmq_uri.c"
#undef free
#undef malloc

static void uri_free(void *memory)
{
    const RabbitUri *item = memory;
    for (size_t i = 0; i < item->length; ++i) assert(item->uri[i] == '\0');
    ++wiped;
    free(memory);
}

int main(void)
{
    char input[] = "amqp://p%40q:s%3Aret@[::1]:23/%E6%B1%89";
    void *parsed = NULL;
    assert(xl_rabbit_parse_uri(input, strlen(input), &parsed) == AMQP_STATUS_OK && parsed);
    assert(!strcmp(input, "amqp://p%40q:s%3Aret@[::1]:23/%E6%B1%89"));
    memset(input, '#', sizeof(input));
    xstrview host, user, password, vhost;
    int port, tls;
    xl_rabbit_uri_details(parsed, &host, &port, &user, &password, &vhost, &tls);
    assert(!tls && port == 23 && host.Size == 3 && !memcmp(host.Data, "::1", 3));
    assert(user.Size == 3 && !memcmp(user.Data, "p@q", 3));
    assert(password.Size == 5 && !memcmp(password.Data, "s:ret", 5));
    assert(vhost.Size == 3 && !memcmp(vhost.Data, "\xe6\xb1\x89", 3));
    xl_rabbit_release_uri(parsed);
    assert(wiped == 1);

    const char bad[] = "amqp://user:do%00not-truncate@localhost";
    assert(xl_rabbit_parse_uri(bad, sizeof(bad) - 1, &parsed) == AMQP_STATUS_BAD_URL && !parsed);
    assert(wiped == 2);
    assert(xl_rabbit_parse_uri("amqp://", SIZE_MAX, &parsed) == AMQP_STATUS_BAD_URL && !parsed);
    fail_allocation = 1;
    assert(xl_rabbit_parse_uri("amqp://", 7, &parsed) == AMQP_STATUS_NO_MEMORY && !parsed);
    assert(wiped == 2);
    puts("RabbitMQ native URI input, credential wipe and allocation failure ok");
    return 0;
}
