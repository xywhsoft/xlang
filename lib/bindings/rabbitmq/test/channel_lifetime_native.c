#include "rabbitmq_binding_abi.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int allocation_failure;

void *xl_rabbit_test_calloc(size_t count, size_t size)
{
    if (allocation_failure) {
        allocation_failure = 0;
        return NULL;
    }
    return calloc(count, size);
}

int main(void)
{
    const char *port = getenv("XLANG_RABBIT_PORT");
    assert(port && *port);
    allocation_failure = 1;
    assert(!xl_rabbit_open("127.0.0.1", atoi(port), "guest", "guest", "/", 5000));

    void *connection = xl_rabbit_open("127.0.0.1", atoi(port), "guest", "guest", "/", 5000);
    assert(xl_rabbit_ready(connection));
    assert(xl_rabbit_channel_max(connection) >= 3);
    void *first = xl_rabbit_channel_open(connection, 2);
    assert(first && xl_rabbit_ready(first));

    allocation_failure = 1;
    assert(!xl_rabbit_channel_open(connection, 3));
    assert(strstr(xl_rabbit_connection_error(connection), "allocate RabbitMQ channel"));
    assert(xl_rabbit_ready(first));
    void *second = xl_rabbit_channel_open(connection, 3);
    assert(second && xl_rabbit_channel_number(second) == 3);
    assert(xl_rabbit_channel_close(first));
    assert(!xl_rabbit_ready(first));
    void *replacement = xl_rabbit_channel_open(connection, 2);
    assert(replacement && xl_rabbit_ready(replacement));
    xl_rabbit_channel_free(first);
    assert(xl_rabbit_ready(replacement));

    xl_rabbit_close(connection);
    assert(!xl_rabbit_ready(second) && !xl_rabbit_ready(replacement));
    assert(strstr(xl_rabbit_error(second), "connection is closed"));
    assert(xl_rabbit_channel_close(second));
    xl_rabbit_channel_free(replacement);
    xl_rabbit_channel_free(second);
    puts("RabbitMQ native channel lifetime and allocation failure ok");
    return 0;
}
