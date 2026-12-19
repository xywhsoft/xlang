#ifndef XL6_DEBUG_TRANSPORT_H
#define XL6_DEBUG_TRANSPORT_H
/* Private local byte stream for instrumented programs. Business stdin,
 * stdout and stderr remain untouched. Only the adapter speaks DAP. */
#include <stdarg.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
static HANDLE xld_pipe;
static int xld_connect(const char* endpoint)
{
    if (strncmp(endpoint,"\\\\.\\pipe\\xld-",13)) return 0;
    xld_pipe=CreateFileA(endpoint,GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_EXISTING,
                         SECURITY_SQOS_PRESENT|SECURITY_IDENTIFICATION,NULL);
    return xld_pipe && xld_pipe!=INVALID_HANDLE_VALUE;
}
static void xld_close(void) { CloseHandle(xld_pipe); xld_pipe=NULL; }
static int xld_pending(void)
{
    DWORD count=0;
    if (!PeekNamedPipe(xld_pipe,NULL,0,NULL,&count,NULL)) return -1;
    return count>0;
}
static int xld_read(char* dst,int n)
{
    DWORD got=0;
    return ReadFile(xld_pipe,dst,n,&got,NULL) ? (int)got : -1;
}
static int xld_write(const char* src,int n)
{
    DWORD put=0;
    return WriteFile(xld_pipe,src,n,&put,NULL) ? (int)put : -1;
}
static unsigned long long xld_tid(void) { return GetCurrentThreadId(); }
static unsigned long xld_pid(void) { return GetCurrentProcessId(); }
static volatile LONG xld_gate;
static void xld_lock(void)
{
    while (InterlockedCompareExchange(&xld_gate,1,0)!=0) Sleep(1);
}
static void xld_unlock(void) { InterlockedExchange(&xld_gate,0); }
static void xld_kill(void) { ExitProcess(130); }
static unsigned xld_tick(void) { return (unsigned)GetTickCount(); }
static void xld_wait(void) { Sleep(25); }
#else
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <errno.h>
#include <pthread.h>
#include <time.h>
#include <sys/stat.h>
#ifdef __linux__
#include <sys/syscall.h>
#endif
static int xld_pipe=-1;
static int xld_connect(const char* endpoint)
{
    struct sockaddr_un addr;
    memset(&addr,0,sizeof(addr));
    if (endpoint[0]!='/' || strlen(endpoint)>=sizeof(addr.sun_path)) return 0;
    addr.sun_family=AF_UNIX;
    strcpy(addr.sun_path,endpoint);
    xld_pipe=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);
    if (xld_pipe<0) return 0;
    if (connect(xld_pipe,(struct sockaddr*)&addr,sizeof(addr))==0) return 1;
    close(xld_pipe); xld_pipe=-1;
    return 0;
}
static void xld_close(void) { close(xld_pipe); xld_pipe=-1; }
static int xld_pending(void)
{
    char byte;
    int n=recv(xld_pipe,&byte,1,MSG_PEEK|MSG_DONTWAIT);
    if (n<0 && (errno==EAGAIN || errno==EINTR)) return 0;
    return n>0 ? 1 : -1;
}
static int xld_read(char* dst,int n)
{
    int got;
    do { got=recv(xld_pipe,dst,n,0); } while (got<0 && errno==EINTR);
    return got;
}
static int xld_write(const char* src,int n)
{
    int put;
    do { put=send(xld_pipe,src,n,MSG_NOSIGNAL); } while (put<0 && errno==EINTR);
    return put;
}
static unsigned long long xld_tid(void)
{
#ifdef SYS_gettid
    return (unsigned long long)syscall(SYS_gettid);
#else
    return (unsigned long long)pthread_self();
#endif
}
static unsigned long xld_pid(void) { return (unsigned long)getpid(); }
static pthread_mutex_t xld_gate=PTHREAD_MUTEX_INITIALIZER;
static void xld_lock(void) { pthread_mutex_lock(&xld_gate); }
static void xld_unlock(void) { pthread_mutex_unlock(&xld_gate); }
static void xld_kill(void) { _exit(130); }
static unsigned xld_tick(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return (unsigned)ts.tv_sec*1000u+(unsigned)ts.tv_nsec/1000000u;
}
static void xld_wait(void) { usleep(25000); }
#endif

static char xld_output[4096],xld_input[4096];
static int xld_used,xld_pos,xld_len,xld_connected;
static void xld_disconnect(void)
{
    if (xld_connected) xld_close();
    xld_connected=0;
    xld_used=xld_pos=xld_len=0;
}
static void xld_flush(void)
{
    int at=0;
    while (at<xld_used && xld_connected) {
        int n=xld_write(xld_output+at,xld_used-at);
        if (n<=0) { xld_disconnect(); return; }
        at+=n;
    }
    xld_used=0;
}
static void xld_append(const char* s,size_t n)
{
    while (n && xld_connected) {
        size_t m=sizeof(xld_output)-xld_used;
        if (m>n) m=n;
        memcpy(xld_output+xld_used,s,m);
        xld_used+=(int)m; n-=m; s+=m;
        if (xld_used==sizeof(xld_output)) xld_flush();
    }
}
static void xld_put(const char* s) { xld_append(s,strlen(s)); }
static void xld_number(long long n)
{
    char digits[32];
    snprintf(digits,sizeof(digits),"%lld",n);
    xld_put(digits);
}
static void xld_string(const char* text,size_t n)
{
    size_t i=0,start=0;
    xld_put("\"");
    while (i<n) {
        unsigned char c=(unsigned char)text[i];
        if (c=='"' || c=='\\' || c<32) {
            xld_append(text+start,i-start);
            if (c=='"') xld_put("\\\"");
            else if (c=='\\') xld_put("\\\\");
            else {
                char esc[8]; snprintf(esc,sizeof(esc),"\\u%04x",(unsigned)c); xld_put(esc);
            }
            start=i+1;
        }
        ++i;
    }
    if (i>start) xld_append(text+start,i-start);
    xld_put("\"");
}
static void xld_quote(const char* s) { xld_string(s?s:"",s?strlen(s):0); }
static void xld_end(void) { xld_put("}\n"); xld_flush(); }

/* A controller must complete a command before the program executes again.
 * A lost adapter always releases the parked program. */
static int xld_command(char* dst,size_t cap,int block)
{
    size_t i=0;
    while (xld_connected) {
        if (xld_pos==xld_len) {
            if (!block && !i) {
                int state=xld_pending();
                if (state<0) xld_disconnect();
                if (state<=0) return 0;
            }
            xld_pos=0; xld_len=xld_read(xld_input,sizeof(xld_input));
            if (xld_len<=0) { xld_disconnect(); return 0; }
        }
        char c=xld_input[xld_pos++];
        if (c=='\n') { dst[i]=0; return 1; }
        if (!c || i+1>=cap) { xld_disconnect(); return 0; }
        if (c!='\r') dst[i++]=c;
    }
    return 0;
}
#endif
