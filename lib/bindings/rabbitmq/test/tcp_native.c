/* Compile with rabbitmq_fields.c, rabbitmq-c and (on Windows) ws2_32.
 * The loopback listener and both socket endpoints belong to this process. */
#include <assert.h>
#include <stdio.h>
#ifdef _WIN32
#include <winsock2.h>
typedef int SocketLength;
#define close_socket closesocket
#else
#include <sys/time.h>
#include <sys/socket.h>
typedef socklen_t SocketLength;
#define close_socket close
#endif
#include <rabbitmq-c/amqp.h>
#include <rabbitmq-c/tcp_socket.h>

static int fail_owner;

static amqp_socket_t *allocate_owner(amqp_connection_state_t state)
{
    if (fail_owner) return NULL;
    return amqp_tcp_socket_new(state);
}

#define amqp_tcp_socket_new allocate_owner
#include "../native/rabbitmq_binding.c"

static int valid_socket(int fd)
{
    int type;
    SocketLength size = sizeof(type);
    return !getsockopt(fd, SOL_SOCKET, SO_TYPE, (char *)&type, &size);
}

static void reject(int fd)
{
    void *primary = xl_rabbit_tcp_from_descriptor(fd, 1);
    assert(primary && !xl_rabbit_protocol_native(primary));
    xl_rabbit_close(primary);
    assert(valid_socket(fd));
}

int main(void)
{
#ifdef _WIN32
    WSADATA wsa;
    assert(!WSAStartup(MAKEWORD(2, 2), &wsa));
#endif
    int server = (int)socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    assert(server >= 0);
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    assert(!bind(server, (struct sockaddr *)&address, sizeof(address)));
    assert(!listen(server, 1));
    SocketLength size = sizeof(address);
    assert(!getsockname(server, (struct sockaddr *)&address, &size));
    reject(server);
    int udp = (int)socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    assert(udp >= 0 && !connect(udp, (struct sockaddr *)&address, size));
    reject(udp);
    assert(!close_socket(udp));
    int client = (int)socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    assert(client >= 0);
    reject(client);
    assert(!connect(client, (struct sockaddr *)&address, size));
    int peer = (int)accept(server, NULL, NULL);
    assert(peer >= 0);

    fail_owner = 1;
    reject(client);
    fail_owner = 0;
    assert(send(client, "a", 1, 0) == 1);
    char letter;
    assert(recv(peer, &letter, 1, 0) == 1 && letter == 'a');

    void *view = xl_rabbit_tcp_from_descriptor(client, 0);
    assert(view && xl_rabbit_protocol_native(view));
    int copy = xl_rabbit_connection_socket(view);
    assert(copy != client && valid_socket(copy));
    xl_rabbit_close(view);
    assert(!valid_socket(copy) && valid_socket(client));
    void *owner = xl_rabbit_tcp_from_descriptor(client, 1);
    assert(owner && xl_rabbit_protocol_native(owner));
    assert(xl_rabbit_connection_socket(owner) == client);
#ifndef _WIN32
    assert((fcntl(client, F_GETFL) & O_NONBLOCK) && (fcntl(client, F_GETFD) & FD_CLOEXEC));
#endif
    assert(xl_rabbit_tcp_header(owner));
    char header[8];
    int used = 0;
    while (used < 8) {
        int n = (int)recv(peer, header + used, 8 - used, 0);
        assert(n > 0);
        used += n;
    }
    assert(!memcmp(header, "AMQP\0\0\x09\x01", 8));
    xl_rabbit_close(owner);
    assert(!valid_socket(client));
    assert(!close_socket(peer));
    assert(!close_socket(server));
#ifdef _WIN32
    WSACleanup();
#endif
    puts("RabbitMQ TCP copy, adoption, allocation rollback and close ok");
    return 0;
}
