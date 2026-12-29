// Scripted loopback peers for lib/bindings/ntp/test/loopback.xl in a RAM-only Linux guest.
#include <arpa/inet.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "NTP peer failed at line %d\n", __LINE__); return 1; } } while (0)

static int listener(int family, unsigned port)
{
    int fd = socket(family, SOCK_DGRAM, 0);
    struct timeval timeout = {90, 0};
    if (fd < 0 || setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout) < 0)
        return -1;
    if (family == AF_INET) {
        struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(port),
                                .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
        if (bind(fd, (struct sockaddr *)&a, sizeof a) < 0)
            return -1;
    } else {
        struct sockaddr_in6 a = {.sin6_family = AF_INET6, .sin6_port = htons(port),
                                 .sin6_addr = IN6ADDR_LOOPBACK_INIT};
        if (bind(fd, (struct sockaddr *)&a, sizeof a) < 0)
            return -1;
    }
    return fd;
}

static void stamp(uint8_t *dest, uint64_t ticks)
{
    for (int i = 7; i >= 0; --i) {
        dest[i] = (uint8_t)ticks;
        ticks >>= 8;
    }
}

int main(void)
{
    int hosts[] = {listener(AF_INET, 18123), listener(AF_INET6, 18124), listener(AF_INET, 18125)};
    CHECK(hosts[0] >= 0 && hosts[1] >= 0 && hosts[2] >= 0);
    FILE *ready = fopen("peer-ready", "w");
    CHECK(ready && fclose(ready) == 0);
    uint64_t seen[11] = {0};
    const uint64_t second = UINT64_C(1) << 32;
    const int route[] = {0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 2};
    for (int step = 0; step < 11; ++step) {
        int fd = hosts[route[step]];
        struct sockaddr_storage remote;
        socklen_t len = sizeof remote;
        struct sockaddr *addr = (struct sockaddr *)&remote;
        uint8_t request[64], reply[52] = {0x24, 2, 6, 0xec};
        CHECK(recvfrom(fd, request, sizeof request, 0, addr, &len) == 48);
        CHECK(request[0] == (step == 1 ? 0x1b : 0x23));
        for (int i = 1; i < 40; ++i)
            CHECK(request[i] == 0);
        uint64_t t = 0;
        for (int i = 40; i < 48; ++i)
            t = (t << 8) | request[i];
        CHECK(t != 0);
        for (int i = 0; i < step; ++i)
            CHECK(t != seen[i]);
        seen[step] = t;
        memcpy(reply + 12, "LOCL", 4);
        stamp(reply + 16, t - second);
        stamp(reply + 24, t);
        stamp(reply + 32, t);
        stamp(reply + 40, t);
        switch (step) {
        case 0: // Discard packets from the wrong peer and malformed or stale replies.
        case 6: // The same noise without a valid final packet must time out.
            CHECK(sendto(hosts[2], reply, 48, 0, addr, len) == 48);
            CHECK(sendto(fd, reply, 47, 0, addr, len) == 47);
            CHECK(sendto(fd, reply, 52, 0, addr, len) == 52);
            stamp(reply + 24, t ^ 1);
            CHECK(sendto(fd, reply, 48, 0, addr, len) == 48);
            if (step == 6)
                continue;
            stamp(reply + 24, t);
            stamp(reply + 32, t + second / 2);
            stamp(reply + 40, t + second / 2);
            break;
        case 1:
            reply[0] = 0x9c;
            reply[1] = 1;
            stamp(reply + 32, t - second / 4);
            stamp(reply + 40, t - second / 4);
            break;
        case 2:
            reply[0] = 0xe4;
            reply[1] = 0;
            memcpy(reply + 12, "RATE", 4);
            break;
        case 3: reply[0] = 0xe4; break;
        case 4: reply[1] = 16; break;
        case 5: stamp(reply + 40, t - second / 4); break;
        case 7: reply[1] = 3; break;
        case 10:
            stamp(reply + 32, t + 120 * second);
            stamp(reply + 40, t + 120 * second);
            break;
        }
        CHECK(sendto(fd, reply, 48, 0, addr, len) == 48);
    }
    for (int i = 0; i < 3; ++i)
        close(hosts[i]);
    return 0;
}
