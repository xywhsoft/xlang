/* The server is private to a launch. A nonblocking channel keeps the
 * control loop responsive while a target is in a native call. */
#include <errno.h>
#include <stdarg.h>
#include "xld_wire.h"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
typedef struct { HANDLE server; int accepted; } XldChannel;
static uint64_t xldTime(void) { return GetTickCount64(); }
static intptr_t xldStdin(void) { return (intptr_t)GetStdHandle(STD_INPUT_HANDLE); }
static int xldReadAvailable(intptr_t h,char* buf,int n)
{
    DWORD bytes=0;
    if (GetFileType((HANDLE)h)==FILE_TYPE_PIPE) {
        if (!PeekNamedPipe((HANDLE)h,NULL,0,NULL,&bytes,NULL)) return -1;
        if (!bytes) return 0;
        if (bytes<(DWORD)n) n=(int)bytes;
    }
    return ReadFile((HANDLE)h,buf,n,&bytes,NULL) && bytes?(int)bytes:-1;
}
static int xldListen(XldChannel* c,const char* dir,char* name,size_t size)
{
    unsigned nonce[4];
    (void)dir;
    if (!*name && !xrtSecureRandom(nonce,sizeof(nonce))) return 0;
    if (!*name) snprintf(name,size,"\\\\.\\pipe\\xld-%08x%08x%08x%08x",nonce[0],nonce[1],nonce[2],nonce[3]);
    c->server=CreateNamedPipeA(name,PIPE_ACCESS_DUPLEX|FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_BYTE|PIPE_NOWAIT|PIPE_REJECT_REMOTE_CLIENTS,1,65536,65536,0,NULL);
    if (c->server==INVALID_HANDLE_VALUE) { c->server=NULL; return 0; }
    return 1;
}
static int xldAccept(XldChannel* c,uint64_t pid)
{
    if (c->accepted) return 1;
    if (!c->server) return 0;
    if (!ConnectNamedPipe(c->server,NULL) && GetLastError()!=ERROR_PIPE_CONNECTED) return 0;
    ULONG peer=0;
    if (pid && (!GetNamedPipeClientProcessId(c->server,&peer) || peer!=pid)) {
        DisconnectNamedPipe(c->server);
        return 0;
    }
    c->accepted=1;
    return 1;
}
static int xldReceive(XldChannel* c,char* data,int n)
{
    return xldReadAvailable((intptr_t)c->server,data,n);
}
static int xldTransmit(XldChannel* c,const char* data,int n)
{
    DWORD sent=0;
    return WriteFile(c->server,data,n,&sent,NULL)?(int)sent:-1;
}
static void xldChannelClose(XldChannel* c)
{
    if (c->server) CloseHandle(c->server);
    memset(c,0,sizeof(*c));
}
#else
#include <time.h>
#include <poll.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <signal.h>
typedef struct { int server,peer; char path[108]; } XldChannel;
static uint64_t xldTime(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return (uint64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
}
static intptr_t xldStdin(void) { return STDIN_FILENO; }
static int xldReadAvailable(intptr_t h,char* buf,int n)
{
    struct pollfd p={(int)h,POLLIN,0};
    if (poll(&p,1,0)<=0) return 0;
    int r=(int)read((int)h,buf,(size_t)n);
    if (r<0 && (errno==EAGAIN || errno==EINTR)) return 0;
    return r>0?r:-1;
}
static int xldListen(XldChannel* c,const char* dir,char* name,size_t size)
{
    struct sockaddr_un addr;
    memset(&addr,0,sizeof(addr));
    addr.sun_family=AF_UNIX;
    if (strlen(dir)+9>sizeof(addr.sun_path)) return 0;
    snprintf(name,size,"%s/control",dir);
    strcpy(addr.sun_path,name);
    int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_NONBLOCK|SOCK_CLOEXEC,0);
    if (fd<0) return 0;
    if (chmod(dir,0700) || bind(fd,(struct sockaddr*)&addr,sizeof(addr))) { close(fd); return 0; }
    if (listen(fd,1)) { unlink(name); close(fd); return 0; }
    strcpy(c->path,name); c->server=fd+1;
    return 1;
}
static int xldAccept(XldChannel* c,uint64_t pid)
{
    (void)pid;
    if (c->peer) return 1;
    if (!c->server) return 0;
    int fd=accept(c->server-1,NULL,NULL);
    if (fd<0) return 0;
#if defined(__linux__) && defined(SO_PEERCRED)
    struct ucred cred;
    socklen_t size=sizeof(cred);
    if (getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&cred,&size)<0 ||
        cred.uid!=getuid() || (pid && pid!=(uint64_t)cred.pid)) { close(fd); return 0; }
#endif
    fcntl(fd,F_SETFD,FD_CLOEXEC);
    c->peer=fd+1;
    return 1;
}
static int xldReceive(XldChannel* c,char* buf,int n) { return xldReadAvailable(c->peer-1,buf,n); }
static int xldTransmit(XldChannel* c,const char* data,int n)
{
    int r=(int)send(c->peer-1,data,(size_t)n,MSG_DONTWAIT|MSG_NOSIGNAL);
    return r<0 && (errno==EAGAIN || errno==EINTR)?0:r;
}
static void xldChannelClose(XldChannel* c)
{
    if (c->peer) close(c->peer-1);
    if (c->server) close(c->server-1);
    if (c->path[0]) unlink(c->path);
    memset(c,0,sizeof(*c));
}
#endif

/* Do not let a target that never consumes stdin block the DAP loop. A
 * short write is reported as a byte count, never retried behind the client. */
static int xldWriteInput(intptr_t h,const char* data,size_t size)
{
    if (h==-1 || size>4096) return -1;
#ifdef _WIN32
    DWORD mode=PIPE_NOWAIT,written=0;
    if (!SetNamedPipeHandleState((HANDLE)h,&mode,NULL,NULL)) return -1;
    if (!WriteFile((HANDLE)h,data,(DWORD)size,&written,NULL)) return -1;
    return (int)written;
#else
    int flags=fcntl((int)h,F_GETFL,0);
    if (flags<0 || fcntl((int)h,F_SETFL,flags|O_NONBLOCK)<0) return -1;
    return (int)write((int)h,data,size);
#endif
}
