#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include "transaction_socket_peer.h"
#include <string.h>

#if defined(_WIN32)
#include <winsock2.h>
#include <windows.h>
typedef SOCKET TestSocket;
#define PEER_INVALID INVALID_SOCKET
#else
#include <arpa/inet.h>
#include <errno.h>
#include <sys/syscall.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int TestSocket;
#define PEER_INVALID (-1)
#endif

static bool socketError(const char* detail)
{
    xrtSetErrorInfo(XERR_STATE, "xmqtt.test.peer", 1, detail);
    return false;
}

static void closeSocket(TestSocket peer)
{
#if defined(_WIN32)
    if (peer != PEER_INVALID) closesocket(peer);
    WSACleanup();
#else
    if (peer != PEER_INVALID) close(peer);
#endif
}

uint64 xmqttTransactionPeerOpen(uint16 port)
{
#if defined(_WIN32)
    WSADATA version;
    if (WSAStartup(MAKEWORD(2, 2), &version) != 0) return 0;
#endif
    TestSocket peer = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (peer == PEER_INVALID) {
        closeSocket(peer);
        return 0;
    }
#if defined(_WIN32)
    const DWORD timeout = 10000;
#else
    const struct timeval timeout = {10, 0};
#endif
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (setsockopt(peer, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof(timeout)) != 0 ||
        setsockopt(peer, SOL_SOCKET, SO_SNDTIMEO, (const char*)&timeout, sizeof(timeout)) != 0 ||
        connect(peer, (const struct sockaddr*)&address, sizeof(address)) != 0) {
        closeSocket(peer);
        return 0;
    }
    return (uint64)peer + 1;
}

bool xmqttTransactionPeerSend(uint64 raw, xbytesview data)
{
    if (!raw || data.Size > 256) return socketError("invalid peer send");
    TestSocket peer = (TestSocket)(raw - 1);
    while (data.Size) {
#if defined(_WIN32)
        int n = send(peer, (const char*)data.Data, (int)data.Size, 0);
#else
        int n = send(peer, data.Data, data.Size, MSG_NOSIGNAL);
#endif
        if (n <= 0) return socketError("transaction peer write failed");
        data.Data += n;
        data.Size -= (size_t)n;
    }
    return true;
}

xvalue* xmqttTransactionPeerRecv(uint64 raw, size_t count)
{
    uint8 buffer[256];
    if (!raw || count > sizeof(buffer)) {
        socketError("invalid peer read");
        return NULL;
    }
    TestSocket peer = (TestSocket)(raw - 1);
    for (size_t read = 0; read < count;) {
        int n = recv(peer, (char*)buffer + read, (int)(count - read), 0);
        if (n <= 0) {
            socketError("broker closed before the expected frame or receive timed out");
            return NULL;
        }
        read += (size_t)n;
    }
    return xrtValueBytes((xbytesview){buffer, count});
}

void xmqttTransactionPeerClose(uint64 raw)
{
    if (raw) closeSocket((TestSocket)(raw - 1));
}

enum { ObservedWorkers = 4 };

#if defined(_WIN32)
static HANDLE workers[ObservedWorkers];

bool xmqttTransactionObserveWorker(int slot)
{
    if (slot < 0 || slot >= ObservedWorkers || workers[slot]) return false;
    workers[slot] = OpenThread(SYNCHRONIZE, FALSE, GetCurrentThreadId());
    return workers[slot] != NULL;
}

bool xmqttTransactionJoinWorkers(void)
{
    bool closed = true;
    ULONGLONG deadline = GetTickCount64() + 5000;
    for (int slot = 0; slot < ObservedWorkers; ++slot) {
        HANDLE worker = workers[slot];
        if (!worker) {
            closed = false;
            continue;
        }
        ULONGLONG now = GetTickCount64();
        DWORD remaining = now < deadline ? (DWORD)(deadline - now) : 0;
        /* Several fixture connections may report the same Worker. */
        if (WaitForSingleObject(worker, remaining) != WAIT_OBJECT_0) closed = false;
        if (!CloseHandle(worker)) closed = false;
        workers[slot] = NULL;
    }
    return closed;
}
#else
static long workers[ObservedWorkers];

bool xmqttTransactionObserveWorker(int slot)
{
    if (slot < 0 || slot >= ObservedWorkers || workers[slot]) return false;
    workers[slot] = syscall(SYS_gettid);
    return workers[slot] > 0;
}

bool xmqttTransactionJoinWorkers(void)
{
    double deadline = xrtTimer() + 5.0;
    for (int slot = 0; slot < ObservedWorkers; ++slot) {
        long worker = workers[slot];
        if (worker <= 0) return false;
        while (syscall(SYS_tgkill, getpid(), worker, 0) == 0) {
            if (xrtTimer() >= deadline) return false;
            xrtSleep(1);
        }
        if (errno != ESRCH) return false;
        workers[slot] = 0;
    }
    return true;
}
#endif
