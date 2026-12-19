#ifndef XL6_SHARED_THREADS_H
#define XL6_SHARED_THREADS_H

/* Only included by the private XRT implementation of a Windows shared
 * artifact. XRT signals XTHREAD_FINISHED inside the worker, before it
 * returns to Windows. Keep the native termination signal for final unload,
 * without changing xrtThreadWait, its timeout or the public XRT snapshot. */
#if defined(_WIN32) && defined(XL6_BUILD_SHARED)

#include <__xl_runtime/xrt.h>

#if defined(XRT_FEATURE_THREAD)
#if defined(__TINYC__)
#if defined(XRT_FEATURE_NET)
#include <winapi/winsock2.h>
#include <winapi/ws2tcpip.h>
#endif
#include <winapi/windows.h>
#else
#if defined(XRT_FEATURE_NET)
#include <winsock2.h>
#include <ws2tcpip.h>
#endif
#include <windows.h>
#endif

typedef struct XL6_SharedWorker {
    struct XL6_SharedWorker* next;
    HANDLE signal;
} XL6_SharedWorker;

static XL6_SharedWorker* xl6SharedWorkers;
static volatile LONG xl6SharedWorkerLock;
static unsigned xl6SharedWorkerStarting;
static bool xl6SharedWorkerClosing;
static bool xl6SharedWorkerUntracked;

static void xl6SharedWorkersLock(void)
{
    while (InterlockedExchange(&xl6SharedWorkerLock, 1)) SwitchToThread();
}

static void xl6SharedWorkersUnlock(void)
{
    InterlockedExchange(&xl6SharedWorkerLock, 0);
}

/* Reap at creation as well as retirement. The list tracks concurrent
 * workers, rather than every thread ever started by a long-lived DLL. */
static void xl6SharedWorkersReap(void)
{
    XL6_SharedWorker** link = &xl6SharedWorkers;
    while (*link) {
        XL6_SharedWorker* worker = *link;
        if (WaitForSingleObject(worker->signal, 0) == WAIT_OBJECT_0) {
            *link = worker->next;
            CloseHandle(worker->signal);
            HeapFree(GetProcessHeap(), 0, worker);
        } else {
            link = &worker->next;
        }
    }
}

static HANDLE WINAPI xl6SharedWorkerCreate(LPSECURITY_ATTRIBUTES security, SIZE_T stack,
    LPTHREAD_START_ROUTINE start, LPVOID data, DWORD flags, LPDWORD id)
{
    xl6SharedWorkersLock();
    if (xl6SharedWorkerClosing) {
        xl6SharedWorkersUnlock();
        SetLastError(ERROR_OPERATION_ABORTED);
        return NULL;
    }
    ++xl6SharedWorkerStarting;
    xl6SharedWorkersReap();
    xl6SharedWorkersUnlock();

    XL6_SharedWorker* worker = HeapAlloc(GetProcessHeap(), 0, sizeof(*worker));
    HANDLE thread = worker ? CreateThread(security, stack, start, data, flags, id) : NULL;
    DWORD error = worker ? GetLastError() : ERROR_NOT_ENOUGH_MEMORY;
    HANDLE process = GetCurrentProcess();
    BOOL tracked = thread && DuplicateHandle(process, thread, process, &worker->signal,
                                              SYNCHRONIZE, FALSE, 0);
    xl6SharedWorkersLock();
    if (tracked) {
        worker->next = xl6SharedWorkers;
        xl6SharedWorkers = worker;
    } else if (thread) {
        /* The worker already exists. Its caller still owns the original
         * handle, but this module can no longer certify a safe unload. */
        xl6SharedWorkerUntracked = true;
    }
    --xl6SharedWorkerStarting;
    xl6SharedWorkersUnlock();
    if (!tracked && worker) HeapFree(GetProcessHeap(), 0, worker);
    if (!thread) SetLastError(error);
    return thread;
}

/* Called serially by the host, after module cleanup and before FLS
 * retirement. Wait on kernel signals outside the registry lock. A busy
 * result is retryable and never licenses FreeLibrary. */
bool xl6SharedWorkersRetireV1(void)
{
    DWORD start = GetTickCount();
    for (;;) {
        xl6SharedWorkersLock();
        xl6SharedWorkerClosing = true;
        xl6SharedWorkersReap();
        bool busy = xl6SharedWorkerUntracked || xl6SharedWorkerStarting;
        HANDLE next = xl6SharedWorkers ? xl6SharedWorkers->signal : NULL;
        xl6SharedWorkersUnlock();
        if (busy) return false;
        if (!next) return true;
        DWORD elapsed = GetTickCount() - start;
        if (elapsed >= 1000 || WaitForSingleObject(next, 1000 - elapsed) != WAIT_OBJECT_0)
            return false;
    }
}

#define CreateThread xl6SharedWorkerCreate
#else
bool xl6SharedWorkersRetireV1(void) { return true; }
#endif
#endif
#endif
