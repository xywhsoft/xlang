/* DAP stdio front end. stdout is exclusively owned by xdSend. */
typedef struct {
    XldSession session;
    int seq,initialized,closing,lines0,columns0;
    xvalue *launch,*edit;
    uint64_t done;
} XldAdapter;
static void xdSend(XldAdapter* d,xvalue* msg)
{
    XldBuffer packet={0};
    xdNum(msg,"seq",++d->seq);
    if (!xdEncode(&packet,msg) || fwrite(packet.data,1,packet.len,stdout)!=packet.len || fflush(stdout))
        d->closing=1;
    free(packet.data);
    xrtValueRelease(msg);
}
static void xdEvent(XldAdapter* d,const char* event,xvalue* body)
{
    xvalue* msg=xrtValueObject();
    xdStr(msg,"type","event"); xdStr(msg,"event",event);
    if (body) xdPut(msg,"body",body);
    xdSend(d,msg);
}
static void xdReply(XldAdapter* d,xvalue* req,xvalue* body,const char* error)
{
    xvalue* msg=xrtValueObject();
    xdStr(msg,"type","response");
    xdNum(msg,"request_seq",xdInt(req,"seq"));
    xdStr(msg,"command",xdText(req,"command"));
    xdFlag(msg,"success",!error);
    if (error) xdStr(msg,"message",error);
    if (body) xdPut(msg,"body",body);
    xdSend(d,msg);
}
static void xdLaunched(XldAdapter* d,const char* error)
{
    if (d->launch) {
        xdReply(d,d->launch,NULL,error);
        xrtValueRelease(d->launch); d->launch=NULL;
    }
}
static void xdNotify(XldSession* s,const char* event,const char* text,size_t bytes)
{
    XldAdapter* d=(XldAdapter*)s->user;
    xvalue* body=xrtValueObject();
    if (!strcmp(event,"ready")) {
        xdStr(body,"name",s->attachPid?"xlang":xdBase(s->program));
        xdNum(body,"systemProcessId",xdInt(s->catalog,"pid"));
        xdFlag(body,"isLocalProcess",1); xdStr(body,"startMethod",s->attachPid?"attach":"launch");
        xdEvent(d,"process",body);
        xdEvent(d,"initialized",NULL);
        if (xdGet(s->catalog,"preprocessSha256")) {
            xvalue* info=xrtValueObject();
            xdStr(info,"preprocessSha256",xdText(s->catalog,"preprocessSha256"));
            xdEvent(d,"xlang/build",info);
        }
    } else if (!strcmp(event,"stop")) {
        xdStr(body,"reason",text);
        xdNum(body,"threadId",xldThread(s));
        xdFlag(body,"allThreadsStopped",0);
        if (!strcmp(text,"exception")) xdStr(body,"text",xdText(s->stop,"message"));
        if (!strcmp(text,"breakpoint")) {
            xvalue* ids=xdList(body,"hitBreakpointIds");
            for (size_t i=0;i<s->pointCount;++i)
                if (s->points[i].triggered)
                    xrtValueArrayAppendNew(ids,xrtValueInt(s->points[i].id));
        }
        xdEvent(d,"stopped",body);
    } else if (!strcmp(event,"edit") && d->edit) {
        xvalue* args=xdGet(d->edit,"arguments");
        int id=(int)(xdInt(args,"variablesReference")-(int64_t)s->epoch*4096);
        xvalue* v=xldLookup(xdGet(xldFrame(s,id/3),"values"),xdText(args,"name"),id%3);
        xdStr(body,"value",xdText(v,"value")); xdStr(body,"type",xdText(v,"type"));
        xdNum(body,"variablesReference",0);
        xdReply(d,d->edit,body,!strcmp(text,"edited")?NULL:"Target rejected edit. Check the type and range.");
        xrtValueRelease(d->edit); d->edit=NULL;
    } else if (!strcmp(event,"exit")) {
        xdLaunched(d,"Target exited before configuration.");
        xdNum(body,"exitCode",s->exitCode);
        if (!s->attachPid) xdEvent(d,"exited",body);
        else xrtValueRelease(body);
        xdEvent(d,"terminated",NULL);
        d->done=xldTime()+3000;
    } else {
        if (!strcmp(event,"error")) xdLaunched(d,text);
        xdStr(body,"category",!strcmp(event,"error")?"console":event);
        if (xrtUtf8Valid((xstrview){text,bytes},NULL))
            xdPut(body,"output",xrtValueString((xstrview){text,bytes}));
        else xdStr(body,"output","[non-UTF-8 output]\n");
        xdEvent(d,"output",body);
    }
}
static xvalue* xdCapabilities(void)
{
    xvalue* body=xrtValueObject();
    xdFlag(body,"supportsConfigurationDoneRequest",1);
    xdFlag(body,"supportsEvaluateForHovers",1);
    xdFlag(body,"supportsSetVariable",1);
    xdFlag(body,"supportsFunctionBreakpoints",1);
    xdFlag(body,"supportsConditionalBreakpoints",1);
    xdFlag(body,"supportsHitConditionalBreakpoints",1);
    xdFlag(body,"supportsLogPoints",1);
    xdFlag(body,"supportsTerminateRequest",1);
    xdFlag(body,"supportsBreakpointLocationsRequest",1);
    xdFlag(body,"supportsLoadedSourcesRequest",1);
    xdFlag(body,"supportsExceptionInfoRequest",1);
    xvalue* filters=xdList(body,"exceptionBreakpointFilters");
    xvalue* raised=xdAdd(filters);
    xdStr(raised,"filter","raised"); xdStr(raised,"label","Raised exceptions");
    xvalue* uncaught=xdAdd(filters);
    xdStr(uncaught,"filter","uncaught"); xdStr(uncaught,"label","Uncaught exceptions");
    return body;
}
static const char* xdBreakpoints(XldAdapter* d,xvalue* args,xvalue* body,int functions)
{
    XldSession* s=&d->session;
    xvalue* points=xdGet(args,"breakpoints");
    const char* file=xdText(xdGet(args,"source"),"path");
    if (xdInt(xdGet(args,"source"),"sourceReference")==1) file=xdText(s->catalog,"sourceName");
    char* abs=functions?xrtStrDup(""):!*file?NULL:xldSamePath(file,xdText(s->catalog,"sourceName"))?
        xrtStrDup(file):xldAbsolute(s,file);
    if (!abs) return "A source path is required.";
    size_t count=points?xrtValueCount(points):0;
    size_t retained=0;
    for (size_t i=0;i<s->pointCount;++i)
        if (s->points[i].temporary || !xldSamePath(s->points[i].path,abs)) ++retained;
    if (count+retained>4096) { xrtFree(abs); return "Too many breakpoints."; }
    for (size_t i=0;i<count;++i) {
        xvalue* b=xdAt(points,i);
        if ((functions && !*xdText(b,"name")) ||
            (!functions && (!xdGet(b,"line") || xdInt(b,"line")<1-d->lines0 || xdInt(b,"line")>=INT_MAX)) ||
            xldHitRule(xdText(b,"hitCondition"),1)<0) {
            xrtFree(abs); return "Invalid breakpoint name, line or hit condition.";
        }
    }
    int changed=!functions && xldSourceChanged(s,abs);
    xldRemovePoints(s,abs);
    size_t base=s->pointCount;
    for (size_t i=0;i<count;++i) {
        xvalue* b=xdAt(points,i);
        int64_t line=xdInt(b,"line");
        if (!xldAddPoint(s,abs,functions?1:(int)line+d->lines0,b)) {
            xrtFree(abs); return "Invalid breakpoint location or breakpoint limit exceeded.";
        }
        s->points[s->pointCount-1].changed=changed;
    }
    xrtFree(abs);
    if (!xldBind(s)) return "Unable to send breakpoints.";
    xvalue* result=xdList(body,"breakpoints");
    for (size_t i=base;i<s->pointCount;++i) {
        XldBreak* bp=s->points+i;
        xvalue* b=xdAdd(result);
        xdNum(b,"id",bp->id);
        if (!functions) { xdNum(b,"line",bp->line-d->lines0); xdSource(b,bp->path); }
        xdFlag(b,"verified",bp->verified);
        if (!bp->verified) xdStr(b,"message",bp->changed?"Source changed since compilation. Restart debugging.":"No executable statement here in the active build.");
    }
    return NULL;
}
static void xdChecksums(XldSession* s,xvalue* item,const char* path)
{
    const char* hash=xldSourceHash(s,path);
    if (hash) {
        xvalue* checksum=xdAdd(xdList(item,"checksums"));
        xdStr(checksum,"algorithm","SHA256"); xdStr(checksum,"checksum",hash);
    }
}
static void xdSources(XldAdapter* d,xvalue* args,xvalue* body,int locations)
{
    XldSession* s=&d->session;
    xvalue* a=xdList(body,locations?"breakpoints":"sources");
    const char* path=xdText(xdGet(args,"source"),"path");
    int64_t start=xdInt(args,"line")+d->lines0;
    int64_t end=xdGet(args,"endLine")?xdInt(args,"endLine")+d->lines0:start;
    for (size_t i=1;i<s->siteCount;++i) {
        xvalue* site=s->sites[i];
        if (!site) continue;
        if (locations) {
            int line=xldLine(site);
            if (line<start || line>end || !xldSamePath(path,xldPath(site))) continue;
            xvalue* item=xdAdd(a);
            xdNum(item,"line",line-d->lines0); xdNum(item,"column",xldColumn(site)-d->columns0);
        } else {
            size_t j=0;
            for (;j<xrtValueCount(a);++j)
                if (xldSamePath(xdText(xdAt(a,j),"path"),xldPath(site))) break;
            if (j==xrtValueCount(a)) {
                xvalue* item=xdAdd(a);
                xdStr(item,"name",xdBase(xldPath(site))); xdStr(item,"path",xldPath(site));
                xdChecksums(s,item,xldPath(site));
                if (xdGet(s->catalog,"sourceText") && xldSamePath(xldPath(site),xdText(s->catalog,"sourceName")))
                    xdNum(item,"sourceReference",1);
            }
        }
    }
}
static int64_t xdBaseId(XldSession* s) { return (int64_t)s->epoch*4096; }
static const char* xdStack(XldAdapter* d,xvalue* args,xvalue* body)
{
    XldSession* s=&d->session;
    if (xdInt(args,"threadId")!=xldThread(s)) return "Thread is not stopped.";
    int64_t start=xdInt(args,"startFrame"),count=xdInt(args,"levels");
    if (start<0 || count<0) return "Invalid stack range.";
    int64_t n=(int64_t)xrtValueCount(xldFrames(s));
    xdNum(body,"totalFrames",n);
    xvalue* frames=xdList(body,"stackFrames");
    for (int64_t i=start;i<n && (!count || i-start<count);++i) {
        xvalue* f=xldFrame(s,(int)i);
        xvalue* site=xldSite(s,xdInt(f,"site"));
        xvalue* frame=xdAdd(frames);
        xdNum(frame,"id",xdBaseId(s)+i);
        if (xdBool(f,"async",0)) {
            char label[512];
            snprintf(label,sizeof(label),"[async] %s",xdText(f,"name"));
            xdStr(frame,"name",label); xdStr(frame,"presentationHint","subtle");
        } else xdStr(frame,"name",xdText(f,"name"));
        if (site) {
            xdSource(frame,xldPath(site));
            xdChecksums(s,xdGet(frame,"source"),xldPath(site));
        }
        if (site && xdGet(s->catalog,"sourceText") && xldSamePath(xldPath(site),xdText(s->catalog,"sourceName")))
            xdNum(xdGet(frame,"source"),"sourceReference",1);
        xdNum(frame,"line",site?xldLine(site)-d->lines0:0);
        xdNum(frame,"column",site?xldColumn(site)-d->columns0:0);
    }
    return NULL;
}
static int xdFrameIndex(XldSession* s,xvalue* args)
{
    int64_t id=xdInt(args,"frameId");
    if (id<xdBaseId(s) || id>=xdBaseId(s)+256) return -1;
    return (int)(id-xdBaseId(s));
}
static const char* xdScopes(XldSession* s,xvalue* args,xvalue* body)
{
    int i=xdFrameIndex(s,args);
    if (!xldFrame(s,i)) return "Unknown or expired frame.";
    xvalue* list=xdList(body,"scopes");
    for (int j=0;j<3;++j) {
        xvalue* scope=xdAdd(list);
        xdStr(scope,"name",j==0?"Locals":j==1?"Arguments":"Globals");
        if (j<2) xdStr(scope,"presentationHint",j==0?"locals":"arguments");
        xdFlag(scope,"expensive",0); xdNum(scope,"variablesReference",xdBaseId(s)+i*3+j);
    }
    return NULL;
}
static void xdExpandable(XldSession* s,xvalue* item,xvalue* v)
{
    int64_t id=0;
    if (v && xdBool(v,"readOnly",0)) {
        xvalue* hint=xdChild(item,"presentationHint",xrtValueObject());
        xrtValueArrayAppendNew(xdList(hint,"attributes"),xrtValueString(xdView("readOnly")));
    }
    if (v && xdBool(v,"cycle",0)) xdStr(item,"value","<cycle>");
    else if (v && xdGet(v,"children")) {
        for (int j=0;j<s->childCount;++j)
            if (s->children[j]==v) { id=xdBaseId(s)+768+j; break; }
        size_t n=xrtValueCount(xdGet(v,"children"));
        xdNum(item,xdGet(v,"indexed")?"indexedVariables":"namedVariables",n);
        if (xdGet(v,"indexed")) {
            char buf[96];
            snprintf(buf,sizeof(buf),"[%lld]%s",(long long)xdInt(v,"indexed"),xdBool(v,"truncated",0)?" (partial)":"");
            xdStr(item,"value",buf);
        } else if (xdBool(v,"truncated",0)) xdStr(item,"value","<partial>");
    }
    xdNum(item,"variablesReference",id);
}
static const char* xdEvaluate(XldSession* s,xvalue* args,xvalue* body)
{
    int frame=xdGet(args,"frameId")?xdFrameIndex(s,args):0;
    char display[4097]; const char* type=NULL;
    xvalue* node=NULL;
    const char* error=xldEvaluate(xldFrame(s,frame),xdText(args,"expression"),
        display,sizeof(display),&type,&node,NULL);
    if (error) return error;
    xdStr(body,"result",display); xdStr(body,"type",type);
    xdExpandable(s,body,node);
    return NULL;
}
static const char* xdVariables(XldSession* s,xvalue* args,xvalue* body)
{
    int64_t ref=xdInt(args,"variablesReference");
    if (ref<xdBaseId(s) || ref>=xdBaseId(s)+768+s->childCount) return "Unknown or expired variable reference.";
    int id=(int)(ref-xdBaseId(s));
    xvalue* values=id>=768?xdGet(s->children[id-768],"children"):xdGet(xldFrame(s,id/3),"values");
    if (!values) return "Unknown frame.";
    xvalue* result=xdList(body,"variables");
    int64_t start=xdInt(args,"start"),count=xdInt(args,"count"),seen=0;
    if (start<0 || count<0) return "Invalid variable range.";
    for (size_t i=0;values && i<xrtValueCount(values);++i) {
        xvalue* v=xdAt(values,i);
        if ((id<768 && xdInt(v,"scope")!=id%3) || seen++<start) continue;
        if (count && seen-start>count) break;
        xvalue* item=xdAdd(result);
        xdStr(item,"name",xdText(v,"name")); xdStr(item,"type",xdText(v,"type"));
        if (id<768) xdStr(item,"evaluateName",xdText(v,"name"));
        xdPut(item,"value",xrtValueRetain(xdGet(v,"value")));
        xdExpandable(s,item,v);
    }
    return NULL;
}

static void xdRequest(XldAdapter* d,xvalue* req)
{
    XldSession* s=&d->session;
    const char* cmd=xdText(req,"command");
    xvalue* args=xdGet(req,"arguments");
    if (strcmp(xdText(req,"type"),"request")) return;
    if (!strcmp(cmd,"initialize") && !d->initialized) {
        d->initialized=1;
        d->lines0=!xdBool(args,"linesStartAt1",1);
        d->columns0=!xdBool(args,"columnsStartAt1",1);
        xdReply(d,req,xdCapabilities(),NULL);
        return;
    }
    if (!strcmp(cmd,"disconnect") || !strcmp(cmd,"terminate")) {
        int disconnect=!strcmp(cmd,"disconnect");
        xdLaunched(d,"Launch cancelled.");
        xdReply(d,req,NULL,NULL);
        if (s->phase!=XLD_EXIT && s->phase!=XLD_IDLE) {
            if (s->attachPid) {
                if (s->catalog) { xldQueue(s,"detach\n"); xldFlush(s); }
                xldChannelClose(&s->channel);
            } else xldKill(s);
            xldEnd(s,130,NULL);
        }
        if (disconnect) d->closing=1;
        return;
    }
    if (!d->initialized) { xdReply(d,req,NULL,"Initialize first."); return; }
    if (!strcmp(cmd,"launch") || !strcmp(cmd,"attach")) {
        int attach=!strcmp(cmd,"attach");
        if (s->phase!=XLD_IDLE) xdReply(d,req,NULL,"A session is already active.");
        else if (attach?xldAttach(s,args):xldLaunch(s,args)) d->launch=xrtValueRetain(req);
        else {
            xdReply(d,req,NULL,attach?"Cannot attach. Check processId and the private token.":"Cannot launch. Check program, cwd and buildArgs.");
            xldEnd(s,1,NULL);
        }
        return;
    }
    if (!strcmp(cmd,"configurationDone") && s->phase==XLD_CONFIG) {
        xdReply(d,req,NULL,NULL);
        xdLaunched(d,NULL);
        xldResume(s,s->entry?'e':'c');
        return;
    }
    const char* error=NULL;
    xvalue* body=xrtValueObject();
    if (!strcmp(cmd,"threads")) {
        xvalue* threads=xdList(body,"threads");
        if (s->stop) {
            xvalue* thread=xdAdd(threads);
            xdNum(thread,"id",xldThread(s));
            if (xdInt(s->stop,"task")) {
                char label[512];
                snprintf(label,sizeof(label),"%s #%lld · %s",xdInt(s->stop,"taskKind")==1?"async":"generator",
                    (long long)xdInt(s->stop,"task"),xdText(xldFrame(s,0),"name"));
                xdStr(thread,"name",label);
                xdNum(thread,"xlangTaskId",xdInt(s->stop,"task"));
                xdNum(thread,"xlangResume",xdInt(s->stop,"resume"));
            } else xdStr(thread,"name",xdText(xldFrame(s,0),"name"));
            xvalue* running=xdGet(s->stop,"running");
            for (size_t i=0;running && i<xrtValueCount(running);++i) {
                xvalue* item=xdAt(running,i);
                thread=xdAdd(threads);
                xdNum(thread,"id",xdInt(item,"id"));
                xdStr(thread,"name",xdText(item,"name"));
                xdFlag(thread,"xlangRunning",1);
            }
        }
    } else if (!s->catalog || s->phase==XLD_EXIT) error="The debug target is not ready.";
    else if (!strcmp(cmd,"setBreakpoints")) error=xdBreakpoints(d,args,body,0);
    else if (!strcmp(cmd,"setFunctionBreakpoints")) error=xdBreakpoints(d,args,body,1);
    else if (!strcmp(cmd,"setExceptionBreakpoints")) {
        xvalue* filters=xdGet(args,"filters");
        s->exceptions=0;
        for (size_t i=0;filters && i<xrtValueCount(filters);++i) {
            const char* filter=xdString(xdAt(filters,i));
            if (!strcmp(filter,"raised")) s->exceptions|=1;
            if (!strcmp(filter,"uncaught")) s->exceptions|=2;
        }
        if (!xldQueue(s,"exceptions %d\n",s->exceptions)) error="Cannot send exception filters.";
    } else if (!strcmp(cmd,"source")) {
        if (xdInt(args,"sourceReference")==1 && xdGet(s->catalog,"sourceText")) {
            xdStr(body,"content",xdText(s->catalog,"sourceText"));
            xdStr(body,"mimeType","text/x-xlang");
        } else error="Unknown source reference.";
    } else if (!strcmp(cmd,"loadedSources") || !strcmp(cmd,"breakpointLocations"))
        xdSources(d,args,body,!strcmp(cmd,"breakpointLocations"));
    else if (!strcmp(cmd,"xlang/input")) {
        const char* data=xdText(args,"text");
        if (!s->child || (s->phase!=XLD_RUNNING && s->phase!=XLD_STOPPED))
            error="No launched target.";
        else if (xdBool(args,"eof",0)) {
            if (!xrtProcessClose(s->child,XPROCESS_STDIN)) error="Cannot close stdin.";
        } else {
            int n=xldWriteInput(xrtProcessStreamNative(s->child,XPROCESS_STDIN),data,strlen(data));
            if (n<0 || (!n && *data)) error="Input pipe closed or full, or input exceeds 4096 bytes.";
            else xdNum(body,"bytesWritten",n);
        }
    } else if (!strcmp(cmd,"pause")) {
        if (s->phase!=XLD_RUNNING || !xldQueue(s,"pause\n")) error="Target is not running.";
    } else if (s->phase!=XLD_STOPPED) error="Target is not stopped.";
    else if (!strcmp(cmd,"stackTrace")) error=xdStack(d,args,body);
    else if (!strcmp(cmd,"scopes")) error=xdScopes(s,args,body);
    else if (d->edit) error="A variable update is in progress.";
    else if (!strcmp(cmd,"xlang/runToCursor")) {
        const char* path=xdText(xdGet(args,"source"),"path");
        xldRemoveTemporary(s);
        XldBreak* b=*path?xldAddPoint(s,path,(int)xdInt(args,"line")+d->lines0,NULL):NULL;
        if (!b || !xldBind(s) || !b->verified) {
            if (b) { b->temporary=1; xldRemoveTemporary(s); }
            error="Cannot run to an inactive location.";
        } else {
            b->temporary=1;
            int64_t tid=xldThread(s);
            xldResume(s,'c');
            xdReply(d,req,body,NULL);
            body=xrtValueObject();
            xdNum(body,"threadId",tid); xdFlag(body,"allThreadsContinued",1);
            xdEvent(d,"continued",body);
            return;
        }
    } else if (!strcmp(cmd,"setVariable")) {
        int64_t ref=xdInt(args,"variablesReference");
        if (ref<xdBaseId(s) || ref>=xdBaseId(s)+768) error="Expected a current frame scope.";
        else {
            int id=(int)(ref-xdBaseId(s));
            error=xldSetVariable(s,id/3,id%3,xdText(args,"name"),xdText(args,"value"));
            if (!error) {
                xrtValueRelease(body);
                d->edit=xrtValueRetain(req);
                return;
            }
        }
    } else if (!strcmp(cmd,"evaluate")) error=xdEvaluate(s,args,body);
    else if (!strcmp(cmd,"variables")) error=xdVariables(s,args,body);
    else if (!strcmp(cmd,"exceptionInfo")) {
        if (strcmp(xdText(s->stop,"reason"),"exception")) error="Not stopped on an exception.";
        else {
            xdStr(body,"exceptionId","xlang.error");
            xdStr(body,"description",xdText(s->stop,"message"));
            xdStr(body,"breakMode",xdInt(s->stop,"exception")==2?"unhandled":"always");
        }
    } else if (!strcmp(cmd,"continue") || !strcmp(cmd,"stepIn") || !strcmp(cmd,"stepOut") || !strcmp(cmd,"next")) {
        char mode=!strcmp(cmd,"continue")?'c':!strcmp(cmd,"stepIn")?'i':!strcmp(cmd,"stepOut")?'o':'n';
        int64_t thread=xldThread(s);
        if (xdInt(args,"threadId")!=thread || !xldResume(s,mode)) error="Unknown thread or unavailable target.";
        else {
            if (mode=='c') xdFlag(body,"allThreadsContinued",1);
            xdReply(d,req,body,NULL);
            body=xrtValueObject();
            xdNum(body,"threadId",thread); xdFlag(body,"allThreadsContinued",1);
            xdEvent(d,"continued",body);
            return;
        }
    } else error="Unsupported request.";
    xdReply(d,req,body,error);
}
static int xldDap(void)
{
    XldAdapter d={0};
    XldBuffer input={0};
    char buf[16384];
    int ok=1;
    d.session.notify=xdNotify; d.session.user=&d;
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);
    _setmode(_fileno(stdout),_O_BINARY);
#else
    signal(SIGPIPE,SIG_IGN);
#endif
    while (!d.closing && (!d.done || xldTime()<d.done)) {
        int n=xldReadAvailable(xldStdin(),buf,sizeof(buf));
        if (n<0) break;
        if (n>0) {
            if (!xldAppend(&input,buf,(size_t)n)) { ok=0; break; }
            xvalue* req=NULL;
            int state=0;
            while (!d.closing && (state=xdReadPacket(&input,&req))>0) {
                xdRequest(&d,req);
                xrtValueRelease(req); req=NULL;
            }
            if (state<0) { ok=0; break; }
        }
        if (!d.closing && !xldTick(&d.session) && !n) xrtSleep(3);
    }
    free(input.data);
    xrtValueRelease(d.launch);
    xrtValueRelease(d.edit);
    xldDestroy(&d.session);
    return ok?0:1;
}
