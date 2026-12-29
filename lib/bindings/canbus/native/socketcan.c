/* A socket is bound to exactly one existing network interface. Nothing here
 * brings the device up or changes its bitrate or network configuration. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "xl_canbus.h"
#include <stdlib.h>
#include <string.h>

#if defined(__linux__) && defined(__has_include)
#if __has_include(<linux/can.h>) && __has_include(<linux/can/raw.h>)
#include <linux/can.h>
#include <linux/can/raw.h>
#endif
#endif

#if defined(CANFD_MTU)
#include <errno.h>
#include <net/if.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

struct xlcan_bus {
    int socket;
    int fd_mode;
    struct canfd_frame last;
};

int xlcan_available(void) { return 1; }

int xlcan_filter(void *handle, int id, int extended, int mask) {
    struct xlcan_bus *bus = handle;
    if (!bus) return -EBADF;
    /* Reject remote requests even when accepting data on every identifier.
     * Always match EFF explicitly for a user-supplied ID (including ID 0). */
    struct can_filter rule = {0, CAN_RTR_FLAG};
    if (id >= 0) {
        unsigned int maximum = extended ? CAN_EFF_MASK : CAN_SFF_MASK;
        if ((unsigned)id > maximum || (unsigned)mask > maximum) return -EINVAL;
        rule.can_id = ((unsigned)id & (unsigned)mask) | (extended ? CAN_EFF_FLAG : 0);
        rule.can_mask |= CAN_EFF_FLAG | (unsigned)mask;
    }
    return setsockopt(bus->socket, SOL_CAN_RAW, CAN_RAW_FILTER, &rule, sizeof(rule)) < 0 ? -errno : 0;
}

void xlcan_close(void *handle) {
    struct xlcan_bus *bus = handle;
    if (bus) {
        close(bus->socket);
        free(bus);
    }
}

int xlcan_open(const char *name, int fd_mode, void **out) {
    *out = NULL;
    if (!name || !*name || strlen(name) >= IFNAMSIZ) return -EINVAL;
    unsigned index = if_nametoindex(name);
    if (!index) return errno ? -errno : -ENODEV;
    int s = socket(PF_CAN, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK, CAN_RAW);
    if (s < 0) return -errno;
    struct xlcan_bus *bus = calloc(1, sizeof(*bus));
    if (!bus) {
        close(s);
        return -ENOMEM;
    }
    bus->socket = s;
    bus->fd_mode = fd_mode;
    int status = xlcan_filter(bus, -1, 0, 0);
    int enable = 1;
    if (!status && setsockopt(s, SOL_SOCKET, SO_TIMESTAMPNS, &enable, sizeof(enable)) < 0)
        status = -errno;
    if (!status && fd_mode) {
        struct ifreq request = {0};
        strcpy(request.ifr_name, name);
        if (ioctl(s, SIOCGIFMTU, &request) < 0) status = -errno;
        else if (request.ifr_mtu < (int)CANFD_MTU) status = -EOPNOTSUPP;
        else if (setsockopt(s, SOL_CAN_RAW, CAN_RAW_FD_FRAMES, &enable, sizeof(enable)) < 0)
            status = -errno;
    }
    struct sockaddr_can address = {0};
    address.can_family = AF_CAN;
    address.can_ifindex = (int)index;
    if (!status && bind(s, (const struct sockaddr *)&address, sizeof(address)) < 0) status = -errno;
    if (status) xlcan_close(bus);
    else *out = bus;
    return status;
}

static int64_t xlcan_millis(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0) return -errno;
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

/* Recompute the remaining budget after signals or a spurious wakeup. */
static int xlcan_wait(int s, short events, int64_t deadline) {
    for (;;) {
        int64_t now = xlcan_millis();
        if (now < 0) return (int)now;
        if (now >= deadline) return 0;
        struct pollfd p = {s, events, 0};
        int rc = poll(&p, 1, (int)(deadline - now));
        if (rc < 0 && errno == EINTR) continue;
        if (rc <= 0) return rc < 0 ? -errno : 0;
        if (p.revents & events) return 1;
        int error = 0;
        socklen_t size = sizeof(error);
        if (getsockopt(s, SOL_SOCKET, SO_ERROR, &error, &size) < 0) return -errno;
        return error ? -error : -EIO;
    }
}

int xlcan_send(void *handle, int timeout, int id, int extended, int fd, int flags,
               const char *data, size_t length) {
    struct xlcan_bus *bus = handle;
    if (!bus) return -EBADF;
    if (timeout < 0 || (unsigned)id > (extended ? CAN_EFF_MASK : CAN_SFF_MASK) ||
        (fd && !bus->fd_mode) || length > (fd ? CANFD_MAX_DLEN : CAN_MAX_DLEN) ||
        (length && !data) || (flags & ~(fd ? CANFD_BRS | CANFD_ESI : 0))) return -EINVAL;
    struct canfd_frame frame = {0};
    frame.can_id = (unsigned)id | (extended ? CAN_EFF_FLAG : 0);
    frame.flags = flags;
    frame.len = length;
    if (length) memcpy(frame.data, data, length);
    size_t mtu = fd ? CANFD_MTU : CAN_MTU;
    int64_t start = xlcan_millis();
    if (start < 0) return (int)start;
    for (;;) {
        ssize_t n = send(bus->socket, &frame, mtu, 0);
        if (n >= 0) return (size_t)n == mtu ? 1 : -EIO;
        if (errno != EINTR && errno != EAGAIN) return -errno;
        int ready = xlcan_wait(bus->socket, POLLOUT, start + timeout);
        if (ready <= 0) return ready;
    }
}

int xlcan_receive(void *handle, int timeout, int *id, int *extended, int *fd, int *flags, int64_t *timestamp) {
    struct xlcan_bus *bus = handle;
    *id = *extended = *fd = *flags = 0;
    *timestamp = 0;
    if (!bus) return -EBADF;
    if (timeout < 0) return -EINVAL;
    int64_t start = xlcan_millis();
    if (start < 0) return (int)start;
    struct canfd_frame frame = {0};
    struct iovec data = {&frame, sizeof(frame)};
    union { struct cmsghdr align; unsigned char bytes[CMSG_SPACE(sizeof(struct timespec))]; } control;
    for (;;) {
        struct msghdr message = {0};
        message.msg_iov = &data;
        message.msg_iovlen = 1;
        message.msg_control = control.bytes;
        message.msg_controllen = sizeof(control.bytes);
        ssize_t n = recvmsg(bus->socket, &message, 0);
        if (n < 0) {
            if (errno != EINTR && errno != EAGAIN) return -errno;
            int ready = xlcan_wait(bus->socket, POLLIN, start + timeout);
            if (ready <= 0) return ready;
            continue;
        }
        if (message.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) return -EMSGSIZE;
        if (n != CAN_MTU && n != CANFD_MTU) return -EPROTO;
        *fd = n == CANFD_MTU;
        if (frame.len > (*fd ? CANFD_MAX_DLEN : CAN_MAX_DLEN) ||
            (frame.can_id & (CAN_ERR_FLAG | CAN_RTR_FLAG))) return -EPROTO;
        *extended = (frame.can_id & CAN_EFF_FLAG) != 0;
        *id = frame.can_id & (*extended ? CAN_EFF_MASK : CAN_SFF_MASK);
        *flags = *fd ? frame.flags & (CANFD_BRS | CANFD_ESI) : 0;
        for (struct cmsghdr *c = CMSG_FIRSTHDR(&message); c; c = CMSG_NXTHDR(&message, c)) {
            if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_TIMESTAMPNS &&
                c->cmsg_len >= CMSG_LEN(sizeof(struct timespec))) {
                struct timespec when;
                memcpy(&when, CMSG_DATA(c), sizeof(when));
                *timestamp = (int64_t)when.tv_sec * 1000000 + when.tv_nsec / 1000;
                bus->last = frame;
                return 1;
            }
        }
        return -ENOMSG;
    }
}

xbytesview xlcan_payload(void *handle) {
    struct xlcan_bus *bus = handle;
    xbytesview result = {bus->last.data, bus->last.len};
    return result;
}

#else

int xlcan_available(void) { return 0; }
int xlcan_open(const char *name, int fd_mode, void **out) {
    *out = NULL;
    return -1;
}
void xlcan_close(void *handle) {}
int xlcan_filter(void *handle, int id, int extended, int mask) { return -1; }
int xlcan_send(void *handle, int timeout, int id, int extended, int fd, int flags,
               const char *data, size_t length) { return -1; }
int xlcan_receive(void *handle, int timeout, int *id, int *extended, int *fd, int *flags, int64_t *timestamp) {
    *id = *extended = *fd = *flags = 0;
    *timestamp = 0;
    return -1;
}
xbytesview xlcan_payload(void *handle) {
    xbytesview empty = {(const unsigned char *)"", 0};
    return empty;
}

#endif
