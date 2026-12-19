/* Driver for compiler-owned, opt-in profiling. A separate child runs the
 * chosen build/run command so directory changes never affect the driver. */
#include "xlp_report.inc"

static int xlpHelp(void)
{
    puts("xl profile <program.xl|project.xlp> [options] [-- args...]\n"
         "  --method timing|trace|sample   --jit   --out new.xlprof\n"
         "  --configuration id   --cwd dir   --output-dir dir   --preset group.xlprofile.json\n"
         "  --include glob   --exclude glob   --scope selected|subtree   --follow-tasks   --preview\n"
         "  selectors: symbol:Name, file:src/**, module:Name, native:Name, site:path:line:name\n"
         "  --duration 5s   --delay 100ms   --manual   --interval 5ms   --max-events 250000\n"
         "  --frame symbol:tick --range name=symbol:work (trace)\n"
         "  -D... -U... --inc-path dir --lib-path dir --link name\n"
         "xl profile start|stop recording.xlprof\n"
         "xl profile report file.xlprof [--sort self|total|calls|max] [--top N] [--thread N]\n"
         "  [--format text|json|csv|speedscope|perfetto|html] [--out new.file]\n"
         "xl profile diff before.xlprof after.xlprof [--per frame|call] [--fail-percent N] [--format text|json|csv|html]");
    return 0;
}

static int xlpPositive(const char* value,int duration)
{
    char* end=NULL;
    long n=strtol(value,&end,10);
    if (!*value || end==value || n<0 || n>100000000) return -1;
    if (duration && !strcmp(end,"s")) return n<=86400?(int)n*1000:-1;
    if (!*end || (duration && !strcmp(end,"ms"))) return (int)n;
    return -1;
}

static xvalue* xlpPreset(const char* path)
{
    size_t size=0;
    char* text=xrtFileReadTextLimit(path,XENCODING_UTF8,XUTF_STRICT,1024*1024,&size);
    if (!text) return NULL;
    size_t bom=size>=3 && !memcmp(text,"\xef\xbb\xbf",3)?3:0;
    xvalue* o=xrtJsonParse((xstrview){text+bom,size-bom});
    xrtFree(text);
    if (!o || xrtValueType(o)!=XVALUE_OBJECT) {xrtValueRelease(o);return NULL;}
    return o;
}

static char* xlpControlName(const char* path)
{
    size_t len=strlen(path);
    char* p=(char*)xrtMalloc(len+9);
    if (p) {memcpy(p,path,len);memcpy(p+len,".control",9);}
    return p;
}
static int xlpControl(const char* path,int stop)
{
    xfile f=xrtOpen(path,XFILE_READ);
    char header[32]={0};
    size_t n=0;
    int valid=f && xrtReadFull(f,header,sizeof(header),&n) && !memcmp(header,"{\"format\":\"xlprof\",",19);
    if (f) xrtClose(f);
    if (!valid) {fprintf(stderr,"Not an active xlprof file.\n");return 2;}
    char* control=xlpControlName(path);
    f=control?xrtOpen(control,XFILE_READ|XFILE_WRITE):NULL;
    char token[8]={0};
    int ok=f && xrtReadFull(f,token,8,&n) && n==8 && !memcmp(token+1,"XLPROF1",7) &&
        xrtSeek(f,0,XSEEK_START,NULL) && xrtWriteFull(f,stop?"X":"R",1,NULL);
    if (f && !xrtClose(f)) ok=0;
    if (!ok) fprintf(stderr,"No active xl profile session for this file.\n");
    xrtFree(control);
    return ok?0:2;
}

static int xlpExec(const char* tool,const char* dir,const char** args,size_t n,xvalue* env)
{
    xprocessconfig c;
    xrtProcessConfigInit(&c);
    c.Program=tool; c.WorkDir=dir; c.Args=args; c.ArgCount=n; c.InheritEnv=true;
    c.Stdin.Mode=c.Stdout.Mode=c.Stderr.Mode=XPROCESS_IO_INHERIT;
    xprocessenv vars[128];
    if (env) {
        if (xrtValueType(env)!=XVALUE_OBJECT || xrtValueCount(env)>128) return 2;
        for (size_t i=0;i<xrtValueCount(env);++i) {
            xstrview name={0};
            xvalue* val=xrtValueObjectAt(env,i,&name);
            if (!name.Size || memchr(name.Data,0,name.Size) || memchr(name.Data,'=',name.Size)) return 2;
            vars[c.EnvCount++]=(xprocessenv){name.Data,xdString(val)};
        }
        c.Env=vars;
    }
    xprocess* process=xrtProcessSpawn(&c);
    if (!process) {fprintf(stderr,"xl profile: cannot launch %s in %s\n",tool,dir);return 2;}
    xprocessstatus status={0};
    xrtProcessWait(process);
    int ok=xrtProcessStatus(process,&status);
    xrtProcessDestroy(process);
    return !ok?2:status.Kind==XPROCESS_EXIT_CODE?status.Code:128+status.Signal;
}

static int xlpRecord(int argc,char** argv)
{
    XlLaunch target={.prefix=".xlprof-"};
    int rc=2,manualArgs=0,preview=0;
    char *source=NULL,*base=NULL,*directory=NULL,*cwd=NULL,*tool=NULL,*report=NULL;
    char *control=NULL,*settings=NULL,*json=NULL,*temp=NULL;
    xvalue* config=NULL;
    const char* out=NULL;
    const char* work=NULL;
    const char* preset=NULL;
    const char* flags[256];
    const char* args[256];
    size_t nf=0,na=0;
    int reserved=0,ownedControl=0;
    if (argc<3 || !(xlcShellIsProjectPath(argv[2]) || xlcShellIsXlangSourcePath(argv[2]))) goto bad;
    for (int i=3;i<argc && strcmp(argv[i],"--");++i)
        if (!strcmp(argv[i],"--preset") && i+1<argc) preset=argv[++i];
    config=preset?xlpPreset(preset):xrtValueObject();
    if (!config) {fprintf(stderr,"xl profile: invalid preset\n");goto done;}
    for (int i=3;i<argc;++i) {
        const char* a=argv[i];
        if (!strcmp(a,"--")) {
            manualArgs=1;
            while (++i<argc) { if (na==256) goto bad;args[na++]=argv[i]; }
            break;
        }
        if (!strcmp(a,"--jit")) { target.jit=1;continue; }
        if (!strcmp(a,"--preview")) {preview=1;continue;}
        if (!strcmp(a,"--follow-tasks")) {xdNum(config,"followTasks",1);continue;}
        if (!strcmp(a,"--manual")) {xdStr(config,"start","manual");continue;}
        if (!strcmp(a,"--gc-sections") || !strncmp(a,"-D",2) || !strncmp(a,"-U",2)) {
            if (nf==256) goto bad;
            flags[nf++]=a; continue;
        }
        if (++i>=argc || !*argv[i] || !strcmp(argv[i],"--")) goto bad;
        const char* value=argv[i];
        if (!strcmp(a,"--out")) out=value;
        else if (!strcmp(a,"--preset")) continue;
        else if (!strcmp(a,"--cwd")) work=value;
        else if (!strcmp(a,"--method") || !strcmp(a,"--scope") || !strcmp(a,"--frame")) xdStr(config,a+2,value);
        else if (!strcmp(a,"--configuration")) xdStr(config,"configurationId",value);
        else if (!strcmp(a,"--output-dir")) {
            directory=xrtPathAbs(value);
            if (!directory) goto bad;
            xdStr(config,"outputDirectory",directory);xrtFree(directory);directory=NULL;
        } else if (!strcmp(a,"--inc-path") || !strcmp(a,"--lib-path") || !strcmp(a,"--link")) {
            if (nf>254 || *value=='-') goto bad;
            flags[nf++]=a;flags[nf++]=value;
        } else if (!strcmp(a,"--include") || !strcmp(a,"--exclude") || !strcmp(a,"--range")) {
            const char* field=!strcmp(a,"--range")?"ranges":a+2;
            xvalue* list=xdGet(config,field);
            if (!list) list=xdList(config,field);
            if (!list || xrtValueType(list)!=XVALUE_ARRAY || !xrtValueArrayAppendNew(list,xrtValueString(xdView(value)))) goto bad;
        } else {
            const char* key=!strcmp(a,"--duration")?"durationMs":!strcmp(a,"--delay")?"delayMs":
                !strcmp(a,"--interval")?"intervalMs":!strcmp(a,"--max-events")?"maxEvents":NULL;
            int n=xlpPositive(value,strcmp(a,"--max-events")!=0);
            if (!key || n<0) goto bad;
            xdNum(config,key,n);
        }
    }
    if (preview) target.jit=0;
    xdNum(config,"preview",preview);
    source=xrtPathAbs(argv[2]);
    base=source?xrtPathParent(source):NULL;
    tool=xrtPathExecutable();
    if (!source || !base || !tool || !xrtFileExists(source)) goto bad;
    target.program=source;
    target.config=config;
    if (xlcShellIsProjectPath(source)) {
        if (!xlLaunchProject(&target)) { fprintf(stderr,"xl profile: invalid project, configuration or output directory\n");goto done; }
    } else if (!xlLaunchOutput(&target,base,NULL)) goto done;
    if (!target.jit && !target.exe) {
        temp=xrtDirTemp(NULL,"xlprof-",NULL);
        if (!temp || !(target.exe=xrtPathJoin(temp,"target.exe"))) goto done;
    }
    xvalue* run=xdGet(target.selected,"run");
    xvalue* env=xdGet(run,"environment");
    const char* projectCwd=xdText(run,"workingDirectory");
    if (work) cwd=xrtPathAbs(work);
    else if (*projectCwd && strcmp(projectCwd,".")) cwd=xlLaunchResolve(base,projectCwd);
    else if (target.exe && !temp) cwd=xrtPathParent(target.exe);
    else cwd=xrtStrDup(base);
    if (!cwd) goto done;
    if (!manualArgs) {
        xvalue* params=xdGet(run,"arguments");
        if (params && (xrtValueType(params)!=XVALUE_ARRAY || xrtValueCount(params)>256)) goto bad;
        for (size_t i=0;params && i<xrtValueCount(params);++i) args[na++]=xdString(xdAt(params,i));
    }
    if (out) {
        report=xrtPathAbs(out);
        directory=report?xrtPathParent(report):NULL;
        if (!directory || !xrtDirCreateAll(directory)) goto done;
        xfile f=xrtOpen(report,XFILE_WRITE|XFILE_CREATE|XFILE_EXCLUSIVE);
        if (!f) { fprintf(stderr,"xl profile: choose a new writable report path: %s\n",out);goto done; }
        reserved=1;
        if (!xrtClose(f)) goto done;
    } else {
        directory=xrtPathAbs(".");
        xfile f=xrtFileTemp(directory,"profile-",".xlprof",&report);
        if (!f) goto done;
        reserved=1;
        if (!xrtClose(f)) goto done;
    }
    control=xlpControlName(report);
    if (!control || xrtFileExists(control)) {fprintf(stderr,"xl profile: control path already in use\n");goto done;}
    xfile marker=xrtOpen(control,XFILE_WRITE|XFILE_CREATE|XFILE_EXCLUSIVE);
    if (!marker) goto done;
    ownedControl=1;
    int ready=xrtWriteFull(marker,"-XLPROF1",8,NULL);
    if (!xrtClose(marker) || !ready) goto done;
    xdStr(config,"out",report);
    xdStr(config,"root",base);
    xdStr(config,"configuration",xdText(target.selected,"id"));
    size_t size=0;
    json=xrtJsonStringify(config,false,&size);
    xfile f=xrtFileTemp(NULL,"xlprof-",".json",&settings);
    if (!f) goto done;
    int ok=json && xrtWriteFull(f,json,size,NULL);
    if (!xrtClose(f) || !ok) goto done;
    const char* cmd[XL_LAUNCH_ARG_LIMIT+2*256+12];
    size_t n=0;
    cmd[n++]="__profile_compile";cmd[n++]=settings;cmd[n++]=target.jit?"run":"build";cmd[n++]=source;
    if (!target.jit) {cmd[n++]="-o";cmd[n++]=target.exe;}
    for (size_t i=0;target.args && i<xrtValueCount(target.args);++i) cmd[n++]=xdString(xdAt(target.args,i));
    for (size_t i=0;i<nf;++i) cmd[n++]=flags[i];
    if (target.jit) {
        cmd[n++]="--";
        for (size_t i=0;i<na;++i) cmd[n++]=args[i];
    }
    xl6ConsolePrintf(XL6_CONSOLE_STDERR,"[profile] %s\n",report);
    rc=xlpExec(tool,target.jit?cwd:base,cmd,n,target.jit?env:NULL);
    if (!target.jit && !rc) rc=xlpExec(target.exe,cwd,args,preview?0:na,env);
    if (preview && !rc) rc=xlpReadPreview(report);
    goto done;
bad:
    fprintf(stderr,"xl profile: invalid input or option. See xl profile --help.\n");
done:
    if (ownedControl) xrtFileDelete(control);
    if (settings) xrtFileDelete(settings);
    if (target.exe) xrtFileDelete(target.exe);
    if (temp) xrtDirRemove(temp);
    if (reserved && report) {
        xfile r=xrtOpen(report,XFILE_READ);
        char data[1]; size_t got=0;
        if (r) { xrtReadFull(r,data,1,&got); xrtClose(r); }
        if (!got) {xrtFileDelete(report); if (!rc) {fprintf(stderr,"xl profile: target did not produce a report\n");rc=2;} }
        else if (preview && !out) xrtFileDelete(report);
    }
    xrtValueRelease(config);xrtValueRelease(target.args);xrtValueRelease(target.selected);
    xrtFree(temp);xrtFree(settings);xrtFree(json);xrtFree(source);xrtFree(base);xrtFree(cwd);
    xrtFree(directory);xrtFree(tool);xrtFree(report);xrtFree(control);xrtFree(target.exe);
    return rc;
}

static int xlpCli(int argc,char** argv)
{
    if (argc<3 || !strcmp(argv[2],"--help") || !strcmp(argv[2],"-h")) return xlpHelp();
    if (!strcmp(argv[2],"report") || !strcmp(argv[2],"diff")) return xlpReport(argc,argv);
    if (!strcmp(argv[2],"start") || !strcmp(argv[2],"stop"))
        return argc==4?xlpControl(argv[3],!strcmp(argv[2],"stop")):2;
    return xlpRecord(argc,argv);
}
