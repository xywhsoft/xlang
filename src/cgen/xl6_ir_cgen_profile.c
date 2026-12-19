/* Profile sites are selected once per emission, from verified XLIR only.
 * A zero byte means that no call to the collector is generated at this site. */
enum { XL6_PROF_SELECTED=1, XL6_PROF_CHILD=2, XL6_PROF_FRAME=4, XL6_PROF_NATIVE=8, XL6_PROF_RANGE=16 };

static int xl6ProfileGlob(const char* pattern,const char* s)
{
    const char* star=NULL;
    const char* retry=NULL;
    while (*s) {
        if (*pattern=='*') { star=++pattern; retry=s; continue; }
        if (*pattern=='?' || *pattern==*s ||
            ((*pattern=='/' || *pattern=='\\') && (*s=='/' || *s=='\\'))) {
            ++s; ++pattern; continue;
        }
        if (!star) return 0;
        s=++retry;
        pattern=star;
    }
    while (*pattern=='*') ++pattern;
    return !*pattern;
}

static const char* xl6ProfileLeaf(const char* path)
{
    const char* file=path;
    for (;*path;++path) if (*path=='/' || *path=='\\') file=path+1;
    return file;
}

static const char* xl6ProfileRelative(const char* root,const char* path)
{
    if (!path || !*path) return "<script>";
    if (*path=='<') return path;
    int absolute=*path=='/' || *path=='\\' || path[1]==':';
    const char* external=absolute?xl6ProfileLeaf(path):path;
    if (!root || !*root) return external;
    const char* s=path;
    while (*root && *s) {
        char a=*root++,b=*s++;
        if (a=='\\') a='/';
        if (b=='\\') b='/';
#ifdef _WIN32
        if (a>='A' && a<='Z') a+=32;
        if (b>='A' && b<='Z') b+=32;
#endif
        if (a!=b) return external;
    }
    if (!*root && (*s=='/' || *s=='\\')) return s+1;
    return external;
}

static int xl6ProfileMatch(const char* pattern,const char* path,const char* name,int line,int native)
{
    if (!strncmp(pattern,"native:",7)) return native && xl6ProfileGlob(pattern+7,name);
    if (!strncmp(pattern,"file:",5)) return xl6ProfileGlob(pattern+5,path);
    if (!strncmp(pattern,"site:",5)) {
        char site[4096];
        int n=snprintf(site,sizeof(site),"%s:%d:%s",path,line,name);
        return n>0 && n<(int)sizeof(site) && xl6ProfileGlob(pattern+5,site);
    }
    const char* leaf=xl6ProfileLeaf(path);
    const char* dot=strrchr(leaf,'.');
    size_t size=dot?(size_t)(dot-leaf):strlen(leaf);
    char qualified[2048];
    if (size>=sizeof(qualified)) return 0;
    memcpy(qualified,leaf,size); qualified[size]=0;
    if (!strncmp(pattern,"module:",7)) return xl6ProfileGlob(pattern+7,qualified);
    if (!strncmp(pattern,"symbol:",7)) pattern+=7;
    if (xl6ProfileGlob(pattern,name)) return 1;
    const char* member=strrchr(name,'.');
    if (member && xl6ProfileGlob(pattern,member+1)) return 1;
    if (size+strlen(name)+2>sizeof(qualified)) return 0;
    qualified[size]='.';
    strcpy(qualified+size+1,name);
    return xl6ProfileGlob(pattern,qualified);
}

static unsigned xl6ProfileFunction(const XL6_IrCgenOptions* o,const XL6_IrModule* m,const XL6_IrFunction* fn)
{
    if (!o || !o->profileSites || !fn) return 0;
    unsigned id=1+(unsigned)(fn-m->functions);
    return o->profileSites[id]?id:0;
}

static unsigned xl6ProfileNative(const XL6_IrCgenOptions* o,const XL6_IrModule* m,const XL6_IrInstruction* ins)
{
    if (!o || !o->profileSites || ins->kind!=XL6_IR_INSTR_CALL) return 0;
    const XL6_IrCallTarget* target=xl6IrCallTargetGet(m,ins->targetSymbol);
    if (!target || target->kind!=XL6_IR_CALL_TARGET_EXTERN_C) return 0;
    unsigned id=1+(unsigned)m->functionCount+(unsigned)(target-m->callTargets);
    return o->profileSites[id]?id:0;
}

static const XL6_IrDebugSite* xl6ProfileLocation(const XL6_IrModule* m,const XL6_IrFunction* fn)
{
    unsigned id=fn->debugEntry;
    if (!id) for (size_t i=fn->firstInstruction;i<fn->firstInstruction+fn->instructionCount;++i) {
        id=m->instructions[i].sourceSpan.debugSite;
        if (id) break;
    }
    return id && id<=m->debugSiteCount?m->debugSites+id-1:NULL;
}

static int xl6ProfileEmit(XL6_Output* out,const XL6_IrModule* m,const XL6_IrCgenOptions* o,
                          XL6_DiagList* diags,unsigned char* mask)
{
    const XL6_ProfileConfig* c=o->profile;
    unsigned matches=0,frames=0;
    unsigned char matched[256]={0},marked[64]={0};
    xsha256 rules,build;
    xrtSha256Init(&rules);
    xrtSha256Init(&build);
    for (size_t i=0;i<c->includeCount;++i) xrtSha256Update(&rules,c->include[i],strlen(c->include[i])+1);
    xrtSha256Update(&rules,"",1);
    for (size_t i=0;i<c->excludeCount;++i) xrtSha256Update(&rules,c->exclude[i],strlen(c->exclude[i])+1);
    xrtSha256Update(&rules,"",1);
    if (c->frame) xrtSha256Update(&rules,c->frame,strlen(c->frame));
    for (size_t i=0;i<c->rangeCount;++i) xrtSha256Update(&rules,c->ranges[i],strlen(c->ranges[i])+1);
    xrtSha256Update(&rules,&c->followTasks,sizeof(c->followTasks));
    size_t count=m->functionCount+m->callTargetCount;
    /* Do not expose unused registry entries as callable native symbols. */
    for (size_t i=0;i<m->instructionCount;++i) {
        const XL6_IrInstruction* ins=m->instructions+i;
        if (ins->kind!=XL6_IR_INSTR_CALL) continue;
        const XL6_IrCallTarget* target=xl6IrCallTargetGet(m,ins->targetSymbol);
        if (target && target->kind==XL6_IR_CALL_TARGET_EXTERN_C && target->cName &&
            xl6IrForeignOperationInvokesFunction(target->foreignOperationAbi))
            mask[1+m->functionCount+(size_t)(target-m->callTargets)]=XL6_PROF_NATIVE;
    }
    xl6OutputPuts("typedef struct { unsigned id,flags; int line,col; const char *name,*file,*hash,*label; } xpr_symbol;\n"
        "static const xpr_symbol xpr_symbols[]={\n",out);
    for (size_t i=1;i<=count;++i) {
        int native=i>m->functionCount;
        const char* name;
        char method[4096];
        const char* path="<native>";
        int line=0,column=0;
        if (native) {
            if (!mask[i]) continue;
            name=m->callTargets[i-1-m->functionCount].cName;
        } else {
            const XL6_IrFunction* fn=m->functions+i-1;
            if (fn->reachability==XL6_IR_REACHABILITY_UNREACHABLE ||
                fn->kind==XL6_IR_FUNCTION_MODULE_FINI || fn->kind==XL6_IR_FUNCTION_CLASS_FINI) continue;
            const XL6_IrDebugSite* loc=xl6ProfileLocation(m,fn);
            name=fn->debugName?fn->debugName:"<function>";
            if (fn->debugOwner && *fn->debugOwner) {
                int n=snprintf(method,sizeof(method),"%s.%s",fn->debugOwner,name);
                if (n>0 && n<(int)sizeof(method)) name=method;
            }
            path=loc && loc->path?loc->path:o->debugSourcePath;
            if (loc) { line=loc->line; column=loc->column; }
            if (path && !strcmp(path,"<stdlib>")) continue;
        }
        const char* relative=xl6ProfileRelative(c->root,path);
        int selected=!c->includeCount,excluded=0;
        for (size_t j=0;j<c->includeCount;++j)
            if (xl6ProfileMatch(c->include[j],relative,name,line,native)) {matched[j]=1;selected=1;}
        for (size_t j=0;j<c->excludeCount && !excluded;++j)
            excluded=xl6ProfileMatch(c->exclude[j],relative,name,line,native);
        int frame=c->frame && xl6ProfileMatch(c->frame,relative,name,line,native);
        if (c->preview && excluded && selected) fprintf(stderr,"[profile] excluded: %s (%s:%d)\n",name,relative,line);
        char label[128]={0};
        for (size_t j=0;!excluded && j<c->rangeCount;++j) {
            const char* eq=strchr(c->ranges[j],'=');
            if (!xl6ProfileMatch(eq+1,relative,name,line,native)) continue;
            if (*label) return xl6IrCgenDiag(diags,m,XL6_IR_NODE_INVALID,"Overlapping profile range selectors");
            memcpy(label,c->ranges[j],(size_t)(eq-c->ranges[j]));
            marked[j]=1;mask[i]|=XL6_PROF_RANGE;
        }
        if (excluded || (!selected && !c->subtree && !frame && !*label)) { mask[i]=0;continue; }
        mask[i]|=selected?XL6_PROF_SELECTED:XL6_PROF_CHILD;
        if (frame) { mask[i]|=XL6_PROF_FRAME; ++frames; }
        if (selected) ++matches;
        xl6OutputPrintf(out,"{%u,%u,%d,%d,",(unsigned)i,(unsigned)mask[i],line,column);
        xl6IrCgenDebugCStringLiteral(out,name);
        xl6OutputPuts(",",out);
        xl6IrCgenDebugCStringLiteral(out,relative);
        xl6OutputPuts(",\"",out);
        if (path && !native && o->debugReport) {
            for (size_t j=0;j<o->debugReport->count;++j) {
                const XL6_SourceReportItem* r=o->debugReport->items+j;
                if (!r->path || !(r->kind&XL6_SOURCE_REPORT_SOURCE) || strcmp(path,r->path)) continue;
                for (int b=0;b<32;++b) xl6OutputPrintf(out,"%02x",(unsigned)r->rawSha256[b]);
                break;
            }
        }
        xl6OutputPuts("\",",out);
        xl6IrCgenDebugCStringLiteral(out,label);
        xl6OutputPuts("},\n",out);
    }
    for (size_t i=0;i<c->includeCount;++i) if (!matched[i])
        fprintf(stderr,"[profile] no reachable match for %s\n",c->include[i]);
    for (size_t j=0;j<c->rangeCount;++j) if (!marked[j])
        return xl6IrCgenDiag(diags,m,XL6_IR_NODE_INVALID,"Profile range matched no reachable function");
    if (!matches) return xl6IrCgenDiag(diags,m,XL6_IR_NODE_INVALID,"Profile filters matched no reachable functions");
    if (c->frame && !frames) return xl6IrCgenDiag(diags,m,XL6_IR_NODE_INVALID,"Profile frame selector matched no function");
    xl6OutputPuts("{0}};\nstatic const char *xpr_destination=",out);
    xl6IrCgenDebugCStringLiteral(out,c->output);
    xl6OutputPuts(",*xpr_configuration=",out);
    xl6IrCgenDebugCStringLiteral(out,c->configuration);
    xl6OutputPuts(",*xpr_fingerprint=\"",out);
    unsigned char digest[32];
    if (o->debugReport) {
        xrtSha256Update(&build,o->debugReport->preprocessSha256,32);
        for (size_t j=0;j<o->debugReport->count;++j)
            xrtSha256Update(&build,o->debugReport->items[j].rawSha256,32);
    }
    xrtSha256Final(&build,digest);
    for (int b=0;b<32;++b) xl6OutputPrintf(out,"%02x",(unsigned)digest[b]);
    xl6OutputPrintf(out,"\";\n#define XPR_FOLLOW %d\n#define XPR_RULES \"",c->followTasks);
    xrtSha256Final(&rules,digest);
    for (int b=0;b<32;++b) xl6OutputPrintf(out,"%02x",(unsigned)digest[b]);
    xl6OutputPrintf(out,"\"\n#define XPR_COUNT %u\n#define XPR_METHOD %d\n#define XPR_MANUAL %d\n"
        "#define XPR_DELAY %d\n#define XPR_DURATION %d\n#define XPR_INTERVAL %d\n#define XPR_EVENTS %d\n"
        "#define XPR_JIT %d\n#define XPR_PREVIEW %d\n#define XPR_FILTERED %d\n#define XPR_SUBTREE %d\n"
        "#include <__xl_runtime/xl6_profile_target.h>\n",
        (unsigned)count+1,c->method,c->manual,c->delayMs,c->durationMs,c->intervalMs,c->maxEvents,
        !o->emitMainWrapper,c->preview,(c->includeCount||c->excludeCount)?1:0,c->subtree);
    return !xl6OutputHasFailed(out);
}
