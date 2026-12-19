#include <errno.h>
#include <stdlib.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

/* Resolve fixed executable names through absolute PATH entries only. */
static char* xl_tool_path(const char* tool)
{
    const char* start=getenv("PATH");
    if (!start) start="/usr/local/bin:/usr/bin:/bin";
    for (;;) {
        const char* end=strchr(start,':');
        size_t n=end?(size_t)(end-start):strlen(start);
        if (start[0]=='/' && n && n<4096) {
            char file[4160];
            memcpy(file,start,n);
            file[n]='/';
            strcpy(file+n+1,tool);
            struct stat info;
            if (!stat(file,&info) && S_ISREG(info.st_mode) && !access(file,X_OK)) return xrtStrDup(file);
        }
        if (!end) break;
        start=end+1;
    }
    return NULL;
}

static char* xl_desktop_tool(const char* key)
{
    const char* wayland=getenv("WAYLAND_DISPLAY");
    const char* x11=getenv("DISPLAY");
    int wl=wayland && *wayland, x=x11 && *x11;
    if (!wl && !x) return NULL;
    if (!strcmp(key,"pickFile")) {
        char* zenity=xl_tool_path("zenity");
        return zenity?zenity:xl_tool_path("kdialog");
    }
    int write=!strcmp(key,"setClipboardText");
    if (!write && strcmp(key,"clipboardText")) return NULL;
    if (wl) {
        char* executable=xl_tool_path(write?"wl-copy":"wl-paste");
        if (executable) return executable;
    }
    return x?xl_tool_path("xclip"):NULL;
}

static int xl_platform_has(const char* key)
{
    char* path=xl_desktop_tool(key);
    if (!path) return 0;
    xrtFree(path);
    return 1;
}

/* No shell and no user text in argv. The writing side uses MSG_NOSIGNAL so
 * an early exit cannot change the application's signal policy. */
static int xl_tool_run(const char* key, const char* input, char** output)
{
    char* file=xl_desktop_tool(key);
    if (!file) return 0;
    const char* name=strrchr(file,'/')+1;
    char* args[9]={file,NULL};
    int picker=!strcmp(key,"pickFile");
    if (picker) args[1]=!strcmp(name,"zenity")?"--file-selection":"--getopenfilename";
    else if (!strcmp(name,"xclip")) {
        args[1]="-selection";args[2]="clipboard";args[3]="-target";
        args[4]="UTF8_STRING";args[5]=input?"-in":"-out";
    } else if (!input) {
        args[1]="--no-newline";args[2]="--type";args[3]="text";
    } else {
        args[1]="--type";args[2]="text/plain;charset=utf-8";
    }

    int pair[2], ok=0;
    if (socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,pair)) { xrtFree(file);return 0; }
    pid_t pid=0;
    posix_spawn_file_actions_t actions;
    if (!posix_spawn_file_actions_init(&actions)) {
        int dest=input?STDIN_FILENO:STDOUT_FILENO;
        ok=!posix_spawn_file_actions_addclose(&actions,pair[0]) &&
           !posix_spawn_file_actions_adddup2(&actions,pair[1],dest) &&
           !posix_spawn(&pid,file,&actions,NULL,args,environ);
        posix_spawn_file_actions_destroy(&actions);
    }
    xrtFree(file);
    close(pair[1]);
    if (!ok) { close(pair[0]);return 0; }
    char* data=NULL;
    size_t count=0, capacity=0;
    if (input) {
        size_t size=strlen(input);
        while (count<size) {
            ssize_t n=send(pair[0],input+count,size-count,MSG_NOSIGNAL);
            if (n<0 && errno==EINTR) continue;
            if (n<=0) {ok=0;break;}
            count+=(size_t)n;
        }
    } else {
        for (;;) {
            char block[4096];
            ssize_t n=read(pair[0],block,sizeof(block));
            if (n<0 && errno==EINTR) continue;
            if (!n) break;
            if (n<0 || memchr(block,0,(size_t)n) || count+(size_t)n>16u*1024*1024) {ok=0;break;}
            if (count+(size_t)n+1>capacity) {
                capacity=capacity?capacity*2:8192;
                char* next=xrtRealloc(data,capacity);
                if (!next) {ok=0;break;}
                data=next;
            }
            memcpy(data+count,block,(size_t)n);
            count+=(size_t)n;
        }
    }
    close(pair[0]);
    int status=0;
    pid_t waited;
    do { waited=waitpid(pid,&status,0); } while (waited<0 && errno==EINTR);
    if (waited!=pid || !WIFEXITED(status)) ok=0;
    else if (picker && WEXITSTATUS(status)==1) count=0;
    else if (WEXITSTATUS(status)!=0) ok=0;
    if (output && ok) {
        if (picker && count && data[count-1]=='\n') --count;
        if (data) data[count]=0;
        *output=data?data:xrtStrDup("");
    } else xrtFree(data);
    return ok;
}

static char* xl_platform_read(const char* key)
{
    char* value=NULL;
    xl_tool_run(key,NULL,&value);
    return value;
}
static int xl_platform_write(const char* text)
{ return xl_tool_run("setClipboardText",text,NULL); }
