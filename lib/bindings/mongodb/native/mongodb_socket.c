#include "mongodb_internal.h"
#include "../include/mongodb_binding_abi.h"

typedef struct {
    mongoc_socket_t *socket;
    char local[80];
    char *peer;
} MongoSocket;

static int64_t socket_deadline(int ms)
{
    return ms <= 0 ? ms : bson_get_monotonic_time() + (int64_t)ms * 1000;
}

API void *xl_mongo_socket_open(int domain, int type, int protocol)
{
    if (!mongo_initialize()) return NULL;
    MongoSocket *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->socket = mongoc_socket_new(domain, type, protocol);
    if (s->socket) return s;
    free(s);
    return NULL;
}

API void *xl_mongo_socket_tcp(bool ipv6)
{
    return xl_mongo_socket_open(ipv6 ? AF_INET6 : AF_INET, SOCK_STREAM, IPPROTO_TCP);
}

/* Allocate before accepting so allocation failure leaves the queue intact. */
API void *xl_mongo_socket_accept(void *handle, int ms)
{
    MongoSocket *listener = handle;
    if (!listener || ms < -1) return NULL;
    MongoSocket *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->socket = mongoc_socket_accept(listener->socket, socket_deadline(ms));
    if (s->socket) return s;
    free(s);
    return NULL;
}

API void *xl_mongo_socket_move(void *handle, int read_buffer)
{
    MongoSocket *s = handle;
    if (!s || read_buffer < 0 || read_buffer > (1 << 26)) return NULL;
    mongoc_stream_t *stream = mongoc_stream_socket_new(s->socket);
    if (!stream) return NULL;
    /* The pinned driver constructors use bson_malloc0, which aborts on
     * allocation failure. No fallible binding allocations after transfer. */
    if (read_buffer) stream = mongoc_stream_buffered_new(stream, (size_t)read_buffer);
    bson_free(s->peer);
    free(s);
    return stream;
}

API bool xl_mongo_socket_close(void *handle)
{
    MongoSocket *s = handle;
    if (!s) return true;
    int rc = mongoc_socket_close(s->socket);
    mongoc_socket_destroy(s->socket);
    bson_free(s->peer);
    free(s);
    return rc == 0;
}

API bool xl_mongo_socket_closed(void *handle)
{
    MongoSocket *s = handle;
    return !s || mongoc_socket_check_closed(s->socket);
}

API int xl_mongo_socket_error(void *handle)
{
    MongoSocket *s = handle;
    return s ? mongoc_socket_errno(s->socket) : -1;
}

API int xl_mongo_socket_address(void *handle, const char *ip, int port, bool bind_local, int ms)
{
    MongoSocket *s = handle;
    if (!s || !ip || port < 0 || port > 65535 || ms < -1) return -2;
    union {
        struct sockaddr_in v4;
        struct sockaddr_in6 v6;
    } addr = {0};
    mongoc_socklen_t length;
    if (inet_pton(AF_INET, ip, &addr.v4.sin_addr) == 1) {
        addr.v4.sin_family = AF_INET;
        addr.v4.sin_port = htons((uint16_t)port);
        length = sizeof(addr.v4);
    } else if (inet_pton(AF_INET6, ip, &addr.v6.sin6_addr) == 1) {
        addr.v6.sin6_family = AF_INET6;
        addr.v6.sin6_port = htons((uint16_t)port);
        length = sizeof(addr.v6);
    } else {
        return -2;
    }
    const struct sockaddr *sa = (const struct sockaddr *)&addr;
    return bind_local ? mongoc_socket_bind(s->socket, sa, length)
                      : mongoc_socket_connect(s->socket, sa, length, socket_deadline(ms));
}

API bool xl_mongo_socket_listen(void *handle, int backlog)
{
    MongoSocket *s = handle;
    return s && backlog >= 0 && mongoc_socket_listen(s->socket, (unsigned)backlog) == 0;
}

API int xl_mongo_socket_local(void *handle)
{
    MongoSocket *s = handle;
    struct sockaddr_storage addr = {0};
    mongoc_socklen_t length = sizeof(addr);
    struct sockaddr *sa = (struct sockaddr *)&addr;
    if (!s || mongoc_socket_getsockname(s->socket, sa, &length) != 0) return -1;
    struct addrinfo info = {0};
    info.ai_addr = sa;
    info.ai_family = addr.ss_family;
    info.ai_addrlen = length;
    mongoc_socket_inet_ntop(&info, s->local, sizeof(s->local));
    if (addr.ss_family == AF_INET) return ntohs(((struct sockaddr_in *)sa)->sin_port);
    if (addr.ss_family == AF_INET6) return ntohs(((struct sockaddr_in6 *)sa)->sin6_port);
    return -1;
}

/* The xlang cstring adapter copies this view before the next call. */
API const char *xl_mongo_socket_name(void *handle, bool peer)
{
    MongoSocket *s = handle;
    if (!s) return NULL;
    if (!peer) return s->local;
    bson_free(s->peer);
    s->peer = mongoc_socket_getnameinfo(s->socket);
    return s->peer;
}

API bool xl_mongo_socket_option(void *handle, int level, int name, xbytesview value)
{
    MongoSocket *s = handle;
    return s && value.Data && value.Size && value.Size <= (1u << 26) &&
           mongoc_socket_setsockopt(s->socket, level, name, value.Data, (mongoc_socklen_t)value.Size) == 0;
}

API bool xl_mongo_socket_nodelay(void *handle, bool enabled)
{
    int flag = enabled;
    return xl_mongo_socket_option(handle, IPPROTO_TCP, TCP_NODELAY,
                                  (xbytesview){(const uint8_t *)&flag, sizeof(flag)});
}

API int xl_mongo_socket_send(void *handle, xbytesview data, int ms)
{
    MongoSocket *s = handle;
    if (!s || ms < -1 || data.Size > (1u << 26) || (data.Size && !data.Data)) return -1;
    if (!data.Size) return 0;
    return (int)mongoc_socket_send(s->socket, data.Data, data.Size, socket_deadline(ms));
}

API int xl_mongo_socket_sendv(void *handle, void *parts, int ms)
{
    MongoSocket *s = handle;
    MongoParts *batch = parts;
    if (!s || ms < -1 || !batch || !batch->writing || batch->submitted || batch->added != batch->count)
        return -1;
    batch->submitted = true;
    if (!batch->used) return 0;
    return (int)mongoc_socket_sendv(s->socket, batch->vectors, (size_t)batch->used, socket_deadline(ms));
}

API int xl_mongo_socket_recv(void *handle, void *parts, int flags, int ms)
{
    MongoSocket *s = handle;
    MongoParts *batch = parts;
    if (!s || ms < -1 || !batch || batch->writing || batch->submitted ||
        batch->count != 1 || batch->used != 1) return -1;
    batch->submitted = true;
    mongoc_iovec_t *v = &batch->vectors[0];
    ssize_t n = mongoc_socket_recv(s->socket, v->iov_base, v->iov_len, flags, socket_deadline(ms));
    v->iov_len = n > 0 && (size_t)n <= batch->total ? (size_t)n : 0;
    return n < 0 || (size_t)n > batch->total ? -1 : (int)n;
}

/* Borrow sockets only during a synchronous poll. The Windows driver uses
 * select and silently drops handles beyond FD_SETSIZE. */
typedef struct {
    int count, used;
    bool submitted;
    mongoc_socket_poll_t *sockets;
    mongoc_stream_poll_t *streams;
} MongoPoll;

static MongoPoll *mongo_poll_create(int count, bool streams)
{
    if (count < 1 || count > 65536) return NULL;
#ifdef _WIN32
    if (count > FD_SETSIZE) return NULL;
#endif
    size_t stride = streams ? sizeof(mongoc_stream_poll_t) : sizeof(mongoc_socket_poll_t);
    MongoPoll *p = calloc(1, sizeof(*p) + (size_t)count * stride);
    if (!p) return NULL;
    p->count = count;
    if (streams) p->streams = (mongoc_stream_poll_t *)(p + 1);
    else p->sockets = (mongoc_socket_poll_t *)(p + 1);
    return p;
}

API void *xl_mongo_poll_open(int count)
{
    return mongo_poll_create(count, false);
}

API void *xl_mongo_net_poll(int count)
{
    return mongo_poll_create(count, true);
}

API bool xl_mongo_poll_add(void *poll_set, void *handle, int events)
{
    MongoPoll *p = poll_set;
    if (!handle || !p || p->used >= p->count || events < 1 || events > 3) return false;
    int flags = (events & 1 ? POLLIN : 0) | (events & 2 ? POLLOUT : 0);
    int index = p->used++;
    if (p->streams) {
        p->streams[index].stream = handle;
        p->streams[index].events = flags;
    } else {
        p->sockets[index].socket = ((MongoSocket *)handle)->socket;
        p->sockets[index].events = flags;
    }
    return true;
}

API int xl_mongo_poll_wait(void *poll_set, int ms)
{
    MongoPoll *p = poll_set;
    if (!p || p->used != p->count || p->submitted || ms < 0) return -1;
    p->submitted = true;
    if (p->streams) return (int)mongoc_stream_poll(p->streams, (size_t)p->count, ms);
    return (int)mongoc_socket_poll(p->sockets, (size_t)p->count, ms);
}

API int xl_mongo_poll_events(void *poll_set, int index)
{
    MongoPoll *p = poll_set;
    if (!p || !p->submitted || index < 0 || index >= p->count) return -1;
    int flags = p->streams ? p->streams[index].revents : p->sockets[index].revents;
    return (flags & POLLIN ? 1 : 0) | (flags & POLLOUT ? 2 : 0) |
           (flags & POLLERR ? 4 : 0) | (flags & POLLHUP ? 8 : 0) | (flags & POLLNVAL ? 16 : 0);
}

API void xl_mongo_poll_close(void *poll_set)
{
    free(poll_set);
}
