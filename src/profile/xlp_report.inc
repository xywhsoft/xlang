#include "xlp_compare.h"
#include "xlp_html.inc"
static int xlpPositive(const char*,int);

static int xlpReadPreview(const char* path)
{
    XpReport r={0};
    if (!xpRead(&r,path)) {fprintf(stderr,"%s\n",r.error);return 2;}
    size_t selected=0;
    for (size_t i=0;i<r.capacity;++i) if (r.symbols[i]) {
        XpSymbol* s=r.symbols[i];
        if (s->flags&1) ++selected;
        xl6ConsolePrintf(XL6_CONSOLE_STDOUT,"%-8s %s%s  %s:%u:%u\n",
            s->flags&1?"selected":"subtree",s->name,s->flags&4?" [frame]":"",s->file,s->line,s->column);
    }
    printf("%zu selected, %zu observable. Preview only.\n",selected,r.count);
    xpClear(&r);
    return 0;
}
static void xlpQuote(FILE* f,const char* s,int csv)
{
    fputc('"',f);
    if (csv && *s && strchr("=+-@\t\r",*s)) fputc('\'',f);
    for (const unsigned char* p=(const unsigned char*)s;*p;++p) {
        if (!csv && (*p<32 || *p=='<' || *p=='&' || *p=='>')) fprintf(f,"\\u%04x",*p);
        else {
            if (*p=='"' || (!csv && *p=='\\')) fputc(csv?'"':'\\',f);
            fputc(*p,f);
        }
    }
    fputc('"',f);
}
static FILE* xlpOpenExport(const char* path)
{
    if (!path) return stdout;
#ifdef _WIN32
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,NULL,0);
    wchar_t* str=n?(wchar_t*)malloc(n*sizeof(wchar_t)):NULL;
    if (!str || !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,str,n)) {free(str);return NULL;}
    xfile out=xrtOpen(path,XFILE_WRITE|XFILE_CREATE|XFILE_EXCLUSIVE);
    FILE* stream=out && xrtClose(out)?_wfopen(str,L"wb"):NULL;
    free(str);
    return stream;
#else
    return fopen(path,"wbx");
#endif
}
static int xlpSpeedscope(FILE* f,XpReport* r,unsigned thread)
{
    fprintf(f,"{\"$schema\":\"https://www.speedscope.app/file-format-schema.json\","
        "\"name\":\"xlang aggregated %s\",\"shared\":{\"frames\":[",r->method);
    /* IDs can be sparse. Store the compact Speedscope index separately. */
    unsigned* map=(unsigned*)calloc(r->capacity,sizeof(unsigned));
    if (!map) return 0;
    unsigned seq=0;
    for (size_t i=0;i<r->capacity;++i) if (r->symbols[i]) {
        XpSymbol* s=r->symbols[i];
        if (seq) fputc(',',f);
        map[i]=seq++;
        fputs("{\"name\":",f); xlpQuote(f,s->name,0);
        fputs(",\"file\":",f); xlpQuote(f,s->file,0);
        fprintf(f,",\"line\":%u,\"col\":%u}",s->line,s->column);
    }
    fputs("]},\"profiles\":[",f);
    int first=1;
    for (unsigned t=1;t<=r->threads;++t) {
        if (thread && t!=thread) continue;
        XpU64 sum=0;
        for (size_t i=0;i<r->pathCount;++i) if (r->paths[i].thread==t) sum+=r->paths[i].stats.self;
        if (!first) fputc(',',f);
        first=0;
        fprintf(f,"{\"type\":\"sampled\",\"name\":\"Thread %u (aggregated)\",\"unit\":\"%s\","
            "\"startValue\":0,\"endValue\":%llu,\"samples\":[",t,!strcmp(r->unit,"cycles")?"none":"nanoseconds",sum);
        int sep=0;
        for (size_t i=0;i<r->pathCount;++i) {
            XpPath* p=r->paths+i;
            if (p->thread!=t || !p->stats.self) continue;
            unsigned stack[512],depth=0;
            for (;p && depth<512;p=p->parent?r->paths+p->parent-1:NULL) stack[depth++]=map[p->symbol];
            if (sep++) fputc(',',f);
            fputc('[',f);
            while (depth) {fprintf(f,"%u",stack[--depth]);if (depth) fputc(',',f);}
            fputc(']',f);
        }
        fputs("],\"weights\":[",f);
        sep=0;
        for (size_t i=0;i<r->pathCount;++i) if (r->paths[i].thread==t && r->paths[i].stats.self)
            fprintf(f,"%s%llu",sep++?",":"",r->paths[i].stats.self);
        fputs("]}",f);
    }
    free(map);
    fputs("]}\n",f);
    return 1;
}
static void xlpEvents(FILE* f,const XpReport* r,unsigned thread,int perfetto)
{
    if (perfetto) fputs("{\"displayTimeUnit\":\"ns\",\"traceEvents\":[",f);
    int sep=0;
    for (size_t i=0;i<r->eventCount;++i) {
        const XpEvent* e=r->events+i;
        if (thread && e->thread!=thread) continue;
        if (sep++) fputc(',',f);
        if (perfetto) {
            fputs("{\"name\":",f);
            const XpSymbol* s=xpSymbol(r,e->symbol);
            xlpQuote(f,*s->label?s->label:s->name,0);
            fprintf(f,",\"ph\":\"X\",\"cat\":\"xlang\",\"pid\":1,\"tid\":%u,\"ts\":%.3f,\"dur\":%.3f,"
                "\"args\":{\"task\":%u,\"parentTask\":%u,\"kind\":%u,\"result\":%u,\"cut\":%u}}",
                e->thread,e->start/1000.,e->elapsed/1000.,e->task,e->caller,e->kind,e->result,e->cut);
        } else fprintf(f,"[%u,%llu,%llu,%u,%llu,%llu,%llu,%u,%u,%u,%u,%u,%llu]",
            e->thread,e->serial,e->parent,e->symbol,e->start,e->elapsed,e->self,
            e->task,e->caller,e->kind,e->result,e->cut,e->created);
    }
    if (perfetto) fputs("]}\n",f);
}
static void xlpMetric(FILE* f,const XpStats* s,int p)
{
    if (s->calls<(XpU64)(100/(100-p)) || !s->hist) fputs("null",f);
    else fprintf(f,"%llu",xpQuantile(s,(unsigned)p));
}
static void xlpJsonRow(FILE* f,const XpRow* x,int sample,int diff)
{
    XpStats empty={0};
    const XpStats* s=x->now?&x->now->stats:&empty;
    fprintf(f,"{\"id\":%u,\"name\":",x->now?x->now->id:0);
    xlpQuote(f,x->symbol->name,0);fputs(",\"file\":",f);xlpQuote(f,x->symbol->file,0);
    fprintf(f,",\"line\":%u,\"column\":%u,\"flags\":%u,\"self\":%llu,\"total\":%llu",
        x->symbol->line,x->symbol->column,x->symbol->flags,s->self,s->outer);
    if (*x->symbol->label) {fputs(",\"range\":",f);xlpQuote(f,x->symbol->label,0);}
    if (sample) fprintf(f,",\"samples\":%llu",s->samples);
    else {
        fprintf(f,",\"calls\":%llu,\"errors\":%llu,\"cuts\":%llu,\"sum\":%llu,"
            "\"mean\":%.4f,\"min\":%llu,\"max\":%llu,\"p50\":",s->calls,s->errors,s->cuts,s->sum,
            s->calls?(double)s->sum/s->calls:0.,s->min,s->max);
        xlpMetric(f,s,50);fputs(",\"p95\":",f);xlpMetric(f,s,95);fputs(",\"p99\":",f);xlpMetric(f,s,99);
    }
    if (diff) {
        fprintf(f,",\"status\":\"%s\",\"baseline\":%.4f,\"current\":%.4f,\"delta\":%.4f,\"percent\":",
            !xpUsed(x->now)?"removed":!xpUsed(x->before)?"added":"paired",
            x->baseline,x->current,x->current-x->baseline);
        if (x->baseline>0) fprintf(f,"%.4f",100*(x->current/x->baseline-1));
        else fputs("null",f);
        if (!sample) fprintf(f,",\"previousCalls\":%llu,\"previousMean\":%.4f",
            x->before?x->before->stats.calls:0,xpValue(NULL,x->before,XP_CALL));
    }
    fputc('}',f);
}
static void xlpJson(FILE* f,const XpReport* r,const XpReport* b,XpRow* rows,size_t n,int per,unsigned thread,int html)
{
    if (html) fputs(xlpHtmlStart,f);
    fprintf(f,"{\"version\":1,\"method\":\"%s\",\"platform\":",r->method);
    xlpQuote(f,r->platform,0);fputs(",\"configuration\":",f);xlpQuote(f,r->configuration,0);
    fprintf(f,",\"sampleHz\":%.3f,\"maxEvents\":%llu,",r->elapsed?1e9*r->ticks/r->elapsed:0.,xpNumber(xpField(r->header,"maxEvents")));
    fputs("\"build\":",f);xlpQuote(f,r->build,0);fputs(",\"unit\":",f);xlpQuote(f,r->unit,0);
    fprintf(f,",\"complete\":%d,\"started\":%d,\"jit\":%d,\"filtered\":%d,\"subtree\":%d,\"preview\":%d,"
        "\"elapsedNs\":%llu,\"totalSelf\":%llu,\"threads\":%u,\"frames\":%llu,\"frameTimeNs\":%llu,"
        "\"events\":%zu,\"dropped\":%llu,\"unknown\":%llu,\"unavailable\":%llu,\"rejected\":%llu,"
        "\"diff\":%d,\"comparable\":%d,\"per\":\"%s\",\"functions\":[",
        r->complete,r->started,r->jit,r->filtered,r->subtree,r->preview,r->elapsed,r->total,r->threads,
        r->frames,r->frameTime,r->eventCount,r->dropped,r->unknown,r->unavailable,r->rejected,
        !!b,!b || (xpCompatible(r,b) && !r->dropped && !b->dropped && !r->rejected && !b->rejected &&
            !r->unavailable && !b->unavailable),per==XP_FRAME?"frame":per==XP_CALL?"call":"run");
    for (size_t i=0;i<n;++i) {
        if (i) fputc(',',f);
        xlpJsonRow(f,rows+i,r->sample,!!b);
    }
    fputc(']',f);
    if (html) {
        fputs(",\"paths\":[",f);
        int sep=0;
        for (size_t i=0;i<r->pathCount;++i) {
            const XpPath* p=r->paths+i;
            if (thread && p->thread!=thread) continue;
            fprintf(f,"%s[%u,%u,%u,%u,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu]",sep++?",":"",
                p->thread,p->id,p->parent,p->symbol,p->weight,p->stats.self,p->stats.calls,
                p->stats.samples,p->stats.outer,p->stats.sum,p->stats.max,p->stats.cuts);
        }
        fputs("],\"timeline\":[",f);xlpEvents(f,r,thread,0);fputc(']',f);
    }
    fputs("}\n",f);
    if (html) fputs(xlpHtmlEnd,f);
}

static void xlpTable(FILE* f,const XpReport* r,const XpReport* b,XpRow* rows,size_t n,int per,int csv)
{
    const char* unit=r->sample?r->unit:"ms";
    double scale=r->sample?1.:1e6;
    if (!csv) {
        fprintf(f,"%s / %s / %s  %s  %.3f ms  %u threads  %llu frames  %zu events  %s\n",
            r->platform,r->configuration,r->jit?"JIT":"AOT",r->method,r->elapsed/1e6,r->threads,r->frames,
            r->eventCount,r->preview?"preview":!r->complete?"INCOMPLETE":!r->started?"NOT STARTED":"complete");
        if (r->filtered) fputs("Self includes unobserved callees. Parent = nearest visible ancestor.\n",f);
        if (b) fprintf(f,"Baseline      Current       Change (%s/%s)    %%      Function\n",
            unit,per==XP_CALL?"call":per==XP_FRAME?"frame":"run");
        else if (r->sample) fprintf(f,"   Self %%    Total %%   Samples   Self (%s)   Function\n",r->unit);
        else fputs("  Self ms   Total ms   Self %     Calls    Mean us     Max us   Function\n",f);
    } else {
        fputs("function,file,line,unit,self,total,",f);
        fputs(r->sample?"samples":"calls,sum,min,max,errors,cuts,mean,p50,p95,p99",f);
        if (b) fputs(",baseline,current,delta,percent,status",f);
        fputc('\n',f);
    }
    for (size_t i=0;i<n;++i) {
        const XpRow* x=rows+i;
        XpStats empty={0};
        const XpStats* s=x->now?&x->now->stats:&empty;
        double pct=r->total?100./r->total:0;
        if (csv) {
            xlpQuote(f,x->symbol->name,1);fputc(',',f);xlpQuote(f,x->symbol->file,1);
            fprintf(f,",%u,%s,%llu,%llu,",x->symbol->line,r->unit,s->self,s->outer);
            if (r->sample) fprintf(f,"%llu",s->samples);
            else {
                fprintf(f,"%llu,%llu,%llu,%llu,%llu,%llu,%.3f,",s->calls,s->sum,s->min,s->max,s->errors,
                    s->cuts,xpValue(NULL,x->now,XP_CALL));
                xlpMetric(f,s,50);fputc(',',f);xlpMetric(f,s,95);fputc(',',f);xlpMetric(f,s,99);
            }
            if (b) {
                fprintf(f,",%.3f,%.3f,%+.3f,",x->baseline,x->current,x->current-x->baseline);
                if (x->baseline) fprintf(f,"%+.3f",100*(x->current/x->baseline-1));
                fprintf(f,",%s",!xpUsed(x->now)?"removed":!xpUsed(x->before)?"added":"paired");
            }
            fputc('\n',f);
            continue;
        }
        if (b) {
            fprintf(f,"%12.4f %12.4f %+12.4f ",x->baseline/scale,x->current/scale,(x->current-x->baseline)/scale);
            if (!xpUsed(x->now)) fputs("  removed",f);
            else if (!xpUsed(x->before)) fputs("    added",f);
            else if (x->baseline) fprintf(f,"%+8.1f%%",100*(x->current/x->baseline-1));
            else fputs("        -",f);
        } else if (r->sample) fprintf(f,"%9.2f %10.2f %9llu %15llu",s->self*pct,s->outer*pct,s->samples,s->self);
        else fprintf(f,"%9.3f %10.3f %8.2f %9llu %10.3f %10.3f",
            s->self/scale,s->outer/scale,s->self*pct,s->calls,xpValue(NULL,x->now,XP_CALL)/1000.,s->max/1000.);
        fprintf(f,"   %s (%s:%u)",x->symbol->name,x->symbol->file,x->symbol->line);
        if (s->cuts || s->errors) fprintf(f," [cuts=%llu, errors=%llu]",s->cuts,s->errors);
        fputc('\n',f);
    }
}

static int xlpReport(int argc,char** argv)
{
    int diff=!strcmp(argv[2],"diff"),sort=diff?XP_DELTA:XP_SELF,per=XP_WHOLE;
    int top=0,rc=2,threshold=-1;
    unsigned thread=0;
    const char *format="text",*out=NULL;
    XpReport r={0},base={0},*b=diff?&base:NULL;
    XpRow* rows=NULL;
    size_t count=0;
    if (argc<4+diff) goto bad;
    for (int i=4+diff;i<argc;i+=2) {
        if (i+1>=argc) goto bad;
        const char *a=argv[i],*v=argv[i+1];
        if (!strcmp(a,"--out")) out=v;
        else if (!strcmp(a,"--format")) format=v;
        else if (!strcmp(a,"--thread")) {int n=xlpPositive(v,0); if (n<=0 || n>128) goto bad;thread=n;}
        else if (!strcmp(a,"--top")) {if ((top=xlpPositive(v,0))<=0) goto bad;}
        else if (!strcmp(a,"--fail-percent") && diff) {if ((threshold=xlpPositive(v,0))<0) goto bad;}
        else if (!strcmp(a,"--per") && diff) {
            if (!strcmp(v,"call")) per=XP_CALL;
            else if (!strcmp(v,"frame")) per=XP_FRAME;
            else goto bad;
        } else if (!strcmp(a,"--sort")) {
            if (!strcmp(v,"self")) sort=XP_SELF;
            else if (!strcmp(v,"total")) sort=XP_OUTER;
            else if (!strcmp(v,"calls") || !strcmp(v,"samples")) sort=XP_CALLS;
            else if (!strcmp(v,"max")) sort=XP_MAX;
            else if (!strcmp(v,"mean")) sort=XP_AVG;
            else if (!strcmp(v,"p95")) sort=XP_P95;
            else if (diff && !strcmp(v,"delta")) sort=XP_DELTA;
            else goto bad;
        } else goto bad;
    }
    if (!xpRead(&r,argv[3+diff]) || (diff && !xpRead(b,argv[3]))) {
        fprintf(stderr,"%s\n",r.error[0]?r.error:base.error);goto done;
    }
    if (thread) {
        if (thread>r.threads || (b && thread>b->threads)) goto bad;
        xpAggregate(&r,thread); if (b) xpAggregate(b,thread);
    }
    if (r.sample) fprintf(stderr,"CPU sample weight: %s. Unknown %llu (%.2f%%). Interval %llu ms, %.1f Hz observed.\n",r.unit,
        r.unknown,r.unknown?100.*r.unknown/(r.unknown+r.total):0.,xpNumber(xpField(r.header,"intervalMs")),r.elapsed?1e9*r.ticks/r.elapsed:0.);
    if (!r.complete || r.dropped || r.unavailable || r.rejected) fprintf(stderr,
        "Warning: complete=%d dropped=%llu unavailable=%llu rejected=%llu\n",r.complete,r.dropped,r.unavailable,r.rejected);
    if (diff && (strcmp(b->unit,r.unit) || b->sample!=r.sample)) {
        fprintf(stderr,"Cannot compare different measurement units.\n");goto done;
    }
    if (diff && (!xpCompatible(&r,b) || r.dropped || b->dropped || r.unavailable || b->unavailable || r.rejected || b->rejected)) {
        fprintf(stderr,"Warning: incompatible build/coverage or incomplete data. Treat as a reference only.\n");
        if (threshold>=0) goto done;
    }
    if ((per==XP_CALL && r.sample) || (per==XP_FRAME && (!r.frames || !base.frames || r.dropped || base.dropped))) {
        fprintf(stderr,"Normalization requires complete calls or frame intervals in both inputs.\n");goto done;
    }
    int html=!strcmp(format,"html"),perf=!strcmp(format,"perfetto"),speed=!strcmp(format,"speedscope");
    if (!html && !perf && !speed && strcmp(format,"text") && strcmp(format,"json") && strcmp(format,"csv")) goto bad;
    if ((perf && !r.trace) || (speed && !r.pathCount) || (diff && (perf || speed)) || (top && (html || perf || speed)) ||
        (r.sample && (sort==XP_AVG || sort==XP_P95 || sort==XP_MAX))) goto bad;
    rows=xpRows(&r,b,sort,per,&count);
    if (!rows) goto done;
    FILE* f=xlpOpenExport(out);
    if (!f) {fprintf(stderr,"Cannot create output. Choose a new path.\n");goto done;}
    size_t n=top && (size_t)top<count?(size_t)top:count;
    int exported=1;
    if (perf) xlpEvents(f,&r,thread,1);
    else if (speed) exported=xlpSpeedscope(f,&r,thread);
    else if (html || !strcmp(format,"json")) xlpJson(f,&r,b,rows,n,per,thread,html);
    else xlpTable(f,&r,b,rows,n,per,!strcmp(format,"csv"));
    int failed=!exported || ferror(f);
    if (out && fclose(f)) failed=1;
    if (failed) {if (out) xrtFileDelete(out);goto done;}
    rc=0;
    if (threshold>=0) for (size_t i=0;i<count;++i) if (rows[i].baseline>0 &&
        rows[i].current>rows[i].baseline*(1.+threshold/100.)) {rc=3;break;}
    goto done;
bad:
    fprintf(stderr,"Invalid report options or unavailable metric. See xl profile --help.\n");
done:
    free(rows);xpClear(&r);xpClear(&base);return rc;
}
