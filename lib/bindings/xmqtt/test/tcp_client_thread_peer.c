#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include "tcp_client_thread_peer.h"
#include <xrt_decl.h>

enum { WorkerCount = 4 };

#ifdef _WIN32
#include <windows.h>

static HANDLE workers[WorkerCount];

bool xmqttTestObserveWorker(int slot)
{
    if (workers[slot]) return false;
    workers[slot] = OpenThread(SYNCHRONIZE, FALSE, GetCurrentThreadId());
    return workers[slot] != NULL;
}

bool xmqttTestWaitForWorkers(int count)
{
    if (count <= 0 || count > WorkerCount || WaitForMultipleObjects(count, workers, TRUE, 5000) != WAIT_OBJECT_0)
        return false;
    for (int slot = 0; slot < count; ++slot) {
        if (!CloseHandle(workers[slot])) return false;
        workers[slot] = NULL;
    }
    return true;
}
#else
#include <errno.h>
#include <sys/syscall.h>
#include <unistd.h>

static long workers[WorkerCount];

bool xmqttTestObserveWorker(int slot)
{
    if (workers[slot]) return false;
    workers[slot] = syscall(SYS_gettid);
    return workers[slot] > 0;
}

bool xmqttTestWaitForWorkers(int count)
{
    if (count <= 0 || count > WorkerCount) return false;
    double deadline = xrtTimer() + 5.0;
    for (int slot = 0; slot < count; ++slot) {
        if (workers[slot] <= 0) return false;
        while (syscall(SYS_tgkill, getpid(), workers[slot], 0) == 0) {
            if (xrtTimer() >= deadline) return false;
            xrtSleep(1);
        }
        if (errno != ESRCH) return false;
        workers[slot] = 0;
    }
    return true;
}
#endif
