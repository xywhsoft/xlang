#ifndef XL6_PROFILE_PLATFORM_H
#define XL6_PROFILE_PLATFORM_H
/* No dependency on debug transport, native stack unwinding or public xrt ABI.
 * Keep the host's error slots intact across instrumented C calls. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
typedef unsigned long long xpr_u64;
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#if defined(__TINYC__) || !defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0600
extern BOOL WINAPI QueryThreadCycleTime(HANDLE,PULONG64);
#endif
typedef CRITICAL_SECTION xpr_mutex;
typedef HANDLE xpr_cpu;
static DWORD xpr_key;
static HANDLE xpr_worker;
static LARGE_INTEGER xpr_frequency;
static void xpr_mutex_init(xpr_mutex* m) { InitializeCriticalSection(m); }
static void xpr_lock(xpr_mutex* m) { EnterCriticalSection(m); }
static void xpr_unlock(xpr_mutex* m) { LeaveCriticalSection(m); }
static void xpr_mutex_end(xpr_mutex* m) { DeleteCriticalSection(m); }
static int xpr_init_key(void)
{
    xpr_key=TlsAlloc();
    return xpr_key!=TLS_OUT_OF_INDEXES && QueryPerformanceFrequency(&xpr_frequency);
}
static void xpr_drop_key(void) { TlsFree(xpr_key); }
static void* xpr_get(void) { return TlsGetValue(xpr_key); }
static int xpr_set(void* p) { return TlsSetValue(xpr_key,p); }
static xpr_u64 xpr_clock(void)
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    xpr_u64 v=t.QuadPart,f=xpr_frequency.QuadPart;
    return v/f*1000000000ULL+(v%f)*1000000000ULL/f;
}
/* High-resolution timer where available, without changing the machine's
 * global timer period. Only the collector thread owns this handle. */
static HANDLE xpr_timer;
static void xpr_timer_init(void)
{
    typedef HANDLE (WINAPI *CreateTimer)(void*,LPCWSTR,DWORD,DWORD);
    CreateTimer create=(CreateTimer)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"CreateWaitableTimerExW");
    if (create) xpr_timer=create(NULL,NULL,2,0x1f0003);
    if (!xpr_timer) xpr_timer=CreateWaitableTimerW(NULL,FALSE,NULL);
}
static void xpr_timer_end(void) {if (xpr_timer) CloseHandle(xpr_timer);}
static void xpr_sleep(unsigned ms)
{
    LARGE_INTEGER due;
    due.QuadPart=-10000LL*ms;
    if (xpr_timer && SetWaitableTimer(xpr_timer,&due,0,NULL,NULL,FALSE)) WaitForSingleObject(xpr_timer,INFINITE);
    else Sleep(ms);
}
static xpr_u64 xpr_thread_id(void) { return GetCurrentThreadId(); }
static int xpr_cpu_open(xpr_cpu* cpu)
{
    return DuplicateHandle(GetCurrentProcess(),GetCurrentThread(),GetCurrentProcess(),
                           cpu,0,FALSE,DUPLICATE_SAME_ACCESS);
}
static void xpr_cpu_close(xpr_cpu cpu) { if (cpu) CloseHandle(cpu); }
static int xpr_cpu_read(xpr_cpu cpu,xpr_u64* value)
{
    return QueryThreadCycleTime(cpu,value);
}
static FILE* xpr_file(const char* path,int write)
{
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,NULL,0);
    wchar_t* wide=n?(wchar_t*)malloc(n*sizeof(wchar_t)):NULL;
    FILE* fp=NULL;
    if (wide && MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,wide,n))
        fp=_wfopen(wide,write?L"wb":L"rb");
    free(wide);
    return fp;
}
#define XPR_PROC DWORD WINAPI
#define XPR_SAVE int xpr_errno=errno; DWORD xpr_lasterr=GetLastError()
#define XPR_RESTORE do { errno=xpr_errno; SetLastError(xpr_lasterr); } while (0)
#define XPR_PLATFORM "win_x64"
#define XPR_WEIGHT "cycles"
#else
#include <unistd.h>
#include <time.h>
#include <pthread.h>
#include <sys/syscall.h>
typedef pthread_mutex_t xpr_mutex;
typedef clockid_t xpr_cpu;
static pthread_key_t xpr_key;
static pthread_t xpr_worker;
static void xpr_mutex_init(xpr_mutex* m) { pthread_mutex_init(m,NULL); }
static void xpr_lock(xpr_mutex* m) { pthread_mutex_lock(m); }
static void xpr_unlock(xpr_mutex* m) { pthread_mutex_unlock(m); }
static void xpr_mutex_end(xpr_mutex* m) { pthread_mutex_destroy(m); }
static int xpr_init_key(void) { return pthread_key_create(&xpr_key,NULL)==0; }
static void xpr_drop_key(void) { pthread_key_delete(xpr_key); }
static void* xpr_get(void) { return pthread_getspecific(xpr_key); }
static int xpr_set(void* p) { return pthread_setspecific(xpr_key,p)==0; }
static xpr_u64 xpr_clock(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return (xpr_u64)ts.tv_sec*1000000000ULL+ts.tv_nsec;
}
static void xpr_timer_init(void) {}
static void xpr_timer_end(void) {}
static void xpr_sleep(unsigned ms) { usleep(ms*1000); }
static xpr_u64 xpr_thread_id(void)
{
#ifdef SYS_gettid
    return (xpr_u64)syscall(SYS_gettid);
#else
    return (xpr_u64)pthread_self();
#endif
}
static int xpr_cpu_open(xpr_cpu* cpu) { return pthread_getcpuclockid(pthread_self(),cpu)==0; }
static void xpr_cpu_close(xpr_cpu cpu) { (void)cpu; }
static int xpr_cpu_read(xpr_cpu cpu,xpr_u64* value)
{
    struct timespec ts;
    if (clock_gettime(cpu,&ts)) return 0;
    *value=(xpr_u64)ts.tv_sec*1000000000ULL+ts.tv_nsec;
    return 1;
}
static FILE* xpr_file(const char* path,int write) { return fopen(path,write?"wb":"rb"); }
#define XPR_PROC void*
#define XPR_SAVE int xpr_errno=errno
#define XPR_RESTORE do { errno=xpr_errno; } while (0)
#define XPR_PLATFORM "linux"
#define XPR_WEIGHT "cpu-ns"
#endif
#endif
