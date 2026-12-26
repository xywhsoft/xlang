#include <nanomsg/nn.h>
#include <nanomsg/pubsub.h>
#include <nanomsg/reqrep.h>
#include <nanomsg/survey.h>
#include <cerrno>
#include <cstring>
#include <new>
#include "xl_nanomsg.h"

struct xl_nn_socket {
    int fd;
    size_t max_bytes;
    void *message = nullptr;
    size_t size = 0;
};

namespace {
constexpr int timeout = -1, over_limit = -2;

int result(int rc) {
    if (rc >= 0) return 0;
    int code = nn_errno();
    if (code == EAGAIN || code == ETIMEDOUT) return timeout;
    return code;
}

int set(int fd, int level, int key, int value) {
    return nn_setsockopt(fd, level, key, &value, sizeof(value)) < 0 ? nn_errno() : 0;
}

void release(int fd) {
    while (nn_close(fd) < 0 && nn_errno() == EINTR) {}
}
}

const char *xl_nn_error(int code) {
    return code == over_limit ? "nanomsg message exceeds socket size limit" : nn_strerror(code);
}

int xl_nn_open(int protocol, int ms, int max_bytes, xl_nn_socket **out) {
    *out = nullptr;
    if (ms < 0 || max_bytes < 1) return EINVAL;
    // The original xlang helpers used 0x60/0x61 for these two protocols.
    if (protocol == 0x60) protocol = NN_SURVEYOR;
    if (protocol == 0x61) protocol = NN_RESPONDENT;
    int fd = nn_socket(AF_SP, protocol);
    if (fd < 0) return nn_errno();
    int code = set(fd, NN_SOL_SOCKET, NN_SNDTIMEO, ms);
    if (!code) code = set(fd, NN_SOL_SOCKET, NN_RCVTIMEO, ms);
    if (!code) code = set(fd, NN_SOL_SOCKET, NN_RCVMAXSIZE, max_bytes);
    if (!code) {
        *out = new (std::nothrow) xl_nn_socket{fd, size_t(max_bytes)};
        if (*out) return 0;
        code = ENOMEM;
    }
    release(fd);
    return code;
}

void xl_nn_close(xl_nn_socket *s) {
    if (s) {
        xl_nn_clear(s);
        release(s->fd);
        delete s;
    }
}

int xl_nn_attach(xl_nn_socket *s, int bind, const char *address, size_t length, int *id) {
    *id = -1;
    if (!address || !length || length >= NN_SOCKADDR_MAX || std::strlen(address) != length) return EINVAL;
    *id = bind ? nn_bind(s->fd, address) : nn_connect(s->fd, address);
    return *id < 0 ? nn_errno() : 0;
}

int xl_nn_detach(xl_nn_socket *s, int id) {
    return nn_shutdown(s->fd, id) < 0 ? nn_errno() : 0;
}

int xl_nn_option(xl_nn_socket *s, int option, int value) {
    if (value < 0) return EINVAL;
    switch (option) {
        case 0: return set(s->fd, NN_SOL_SOCKET, NN_RECONNECT_IVL, value);
        case 1: return set(s->fd, NN_REQ, NN_REQ_RESEND_IVL, value);
        case 2: return set(s->fd, NN_SURVEYOR, NN_SURVEYOR_DEADLINE, value);
        default: return EINVAL;
    }
}

int xl_nn_filter(xl_nn_socket *s, int remove, const char *data, size_t length) {
    int key = remove ? NN_SUB_UNSUBSCRIBE : NN_SUB_SUBSCRIBE;
    return nn_setsockopt(s->fd, NN_SUB, key, data ? data : "", length) < 0 ? nn_errno() : 0;
}

int xl_nn_poll(xl_nn_socket *s, int write, int ms) {
    if (ms < 0) return EINVAL;
    const short events = write ? NN_POLLOUT : NN_POLLIN;
    nn_pollfd item = {s->fd, events, 0};
    if (nn_poll(&item, 1, ms) < 0) return nn_errno();
    return item.revents & events ? 0 : timeout;
}

int xl_nn_send(xl_nn_socket *s, const char *data, size_t length) {
    if (length > s->max_bytes) return over_limit;
    return result(nn_send(s->fd, data ? data : "", length, 0));
}

int xl_nn_receive(xl_nn_socket *s) {
    xl_nn_clear(s);
    void *data = nullptr;
    int n = nn_recv(s->fd, &data, NN_MSG, 0);
    if (n < 0) return result(n);
    s->message = data;
    s->size = size_t(n);
    // inproc does not go through the stream transport's NN_RCVMAXSIZE check.
    if (s->size > s->max_bytes) {
        xl_nn_clear(s);
        return over_limit;
    }
    return 0;
}

xbytesview xl_nn_message(xl_nn_socket *s) {
    return {static_cast<const unsigned char *>(s->message), s->size};
}

void xl_nn_clear(xl_nn_socket *s) {
    if (s->message) nn_freemsg(s->message);
    s->message = nullptr;
    s->size = 0;
}
