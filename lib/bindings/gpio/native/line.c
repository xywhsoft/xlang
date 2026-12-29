/* Linux GPIO character device v2. A line request owns one file descriptor.
 * The chip descriptor can be closed as soon as the request succeeds. */
#include "xl_gpio.h"
#ifdef __linux__
#include <errno.h>
#include <fcntl.h>
#include <linux/gpio.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

#ifdef GPIO_V2_GET_LINE_IOCTL

int64_t xlgpio_supported(void) { return 1; }

static int open_chip(int64_t chip) {
    char path[48];
    if (chip < 0 || chip > 2147483647) return -EINVAL;
    snprintf(path, sizeof(path), "/dev/gpiochip%d", (int)chip);
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    return fd < 0 ? -errno : fd;
}

int64_t xlgpio_count(int64_t chip) {
    struct gpiochip_info info = {0};
    int fd = open_chip(chip);
    if (fd < 0) return fd;
    int64_t result = ioctl(fd, GPIO_GET_CHIPINFO_IOCTL, &info) < 0 ? -errno : (int64_t)info.lines;
    close(fd);
    return result;
}

/* Bit i addresses offsets[i], never chip line i. Use one v2 request for the
 * entire group, including its output levels, and one ioctl per value change. */
int64_t xlgpio_request_many(int64_t chip, const int *offsets, int count,
                            int64_t output, uint64_t initial, int64_t bias, int64_t inverted, int64_t edges) {
    struct gpio_v2_line_request req = {0};
    if (!offsets || count < 1 || count > GPIO_V2_LINES_MAX || bias < 0 || bias > 3 ||
        edges < 0 || edges > 3 || (output && (bias || edges))) return -EINVAL;
    for (int i = 0; i < count; ++i) {
        if (offsets[i] < 0) return -EINVAL;
        req.offsets[i] = offsets[i];
    }
    req.num_lines = count;
    strcpy(req.consumer, "xlang-gpio");
    if (inverted) req.config.flags |= GPIO_V2_LINE_FLAG_ACTIVE_LOW;
    if (!output) {
        req.config.flags |= GPIO_V2_LINE_FLAG_INPUT;
        if (bias == 1) req.config.flags |= GPIO_V2_LINE_FLAG_BIAS_PULL_UP;
        if (bias == 2) req.config.flags |= GPIO_V2_LINE_FLAG_BIAS_PULL_DOWN;
        if (bias == 3) req.config.flags |= GPIO_V2_LINE_FLAG_BIAS_DISABLED;
        if (edges & 1) req.config.flags |= GPIO_V2_LINE_FLAG_EDGE_RISING;
        if (edges & 2) req.config.flags |= GPIO_V2_LINE_FLAG_EDGE_FALLING;
    } else {
        req.config.flags |= GPIO_V2_LINE_FLAG_OUTPUT;
        req.config.num_attrs = 1;
        req.config.attrs[0].mask = UINT64_MAX >> (64 - count);
        req.config.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES;
        req.config.attrs[0].attr.values = initial;
    }
    int fd = open_chip(chip);
    if (fd < 0) return fd;
    int result = ioctl(fd, GPIO_V2_GET_LINE_IOCTL, &req) < 0 ? -errno : req.fd;
    close(fd);
    return result;
}

int64_t xlgpio_request(int64_t chip, int64_t offset, int64_t initial,
                       int64_t bias, int64_t inverted, int64_t edges) {
    if (offset < 0 || offset > 2147483647 || initial < -1 || initial > 1) return -EINVAL;
    int line = (int)offset;
    return xlgpio_request_many(chip, &line, 1, initial >= 0, initial == 1, bias, inverted, edges);
}

int xlgpio_group_read(int64_t fd, uint64_t mask, uint64_t *bits) {
    struct gpio_v2_line_values values = {0};
    values.mask = mask;
    *bits = 0;
    if (ioctl((int)fd, GPIO_V2_LINE_GET_VALUES_IOCTL, &values) < 0) return -errno;
    *bits = values.bits & mask;
    return 0;
}

int64_t xlgpio_group_write(int64_t fd, uint64_t mask, uint64_t bits) {
    struct gpio_v2_line_values values = {0};
    values.mask = mask;
    values.bits = bits & mask;
    return ioctl((int)fd, GPIO_V2_LINE_SET_VALUES_IOCTL, &values) < 0 ? -errno : 0;
}

int64_t xlgpio_read(int64_t fd) {
    uint64_t bits;
    int status = xlgpio_group_read(fd, 1, &bits);
    return status < 0 ? status : (int64_t)bits;
}

int64_t xlgpio_write(int64_t fd, int64_t value) {
    return xlgpio_group_write(fd, 1, value);
}

int xlgpio_read_event(int64_t fd, int64_t timeout, uint64_t *timestamp,
                          int64_t *offset, int64_t *sequence, int64_t *line_sequence) {
    *timestamp = 0;
    *offset = *sequence = *line_sequence = 0;
    struct pollfd p = {(int)fd, POLLIN, 0};
    struct gpio_v2_line_event event;
    int count = poll(&p, 1, (int)timeout);
    if (count < 0) return -errno;
    if (!count) return 0;
    if (!(p.revents & POLLIN)) return -EIO;
    ssize_t n = read((int)fd, &event, sizeof(event));
    if (n < 0) return -errno;
    if (n != sizeof(event)) return -EIO;
    if (event.id != GPIO_V2_LINE_EVENT_RISING_EDGE && event.id != GPIO_V2_LINE_EVENT_FALLING_EDGE)
        return -EIO;
    *timestamp = event.timestamp_ns;
    *offset = event.offset;
    *sequence = event.seqno;
    *line_sequence = event.line_seqno;
    return event.id;
}

void xlgpio_close(int64_t fd) { close((int)fd); }

#else

/* Unavailable targets must never fall back to the simulator silently. */
int64_t xlgpio_supported(void) { return 0; }
int64_t xlgpio_request_many(int64_t chip, const int *offsets, int count,
                            int64_t output, uint64_t initial, int64_t bias, int64_t inverted, int64_t edges) {
    return -1;
}
int xlgpio_group_read(int64_t fd, uint64_t mask, uint64_t *bits) {
    *bits = 0;
    return -1;
}
int64_t xlgpio_group_write(int64_t fd, uint64_t mask, uint64_t bits) { return -1; }
int64_t xlgpio_count(int64_t chip) { return -1; }
int64_t xlgpio_request(int64_t chip, int64_t offset, int64_t initial,
                         int64_t bias, int64_t inverted, int64_t edges) { return -1; }
int64_t xlgpio_read(int64_t fd) { return -1; }
int64_t xlgpio_write(int64_t fd, int64_t value) { return -1; }
int xlgpio_read_event(int64_t fd, int64_t timeout, uint64_t *timestamp,
                          int64_t *offset, int64_t *sequence, int64_t *line_sequence) {
    *timestamp = 0;
    *offset = *sequence = *line_sequence = 0;
    return -1;
}
void xlgpio_close(int64_t fd) {}

#endif

int64_t xlgpio_event(int64_t fd, int64_t timeout) {
    uint64_t timestamp;
    int64_t offset, sequence, line_sequence;
    return xlgpio_read_event(fd, timeout, &timestamp, &offset, &sequence, &line_sequence);
}
