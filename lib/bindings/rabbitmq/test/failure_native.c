// Compile with rabbitmq_fields.c and the pinned rabbitmq-c library.
// A disconnected SDK state keeps reply decoding deterministic without I/O.
#include <assert.h>
#include "../native/rabbitmq_binding.c"

int main(void)
{
    RabbitConnection client = {0};
    RabbitChannel probe = {.client = &client};
    RabbitChannel sibling = {.client = &client};
    int kind, status = 0;
    unsigned int method, failed;
    unsigned short code;
    xbytesview text;
    xl_rabbit_failure(&probe, &kind, &status, &method, &code, &failed, &text);
    assert(kind == AMQP_RESPONSE_NONE);
    assert(!status && !method && !code && !failed && !text.Size);

    unsigned char original[255], scratch[255];
    for (size_t i = 0; i < sizeof(original); i++) original[i] = (unsigned char)(i + 3);
    memcpy(scratch, original, sizeof(scratch));
    amqp_channel_close_t close = {AMQP_NOT_FOUND, {sizeof(scratch), scratch}, 50, 10};
    amqp_rpc_reply_t reply = {.reply_type = AMQP_RESPONSE_SERVER_EXCEPTION,
                              .reply = {AMQP_CHANNEL_CLOSE_METHOD, &close}};
    assert(!handle_reply(&client, &probe, reply, 0));
    memset(scratch, 0, sizeof(scratch));
    xl_rabbit_failure(&sibling, &kind, &status, &method, &code, &failed, &text);
    assert(kind == AMQP_RESPONSE_NONE);
    assert(!transport_error(&client, AMQP_STATUS_HEARTBEAT_TIMEOUT));
    xl_rabbit_failure(&sibling, &kind, &status, &method, &code, &failed, &text);
    assert(kind == AMQP_RESPONSE_LIBRARY_EXCEPTION);
    assert(status == AMQP_STATUS_HEARTBEAT_TIMEOUT && !method && !code && !failed && !text.Size);
    xl_rabbit_failure(&probe, &kind, &status, &method, &code, &failed, &text);
    assert(kind == AMQP_RESPONSE_SERVER_EXCEPTION);
    assert(!status && method == AMQP_CHANNEL_CLOSE_METHOD && code == AMQP_NOT_FOUND);
    assert(failed == AMQP_QUEUE_DECLARE_METHOD && text.Size == sizeof(original));
    assert(!memcmp(text.Data, original, sizeof(original)));

    RabbitConnection other = {0};
    other.primary.client = &other;
    amqp_connection_close_t gone = {AMQP_CONNECTION_FORCED, {0, NULL}, 0, 0};
    reply.reply = (amqp_method_t){AMQP_CONNECTION_CLOSE_METHOD, &gone};
    assert(!handle_reply(&other, NULL, reply, 0));
    assert(!transport_error(&other, AMQP_STATUS_SOCKET_CLOSED));
    xl_rabbit_failure(&other.primary, &kind, &status, &method, &code, &failed, &text);
    assert(kind == AMQP_RESPONSE_SERVER_EXCEPTION);
    assert(!status && method == AMQP_CONNECTION_CLOSE_METHOD && code == AMQP_CONNECTION_FORCED);
    assert(!failed && !text.Size);
    puts("RabbitMQ close and transport diagnostics ok");
}
