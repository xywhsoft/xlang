#include <assert.h>
#include <stdlib.h>

static int fail_next_allocation;

static void *confirmation_malloc(size_t size)
{
    if (fail_next_allocation) {
        fail_next_allocation = 0;
        return NULL;
    }
    return malloc(size);
}

#define malloc confirmation_malloc
#include "../native/rabbitmq_binding.c"
#undef malloc

int main(void)
{
    const char *port = getenv("XLANG_RABBIT_PORT");
    assert(port && *port);
    void *root = xl_rabbit_open("127.0.0.1", atoi(port), "guest", "guest", "/", 5000);
    assert(xl_rabbit_ready(root));
    RabbitChannel *publisher = xl_rabbit_channel_open(root, 2);
    assert(publisher && xl_rabbit_confirm_select(publisher));
    RabbitConnection *client = publisher->client;

    amqp_basic_nack_t nack = {UINT64_C(0xfedcba9876543210), 1, 1};
    amqp_frame_t frame = {0};
    frame.frame_type = AMQP_FRAME_METHOD;
    frame.channel = publisher->number;
    frame.payload.method = (amqp_method_t){AMQP_BASIC_NACK_METHOD, &nack};
    RabbitConfirmation observed;
    assert(dispatch_frame(client, &frame, publisher, &observed) == 1);
    assert(observed.sequence == nack.delivery_tag && !observed.acknowledged && observed.multiple && observed.requeue);

    amqp_basic_ack_t ack = {UINT64_C(9), 1};
    frame.payload.method = (amqp_method_t){AMQP_BASIC_ACK_METHOD, &ack};
    assert(dispatch_frame(client, &frame, NULL, NULL) == 0);
    ack.delivery_tag = 10;
    fail_next_allocation = 1;
    assert(dispatch_frame(client, &frame, NULL, NULL) == -1);
    assert(!xl_rabbit_ready(publisher) && !xl_rabbit_ready(root));
    uint64_t sequence;
    int accepted, multiple, requeue;
    assert(xl_rabbit_poll_confirmation(publisher, 0, &sequence, &accepted, &multiple, &requeue) == 1);
    assert(sequence == 9 && accepted && multiple && !requeue);
    assert(xl_rabbit_poll_confirmation(publisher, 0, &sequence, &accepted, &multiple, &requeue) == -1);
    assert(sequence == 0 && !accepted && !multiple && !requeue);
    xl_rabbit_channel_free(publisher);
    xl_rabbit_close(root);
    puts("RabbitMQ native confirmation fields and allocation failure ok");
    return 0;
}
