/* Shared xld session. One owner drives both streams and the child lifetime.
 * No IDE, DAP request IDs or compiler locks in this layer. */
#include "xld_platform.inc"
#include "xld_eval.inc"
typedef enum {
    XLD_IDLE, XLD_BUILDING, XLD_CONNECTING, XLD_CONFIG, XLD_RUNNING, XLD_STOPPED, XLD_EXIT
} XldPhase;
typedef struct XldSession XldSession;
typedef void (*XldNotify)(XldSession*,const char* event,const char* text,size_t bytes);
typedef struct {
    int id,line,verified,triggered,temporary,changed;
    int64_t hits;
    char* path;
    xvalue* options;
} XldBreak;
struct XldSession {
    XldPhase phase;
    XldChannel channel;
    char endpoint[256];
    char *dir,*exe,*cwd,*program;
    xprocess* child;
    XldBuffer input,output,streams[2];
    xvalue *config,*catalog,*stop,*projectArgs;
    xvalue** sites;
    size_t siteCount;
    XldBreak* points;
    size_t pointCount,pointCap;
    int nextPoint,exceptions,exitCode,entry,interactive,jit;
    unsigned epoch;
    xvalue* children[2048];
    int childCount,editing;
    uint64_t deadline,attachPid;
    XldNotify notify;
    void* user;
};
static void xldNotify(XldSession* s,const char* event,const char* text)
{
    s->notify(s,event,text,text?strlen(text):0);
}
static int xldSamePath(const char* a,const char* b)
{
#ifdef _WIN32
    while (*a && *b) {
        unsigned char x=*a++,y=*b++;
        if (x=='\\') x='/';
        if (y=='\\') y='/';
        if (x>='A' && x<='Z') x+=32;
        if (y>='A' && y<='Z') y+=32;
        if (x!=y) return 0;
    }
    return *a==*b;
#else
    return !strcmp(a,b);
#endif
}
#include "src/driver/xl6_launch.inc"
static char* xldAbsolute(XldSession* s,const char* path)
{
    return xlLaunchResolve(s->cwd,path);
}
static xvalue* xldSite(XldSession* s,int64_t id)
{
    return id>0 && (uint64_t)id<s->siteCount?s->sites[id]:NULL;
}
static const char* xldPath(xvalue* site) { return xdString(xdAt(site,1)); }
static int xldLine(xvalue* site) { return (int)xdNumber(xdAt(site,2)); }
static int xldColumn(xvalue* site) { return (int)xdNumber(xdAt(site,3)); }
static xvalue* xldFrames(XldSession* s) { return xdGet(s->stop,"frames"); }
static xvalue* xldFrame(XldSession* s,int i) { return i>=0?xdAt(xldFrames(s),(size_t)i):NULL; }
static int64_t xldThread(XldSession* s) { return xdInt(s->stop,"thread"); }
static int xldQueue(XldSession* s,const char* fmt,...)
{
    char cmd[2048];
    va_list args;
    va_start(args,fmt);
    int n=vsnprintf(cmd,sizeof(cmd),fmt,args);
    va_end(args);
    return n>0 && n<(int)sizeof(cmd) && xldAppend(&s->output,cmd,(size_t)n);
}
static int xldFlush(XldSession* s)
{
    if (!s->output.len) return 1;
    int n=xldTransmit(&s->channel,s->output.data,(int)s->output.len);
    if (n>0) xldConsume(&s->output,(size_t)n);
    return n>=0;
}
static void xldRemovePoints(XldSession* s,const char* path)
{
    size_t keep=0;
    for (size_t i=0;i<s->pointCount;++i) {
        XldBreak* b=s->points+i;
        if (!path || (!b->temporary && xldSamePath(b->path,path))) {
            xrtFree(b->path);
            xrtValueRelease(b->options);
        } else s->points[keep++]=*b;
    }
    s->pointCount=keep;
}
static void xldRemoveTemporary(XldSession* s)
{
    for (size_t i=0;i<s->pointCount;++i) {
        if (!s->points[i].temporary) continue;
        xrtFree(s->points[i].path);
        xrtValueRelease(s->points[i].options);
        --s->pointCount;
        memmove(s->points+i,s->points+i+1,(s->pointCount-i)*sizeof(*s->points));
        break;
    }
}
static XldBreak* xldAddPoint(XldSession* s,const char* path,int line,xvalue* options)
{
    if (s->pointCount>=4096 || line<1 || (!*path && !*xdText(options,"name"))) return NULL;
    if (s->pointCount==s->pointCap) {
        size_t cap=s->pointCap?s->pointCap*2:16;
        XldBreak* points=(XldBreak*)realloc(s->points,cap*sizeof(XldBreak));
        if (!points) return NULL;
        s->pointCap=cap; s->points=points;
    }
    XldBreak* point=s->points+s->pointCount;
    memset(point,0,sizeof(*point));
    point->path=!*path?xrtStrDup(""):xldSamePath(path,xdText(s->catalog,"sourceName"))?
        xrtStrDup(path):xldAbsolute(s,path);
    if (!point->path) return NULL;
    point->id=++s->nextPoint;
    point->line=line;
    point->options=options?xrtValueRetain(options):NULL;
    ++s->pointCount;
    return point;
}
static const char* xldSourceHash(XldSession* s,const char* file)
{
    xvalue* hashes=xdGet(s->catalog,"hashes");
    for (size_t i=0;hashes && i<xrtValueCount(hashes);++i) {
        xvalue* item=xdAt(hashes,i);
        if (xldSamePath(xdString(xdAt(item,0)),file)) return xdString(xdAt(item,1));
    }
    return NULL;
}
static int xldSourceChanged(XldSession* s,const char* file)
{
    const char* compiled=xldSourceHash(s,file);
    if (!compiled) return 0;
    size_t n=0;
    unsigned char digest[32];
    char hash[65];
    bytes raw=xrtFileReadAllLimit(file,8*1024*1024,&n);
    if (!raw) return 1;
    int ok=xrtSha256(raw,n,digest);
    xrtFree(raw);
    if (!ok) return 1;
    for (size_t i=0;i<32;++i) snprintf(hash+i*2,3,"%02x",digest[i]);
    return strcmp(hash,compiled)!=0;
}
static int xldMatches(XldBreak* b,xvalue* site)
{
    if (!site || b->changed) return 0;
    if (!*b->path) return xdNumber(xdAt(site,5)) && !strcmp(xdText(b->options,"name"),xdString(xdAt(site,4)));
    return b->line==xldLine(site) && xldSamePath(b->path,xldPath(site));
}
static int xldBind(XldSession* s)
{
    if (!s->catalog) return 1;
    if (!xldQueue(s,"begin\n")) return 0;
    for (size_t j=0;j<s->pointCount;++j) s->points[j].verified=0;
    for (size_t i=1;i<s->siteCount;++i) {
        if (!s->sites[i]) continue;
        int hit=0;
        for (size_t j=0;j<s->pointCount;++j) {
            if (xldMatches(s->points+j,s->sites[i])) {
                s->points[j].verified=1;
                hit=1;
            }
        }
        if (hit && !xldQueue(s,"break %zu\n",i)) return 0;
    }
    return xldQueue(s,"exceptions %d\nend\n",s->exceptions);
}
static int xldResume(XldSession* s,char mode)
{
    if (s->phase!=XLD_STOPPED && s->phase!=XLD_CONFIG) return 0;
    if (!xldQueue(s,"go %c\n",mode)) return 0;
    xrtValueRelease(s->stop);
    s->stop=NULL; s->phase=XLD_RUNNING;
    return 1;
}
static void xldKill(XldSession* s)
{
    if (s->child && xrtProcessState(s->child)==XPROCESS_RUNNING) {
        if (!xrtProcessKillTree(s->child)) xrtProcessKill(s->child);
        xrtProcessWaitFor(s->child,2000);
    }
}
static void xldEnd(XldSession* s,int code,const char* error)
{
    if (s->phase==XLD_EXIT) return;
    s->phase=XLD_EXIT; s->exitCode=code;
    if (error) xldNotify(s,"error",error);
    xldNotify(s,"exit",NULL);
}
static void xldDestroy(XldSession* s)
{
    xldKill(s);
    if (s->child) xrtProcessDestroy(s->child);
    xldChannelClose(&s->channel);
    if (s->exe && xrtFileExists(s->exe)) xrtFileDelete(s->exe);
    if (s->dir) xrtDirRemove(s->dir);
    xrtFree(s->dir); xrtFree(s->exe); xrtFree(s->cwd); xrtFree(s->program);
    xldRemovePoints(s,NULL); free(s->points); free(s->sites);
    xrtValueRelease(s->projectArgs);
    xrtValueRelease(s->config); xrtValueRelease(s->catalog); xrtValueRelease(s->stop);
    free(s->input.data); free(s->output.data);
    free(s->streams[0].data); free(s->streams[1].data);
    memset(s,0,sizeof(*s));
}

/* Only a cooperating program that was given a private 128-bit rendezvous
 * token by its owner can connect. Never open or manipulate another PID. */
static int xldAttach(XldSession* s,xvalue* config)
{
    const char* key=xdText(config,"token");
    int64_t pid=xdInt(config,"processId");
    if (s->phase!=XLD_IDLE || pid<=0 || pid>UINT32_MAX || strlen(key)!=32 ||
        strspn(key,"0123456789abcdef")!=32) return 0;
    s->attachPid=(uint64_t)pid;
    s->entry=xdBool(config,"stopOnEntry",1);
    s->config=xrtValueRetain(config);
#ifdef _WIN32
    snprintf(s->endpoint,sizeof(s->endpoint),"\\\\.\\pipe\\xld-%s",key);
#else
    char dir[80];
    snprintf(dir,sizeof(dir),"/tmp/xld-%s",key);
    if (mkdir(dir,0700)) return 0;
    s->dir=xrtStrDup(dir);
    if (!s->dir) { rmdir(dir); return 0; }
#endif
    if (!xldListen(&s->channel,s->dir,s->endpoint,sizeof(s->endpoint))) return 0;
    s->phase=XLD_CONNECTING;
    s->deadline=xldTime()+30000;
    return 1;
}
static int xldSpawn(XldSession* s,int build)
{
    xprocessconfig c;
    xprocessenv env[130];
    const char* argv[XL_LAUNCH_ARG_LIMIT+2*256+8]; /* project options, macro flags, target arguments */
    size_t n=0;
    xrtProcessConfigInit(&c);
    c.WorkDir=s->cwd; c.HideWindow=true; c.NewGroup=true;
    c.InheritEnv=true;
    c.Stdin.Mode=build ? XPROCESS_IO_NULL : s->interactive ? XPROCESS_IO_INHERIT : XPROCESS_IO_PIPE;
    c.Stdout.Mode=c.Stderr.Mode=XPROCESS_IO_PIPE;
    if (build || s->jit) {
        argv[n++]=build?"build":"run"; argv[n++]=s->program; argv[n++]="--debug";
        if (build) { argv[n++]="-o"; argv[n++]=s->exe; }
        for (size_t i=0;s->projectArgs && i<xrtValueCount(s->projectArgs);++i)
            argv[n++]=xdString(xdAt(s->projectArgs,i));
        xvalue* flags=xdGet(s->config,"buildArgs");
        if (flags && xrtValueCount(flags)>256) return 0;
        for (size_t i=0;flags && i<xrtValueCount(flags);++i) {
            const char* p=xdString(xdAt(flags,i));
            if (!(p[0]=='-' && (p[1]=='D' || p[1]=='U') && p[2])) return 0;
            argv[n++]=p;
        }
    }
    if (!build) {
        if (s->jit) argv[n++]="--";
        xvalue* args=xdGet(s->config,"args");
        if (args && xrtValueCount(args)>256) return 0;
        for (size_t i=0;args && i<xrtValueCount(args);++i) argv[n++]=xdString(xdAt(args,i));
    }
    c.Args=argv; c.ArgCount=n;
    xvalue* variables=xdGet(s->config,"env");
    if (variables && xrtValueCount(variables)>128) return 0;
    for (size_t i=0;variables && i<xrtValueCount(variables);++i) {
        xstrview key={0};
        xvalue* v=xrtValueObjectAt(variables,i,&key);
        if (!key.Size || memchr(key.Data,0,key.Size) || memchr(key.Data,'=',key.Size)) return 0;
        env[c.EnvCount++]=(xprocessenv){key.Data,xdString(v)};
    }
    env[c.EnvCount++]=(xprocessenv){"XLD_PIPE",build?NULL:s->endpoint};
    c.Env=env;
    char* tool=(build||s->jit)?xrtPathExecutable():NULL;
    c.Program=(build||s->jit)?tool:s->exe;
    char* buildDir=build && s->projectArgs?xrtPathParent(s->program):NULL;
    if (buildDir) c.WorkDir=buildDir;
    s->child=c.Program?xrtProcessSpawn(&c):NULL;
    xrtFree(buildDir);
    xrtFree(tool);
    if (!s->child) return 0;
    s->phase=build?XLD_BUILDING:XLD_CONNECTING;
    s->deadline=xldTime()+(build?120000:30000);
    return 1;
}
static int xldLaunch(XldSession* s,xvalue* config)
{
    const char* program=xdText(config,"program");
    const char* cwd=xdText(config,"cwd");
    if (s->phase!=XLD_IDLE || !*program) return 0;
    s->config=xrtValueRetain(config);
    s->entry=xdBool(config,"stopOnEntry",0);
    if (*cwd) s->cwd=xrtPathAbs(cwd);
    s->program=xldAbsolute(s,program);
    if (!s->program || !xrtFileExists(s->program)) return 0;
    if (!*cwd) s->cwd=xrtPathParent(s->program);
    if (!s->cwd) return 0;
    s->dir=xrtDirTemp(NULL,"xld-",NULL);
    if (!s->dir || !xldListen(&s->channel,s->dir,s->endpoint,sizeof(s->endpoint))) return 0;
    s->jit=xdBool(config,"jit",0);
    XlLaunch launch={.program=s->program,.prefix=".xld-",.config=config,.jit=s->jit};
    int valid=!xlcShellIsProjectPath(s->program) || xlLaunchProject(&launch);
    s->projectArgs=launch.args;
    s->exe=launch.exe;
    xrtValueRelease(launch.selected);
    if (!valid) {
        xldNotify(s,"error","Check the project configuration, search paths, link libraries and output directory.");
        return 0;
    }
    if (!s->jit && !s->exe) s->exe=xrtPathJoin(s->dir,"target.exe");
    return (s->jit || s->exe) && xldSpawn(s,!s->jit);
}

#include "xld_break.inc"

static int xldLoadSites(XldSession* s,xvalue* packet)
{
    xvalue* rows=xdGet(packet,"sites");
    if (!rows || xdInt(packet,"version")!=1 || (s->attachPid && (uint64_t)xdInt(packet,"pid")!=s->attachPid)) return 0;
    size_t size=1;
    for (size_t i=0;i<xrtValueCount(rows);++i) {
        int64_t id=xdNumber(xdAt(xdAt(rows,i),0));
        if (id<=0 || id>2000000) return 0;
        if ((size_t)id>=size) size=(size_t)id+1;
    }
    s->sites=(xvalue**)calloc(size,sizeof(xvalue*));
    if (!s->sites) return 0;
    s->siteCount=size;
    s->catalog=xrtValueRetain(packet);
    for (size_t i=0;i<xrtValueCount(rows);++i) {
        xvalue* row=xdAt(rows,i);
        s->sites[xdNumber(xdAt(row,0))]=row;
    }
    return 1;
}
static void xldIndexChildren(XldSession* s,xvalue* list)
{
    for (size_t i=0;list && i<xrtValueCount(list);++i) {
        xvalue* node=xdAt(list,i);
        xvalue* children=xdGet(node,"children");
        if (!children || !xrtValueCount(children) || s->childCount==2048) continue;
        s->children[s->childCount++]=node;
        xldIndexChildren(s,children);
    }
}
static void xldIndexStop(XldSession* s)
{
    s->childCount=0;
    for (int i=0;xldFrame(s,i);++i) xldIndexChildren(s,xdGet(xldFrame(s,i),"values"));
}
static const char* xldSetVariable(XldSession* s,int frame,int scope,const char* name,const char* expression)
{
    xvalue* f=xldFrame(s,frame);
    xvalue* v=xldLookup(xdGet(f,"values"),name,scope);
    if (s->editing || !v || xdBool(v,"readOnly",0) || xdBool(v,"uninitialized",0)) return "Variable is unavailable.";
    int kind=(int)xdInt(v,"kind");
    if (kind<1 || kind>5 || (kind==5 && xdInt(v,"scope")!=0))
        return "Only initialized numbers, booleans and owned local strings can be edited.";
    char display[4097],hex[921];
    const char* type=NULL;
    const char* error=xldEvaluate(f,expression,display,sizeof(display),&type,NULL,NULL);
    if (error) return error;
    const char* payload=display;
    if (kind==5) {
        if (strcmp(type,"string") || strlen(display)>460) return "Expected a string up to 460 bytes.";
        size_t i=0;
        for (;display[i];++i) snprintf(hex+2*i,3,"%02x",(unsigned char)display[i]);
        hex[2*i]=0;
        payload=hex;
    } else if (!strcmp(type,"string") || !strcmp(type,"null") || !strcmp(display,"<object>"))
        return "Expected a scalar of the declared type.";
    if (!xldQueue(s,"set %d %lld %s\n",frame,(long long)xdInt(v,"id"),payload)) return "Cannot send edit.";
    s->editing=1;
    return NULL;
}
static int xldPacket(XldSession* s,xvalue* packet)
{
    const char* kind=xdText(packet,"event");
    if (s->phase==XLD_CONNECTING && !strcmp(kind,"ready")) {
        if (!xldLoadSites(s,packet)) return 0;
        s->phase=XLD_CONFIG;
        if (!xldBind(s)) return 0;
        xldNotify(s,"ready",NULL);
    } else if (s->phase==XLD_STOPPED && s->editing && !strcmp(kind,"stop")) {
        s->editing=0;
        const char* reason=xdText(packet,"reason");
        if (!strcmp(reason,"edited")) {
            xrtValueObjectSet(s->stop,xdView("frames"),xdGet(packet,"frames"));
            xldIndexStop(s);
        }
        xldNotify(s,"edit",reason);
    } else if (s->phase==XLD_RUNNING && !strcmp(kind,"stop")) {
        s->stop=xrtValueRetain(packet);
        s->phase=XLD_STOPPED;
        if (!strcmp(xdText(packet,"reason"),"breakpoint") && !xldShouldStop(s)) return xldResume(s,'r');
        ++s->epoch;
        xldIndexStop(s);
        xldNotify(s,"stop",xdText(packet,"reason"));
    } else return 0;
    return 1;
}
static int xldDrain(XldSession* s,int stream,int final)
{
    char buf[16384];
    intptr_t h=xrtProcessStreamNative(s->child,(xprocessstream)stream);
    XldBuffer* b=s->streams+(stream-1);
    if (h==-1) return 0;
    int more=0;
    for (int i=0;i<16;++i) {
        int n=xldReadAvailable(h,buf,sizeof(buf));
        if (n>0 && !xldAppend(b,buf,(size_t)n)) return -1;
        if (b->len) {
            /* Do not split UTF-8 if a scalar straddles two native reads. */
            size_t count=b->len;
            if (n>0 || !final) {
                size_t first=count-1;
                while (first>0 && ((unsigned char)b->data[first]&192)==128 && count-first<4) --first;
                unsigned ch=(unsigned char)b->data[first];
                size_t need=ch>=240?4:ch>=224?3:ch>=192?2:1;
                if (count-first<need) count=first;
            }
            if (count) {
                s->notify(s,stream==XPROCESS_STDOUT?"stdout":"stderr",b->data,count);
                xldConsume(b,count);
            }
        }
        if (n<=0) break;
        more=1;
    }
    return more;
}
static int xldService(XldSession* s)
{
    char data[16384];
    if (!xldAccept(&s->channel,s->attachPid?s->attachPid:xrtProcessId(s->child))) return 0;
    if (!xldFlush(s)) return -1;
    int work=0;
    for (int i=0;i<32;++i) {
        int n=xldReceive(&s->channel,data,sizeof(data));
        if (n<0) return -1;
        if (!n) break;
        work=1;
        if (!xldAppend(&s->input,data,(size_t)n)) return -1;
        char* end;
        while ((end=(char*)memchr(s->input.data,'\n',s->input.len))!=NULL) {
            size_t bytes=(size_t)(end-s->input.data);
            xvalue* msg=xrtJsonParse((xstrview){s->input.data,bytes});
            xldConsume(&s->input,bytes+1);
            int ok=msg && xldPacket(s,msg);
            xrtValueRelease(msg);
            if (!ok) return -1;
        }
    }
    return work;
}
static int xldTick(XldSession* s)
{
    if (s->phase==XLD_EXIT) return 0;
    if (s->attachPid) {
        int r=xldService(s);
        if (r<0) xldEnd(s,0,NULL);
        else if (s->phase==XLD_CONNECTING && xldTime()>s->deadline) xldEnd(s,1,"Attach timed out.");
        return r!=0;
    }
    if (!s->child) return 0;
    int exited=xrtProcessState(s->child)==XPROCESS_EXITED;
    int work=xldDrain(s,XPROCESS_STDOUT,exited)|xldDrain(s,XPROCESS_STDERR,exited);
    if (s->phase!=XLD_BUILDING) {
        int r=xldService(s);
        if (r<0 && !exited) {
            /* The OS can close the pipe a few ms before reaping the process. */
            xrtProcessWaitFor(s->child,40);
            if (xrtProcessState(s->child)!=XPROCESS_EXITED)
                xldEnd(s,1,"Debugger control channel closed unexpectedly.");
            return 1;
        }
        work|=r>0;
    }
    if (exited && !work) {
        xprocessstatus status={0};
        xrtProcessStatus(s->child,&status);
        int code=status.Kind==XPROCESS_EXIT_CODE?status.Code:128+status.Signal;
        xrtProcessDestroy(s->child); s->child=NULL;
        if (s->phase==XLD_BUILDING) {
            if (code) xldEnd(s,code,"Debug build failed.");
            else if (!xldSpawn(s,0)) xldEnd(s,1,"Unable to start debug target.");
        } else if (s->phase==XLD_CONNECTING) xldEnd(s,1,"Target exited before the debugger handshake.");
        else xldEnd(s,code,NULL);
        return 1;
    }
    if ((s->phase==XLD_BUILDING || s->phase==XLD_CONNECTING) && xldTime()>s->deadline)
        xldEnd(s,1,"Debug build or handshake timed out.");
    return work;
}
