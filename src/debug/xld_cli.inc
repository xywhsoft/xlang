/* Interactive front end. A script can also be redirected into xl dbg. */
static void xldPrintFrame(XldSession* s,int index,int vars)
{
    xvalue* f=xldFrame(s,index);
    if (!f) return;
    xvalue* site=xldSite(s,xdInt(f,"site"));
    printf("#%d %s at %s:%d:%d\n",index,xdText(f,"name"),xldPath(site),xldLine(site),xldColumn(site));
    if (!vars) return;
    xvalue* values=xdGet(f,"values");
    for (size_t i=0;values && i<xrtValueCount(values);++i) {
        xvalue* v=xdAt(values,i);
        printf("  %s %s = %s\n",xdText(v,"type"),xdText(v,"name"),xdText(v,"value"));
    }
}
static int xldCliPoint(XldSession* s,const char* location)
{
    char* tmp=(char*)malloc(strlen(location)+1);
    if (!tmp) return 0;
    strcpy(tmp,location);
    char* split=strrchr(tmp,':');
    if (split) *split++=0;
    char* end=NULL;
    long n=strtol(split?split:tmp,&end,10);
    XldBreak* b=NULL;
    if (n>0 && n<=INT_MAX && !*end)
        b=xldAddPoint(s,split?tmp:s->program,(int)n,NULL);
    free(tmp);
    if (!b || !xldBind(s)) return 0;
    if (s->catalog && !b->verified) fprintf(stderr,"No active statement at %s\n",location);
    return 1;
}
static void xldCliNotify(XldSession* s,const char* event,const char* text,size_t bytes)
{
    if (!strcmp(event,"ready")) {
        for (size_t i=0;i<s->pointCount;++i)
            if (!s->points[i].verified)
                fprintf(stderr,"No active statement at %s:%d\n",s->points[i].path,s->points[i].line);
        xldResume(s,s->entry?'e':'c');
    } else if (!strcmp(event,"stop")) {
        printf("Stopped (%s) thread %lld\n",text,(long long)xldThread(s));
        int frame=0;
        xldPrintFrame(s,frame,0);
        while (s->phase==XLD_STOPPED) {
            char cmd[2048];
            printf("xld> "); fflush(stdout);
            if (!fgets(cmd,sizeof(cmd),stdin)) strcpy(cmd,"quit");
            cmd[strcspn(cmd,"\r\n")]=0;
            if (!strcmp(cmd,"quit") || !strcmp(cmd,"q")) { xldKill(s); break; }
            else if (!strcmp(cmd,"continue") || !strcmp(cmd,"c")) xldResume(s,'c');
            else if (!strcmp(cmd,"next") || !strcmp(cmd,"n")) xldResume(s,'n');
            else if (!strcmp(cmd,"step") || !strcmp(cmd,"s")) xldResume(s,'i');
            else if (!strcmp(cmd,"out") || !strcmp(cmd,"o")) xldResume(s,'o');
            else if (!strcmp(cmd,"bt")) {
                for (int i=0;xldFrame(s,i);++i) xldPrintFrame(s,i,0);
            } else if (!strcmp(cmd,"vars")) xldPrintFrame(s,frame,1);
            else if (!strncmp(cmd,"p ",2)) {
                char result[4097];
                const char* error=xldEvaluate(xldFrame(s,frame),cmd+2,result,sizeof(result),NULL,NULL,NULL);
                puts(error?error:result);
            }
            else if (!strncmp(cmd,"frame ",6) && xldFrame(s,atoi(cmd+6))) {
                frame=atoi(cmd+6); xldPrintFrame(s,frame,0);
            } else if (!strncmp(cmd,"break ",6)) {
                if (!xldCliPoint(s,cmd+6)) puts("Expected break [file:]line");
            } else if (!strcmp(cmd,"clear")) {
                xldRemovePoints(s,NULL); xldBind(s);
            } else puts("continue, next, step, out, bt, frame N, vars, p expression, break [file:]line, clear, quit");
        }
    } else if (!strcmp(event,"error")) fprintf(stderr,"%s\n",text);
    else if (!strcmp(event,"stdout") || !strcmp(event,"stderr")) {
        FILE* f=!strcmp(event,"stdout")?stdout:stderr;
        fwrite(text,1,bytes,f); fflush(f);
    }
}
static int xldCli(int argc,char** argv)
{
    setvbuf(stdin,NULL,_IONBF,0);
    if (argc<3 || !strcmp(argv[2],"--help")) {
        puts("xl dbg <file.xl|file.xlp> [--break [file:]line] [--stop-on-entry] [--jit] [-D...|-U...] [-- args...]");
        return argc<3?2:0;
    }
    XldSession s={0};
    s.notify=xldCliNotify; s.interactive=1;
    xvalue* config=xrtValueObject();
    xdStr(config,"program",argv[2]);
    xvalue* build=xdList(config,"buildArgs");
    xvalue* args=xdList(config,"args");
    int entry=1,force=0,valid=1;
    for (int i=3;i<argc;++i) {
        if (!strcmp(argv[i],"--")) {
            while (++i<argc) xrtValueArrayAppendNew(args,xrtValueString(xdView(argv[i])));
            break;
        } else if (!strcmp(argv[i],"--break") && i+1<argc) { ++i; entry=0; }
        else if (!strcmp(argv[i],"--stop-on-entry")) force=1;
        else if (!strcmp(argv[i],"--jit")) xdFlag(config,"jit",1);
        else if (!strncmp(argv[i],"-D",2) || !strncmp(argv[i],"-U",2))
            xrtValueArrayAppendNew(build,xrtValueString(xdView(argv[i])));
        else valid=0;
    }
    xdFlag(config,"stopOnEntry",entry || force);
    if (valid) valid=xldLaunch(&s,config);
    for (int i=3; valid && i<argc && strcmp(argv[i],"--");++i)
        if (!strcmp(argv[i],"--break")) valid=xldCliPoint(&s,argv[++i]);
    xrtValueRelease(config);
    if (!valid) fprintf(stderr,"Cannot start debug session. Check input path and options.\n");
    while (valid && s.phase!=XLD_EXIT) if (!xldTick(&s)) xrtSleep(3);
    int code=valid?s.exitCode:2;
    xldDestroy(&s);
    return code;
}
