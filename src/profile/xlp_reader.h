#ifndef XLP_READER_H
#define XLP_READER_H
/* Shared by the CLI and IDE. Parse immutable line records, not native
 * structs or addresses. A torn last block is never a complete capture. */
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

typedef unsigned long long XpU64;
typedef struct {
    XpU64 calls,sum,self,outer,min,max,errors,cuts,samples;
    XpU64* hist;
} XpStats;
typedef struct {
    unsigned id,line,column,flags;
    const char *file,*name,*hash,*label;
    xvalue* record;
    XpStats stats;
} XpSymbol;
typedef struct {
    unsigned thread,id,parent,symbol;
    XpStats stats;
    XpU64 weight;
} XpPath;
typedef struct {
    unsigned thread,symbol,task,caller,kind,result,cut;
    XpU64 serial,parent,start,elapsed,self,created;
} XpEvent;
typedef struct {
    xvalue* header;
    const char *method,*platform,*unit,*configuration,*build;
    int sample,trace,jit,filtered,subtree,complete,started,preview;
    XpU64 elapsed,dropped,unknown,unavailable,rejected,total,frames,frameTime;
    XpSymbol** symbols;
    size_t capacity,count;
    XpPath* paths;
    size_t pathCount,pathCapacity;
    XpEvent* events;
    size_t eventCount,eventCapacity;
    unsigned threads,ticks;
    XpU64 tids[129];
    char error[192];
} XpReport;
static xstrview xpStringView(const char* s) {return (xstrview){s,strlen(s)};}
static const char* xpString(const xvalue* v)
{
    xstrview s={0};
    return v && xrtValueGetString(v,&s) && s.Data && !memchr(s.Data,0,s.Size)?s.Data:"";
}
static XpU64 xpNumber(const xvalue* v)
{
    int64 n=0;
    return v && xrtValueGetInt(v,&n) && n>=0?(XpU64)n:0;
}
static xvalue* xpField(const xvalue* o,const char* k) { return xrtValueObjectGet(o,xpStringView(k)); }
static xvalue* xpAt(const xvalue* a,size_t i) { return xrtValueArrayGet(a,i); }
static XpU64 xpNumAt(const xvalue* a,size_t i) {return xpNumber(xpAt(a,i));}
static XpSymbol* xpSymbol(const XpReport* r,XpU64 id)
{
    return id<r->capacity?r->symbols[id]:NULL;
}
static int xpGrow(void** mem,size_t* capacity,size_t needed,size_t bytes,size_t limit)
{
    if (needed>limit) return 0;
    if (needed<=*capacity) return 1;
    size_t n=*capacity?*capacity*2:64;
    if (n<needed) n=needed;
    if (n>limit) n=limit;
    void* p=realloc(*mem,n*bytes);
    if (!p) return 0;
    memset((char*)p+*capacity*bytes,0,(n-*capacity)*bytes);
    *mem=p; *capacity=n;
    return 1;
}
static void xpClear(XpReport* r)
{
    for (size_t i=0;i<r->capacity;++i) if (r->symbols[i]) {
        xrtValueRelease(r->symbols[i]->record);
        free(r->symbols[i]->stats.hist);
        free(r->symbols[i]);
    }
    for (size_t i=0;i<r->pathCount;++i) free(r->paths[i].stats.hist);
    free(r->symbols);free(r->paths);free(r->events);
    xrtValueRelease(r->header);
    memset(r,0,sizeof(*r));
}
static void xpMerge(XpStats* d,const XpStats* s)
{
    if (s->calls && (!d->calls || s->min<d->min)) d->min=s->min;
    if (s->max>d->max) d->max=s->max;
    d->calls+=s->calls;d->sum+=s->sum;d->self+=s->self;d->outer+=s->outer;
    d->errors+=s->errors;d->cuts+=s->cuts;d->samples+=s->samples;
    if (s->hist) {
        if (!d->hist) d->hist=(XpU64*)calloc(256,sizeof(XpU64));
        if (d->hist) for (int i=0;i<256;++i) d->hist[i]+=s->hist[i];
    }
}
static XpU64 xpQuantile(const XpStats* d,unsigned percent)
{
    if (!d->hist || !d->calls || d->calls<(100/(100-percent))) return 0;
    XpU64 count=0,want=(d->calls*percent+99)/100;
    for (unsigned i=0;i<256;++i) {
        count+=d->hist[i];
        if (count>=want) {
            unsigned shift=i<16?0:(i/8-1);
            XpU64 end=((XpU64)(i-8*shift+1)<<shift)-1;
            if (i==255 || end>d->max) end=d->max;
            return end;
        }
    }
    return 0;
}
static int xpEventOrder(const void* a,const void* b)
{
    const XpEvent *x=(const XpEvent*)a,*y=(const XpEvent*)b;
    if (x->start!=y->start) return x->start<y->start?-1:1;
    if (x->thread!=y->thread) return x->thread<y->thread?-1:1;
    return (x->serial>y->serial)-(x->serial<y->serial);
}
static void xpAggregate(XpReport* r,unsigned thread)
{
    r->total=r->frameTime=r->frames=0;
    for (size_t i=0;i<r->capacity;++i) if (r->symbols[i]) {
        XpStats* s=&r->symbols[i]->stats;
        free(s->hist);memset(s,0,sizeof(*s));
    }
    for (size_t i=r->pathCount;i>0;--i) r->paths[i-1].weight=0;
    for (size_t i=r->pathCount;i>0;--i) {
        XpPath* p=&r->paths[i-1];
        if (thread && thread!=p->thread) continue;
        xpMerge(&r->symbols[p->symbol]->stats,&p->stats);
        r->total+=p->stats.self;
        p->weight+=p->stats.self;
        if (p->parent) r->paths[p->parent-1].weight+=p->weight;
    }
    for (size_t i=0;i<r->eventCount;++i) {
        const XpEvent* e=r->events+i;
        if (thread && thread!=e->thread) continue;
        XpSymbol* s=r->symbols[e->symbol];
        if ((s->flags&4) && !e->cut) {++r->frames;r->frameTime+=e->elapsed;}
        if (!r->complete && !r->pathCount) {
            XpStats part={.calls=!e->cut,.cuts=e->cut,.sum=e->cut?0:e->elapsed,
                .outer=e->elapsed,.min=e->elapsed,.max=e->cut?0:e->elapsed,.self=e->self};
            xpMerge(&s->stats,&part);
            r->total+=e->self;
        }
    }
}

/* The trace hot section is an integer tuple. Decode directly to avoid
 * allocating millions of transient JSON array nodes in a large capture. */
static int xpEventLine(XpReport* r,const char* p,const char* end)
{
    XpU64 v[13]={0};
    for (size_t i=0;i<13;++i) {
        if (p==end || *p++!=',' || p==end || *p<'0' || *p>'9') return 0;
        while (p<end && *p>='0' && *p<='9') {
            if (v[i]>900719925474099ULL) return 0;
            v[i]=v[i]*10+(unsigned)(*p++-'0');
        }
    }
    if (end-p!=1 || *p!=']' || !v[0] || v[0]>128 || !xpSymbol(r,v[3]) ||
        v[6]>v[5] || v[2]>=v[1] || v[9]>2 || v[10]>2 || v[11]>1) return 0;
    if (!xpGrow((void**)&r->events,&r->eventCapacity,r->eventCount+1,sizeof(XpEvent),5000000)) return 0;
    XpEvent* e=&r->events[r->eventCount++];
    e->thread=(unsigned)v[0];e->serial=v[1];e->parent=v[2];e->symbol=(unsigned)v[3];
    e->start=v[4];e->elapsed=v[5];e->self=v[6];e->task=(unsigned)v[7];e->caller=(unsigned)v[8];
    e->kind=(unsigned)v[9];e->result=(unsigned)v[10];e->cut=(unsigned)v[11];e->created=v[12];
    return 1;
}

static int xpRow(XpReport* r,xvalue* a,size_t* offset)
{
    if (!r->header) {
        if (xrtValueType(a)!=XVALUE_OBJECT || strcmp(xpString(xpField(a,"format")),"xlprof") ||
            xpNumber(xpField(a,"version"))!=1) return 0;
        r->header=xrtValueRetain(a);
        r->method=xpString(xpField(a,"method"));r->unit=xpString(xpField(a,"unit"));
        r->platform=xpString(xpField(a,"platform"));r->configuration=xpString(xpField(a,"configuration"));
        r->build=xpString(xpField(a,"build"));
        r->sample=!strcmp(r->method,"sample"); r->trace=!strcmp(r->method,"trace");
        r->jit=!!xpNumber(xpField(a,"jit"));r->filtered=!!xpNumber(xpField(a,"filtered"));
        r->subtree=!!xpNumber(xpField(a,"subtree"));r->preview=!!xpNumber(xpField(a,"preview"));
        if (r->sample) return !strcmp(r->unit,"cycles") || !strcmp(r->unit,"cpu-ns");
        return !strcmp(r->unit,"ns") && (r->trace || !strcmp(r->method,"timing"));
    }
    if (xrtValueType(a)!=XVALUE_ARRAY || !xrtValueCount(a)) return 0;
    const char* key=xpString(xpAt(a,0));
    size_t n=xrtValueCount(a);
    if (!strcmp(key,"s") && (n==8 || n==9)) {
        size_t id=(size_t)xpNumAt(a,1);
        if (!id || id>1000000 || xpSymbol(r,id) ||
            !xpGrow((void**)&r->symbols,&r->capacity,id+1,sizeof(XpSymbol*),1000001)) return 0;
        XpSymbol* s=(XpSymbol*)calloc(1,sizeof(*s));
        if (!s) return 0;
        r->symbols[id]=s; ++r->count;
        s->record=xrtValueRetain(a);
        s->id=(unsigned)id;s->name=xpString(xpAt(a,2));s->file=xpString(xpAt(a,3));
        s->line=(unsigned)xpNumAt(a,4);s->column=(unsigned)xpNumAt(a,5);
        s->flags=(unsigned)xpNumAt(a,6);s->hash=xpString(xpAt(a,7));s->label=n==9?xpString(xpAt(a,8)):"";
        return *s->name && *s->file;
    }
    if (!strcmp(key,"begin") && n==2 && !r->started) {r->started=1;return 1;}
    if (!strcmp(key,"thread") && n==5) {
        if (r->threads>=128 || xpNumAt(a,1)!=r->threads+1) return 0;
        r->tids[++r->threads]=xpNumAt(a,2);*offset=r->pathCount;
        return 1;
    }
    if (!strcmp(key,"p") && n==15) {
        for (size_t i=1;i<=13;++i) {
            int64 value;
            if (!xrtValueGetInt(xpAt(a,i),&value) || value<0) return 0;
        }
        XpU64 id=xpNumAt(a,2),parent=xpNumAt(a,3),sid=xpNumAt(a,4);
        if (!r->threads || xpNumAt(a,1)!=r->threads || id!=r->pathCount+1-*offset ||
            parent>=id || !xpSymbol(r,sid) || !xpGrow((void**)&r->paths,&r->pathCapacity,r->pathCount+1,
                sizeof(XpPath),2097152)) return 0;
        XpPath* p=&r->paths[r->pathCount++];
        p->thread=r->threads;p->id=(unsigned)r->pathCount;p->symbol=(unsigned)sid;
        p->parent=parent?(unsigned)(*offset+parent):0;
        XpStats* v=&p->stats;
        v->calls=xpNumAt(a,5);v->sum=xpNumAt(a,6);v->self=xpNumAt(a,7);v->outer=xpNumAt(a,8);
        v->min=xpNumAt(a,9);v->max=xpNumAt(a,10);v->errors=xpNumAt(a,11);v->cuts=xpNumAt(a,12);v->samples=xpNumAt(a,13);
        xvalue* h=xpAt(a,14);
        if (!h || xrtValueType(h)!=XVALUE_ARRAY || xrtValueCount(h)>512 || xrtValueCount(h)%2) return 0;
        if (xrtValueCount(h)) {
            v->hist=(XpU64*)calloc(256,sizeof(XpU64));
            if (!v->hist) return 0;
            for (size_t i=0;i<xrtValueCount(h);i+=2) {
                XpU64 b=xpNumAt(h,i);
                if (b>=256) return 0;
                v->hist[b]=xpNumAt(h,i+1);
            }
        }
        return 1;
    }
    if (!strcmp(key,"quality") && n==4) {r->ticks=(unsigned)xpNumAt(a,1);return 1;}
    if (!strcmp(key,"end") && n==7) {
        if (xpNumAt(a,3)!=r->eventCount) return 0;
        for (size_t i=0;i<r->eventCount;++i) if (r->events[i].thread>r->threads) return 0;
        r->elapsed=xpNumAt(a,1);r->dropped=xpNumAt(a,2);r->unknown=xpNumAt(a,4);
        r->unavailable=xpNumAt(a,5);r->rejected=xpNumAt(a,6);r->complete=1;return 1;
    }
    return 0;
}
static int xpRead(XpReport* r,const char* path)
{
    size_t n=0,offset=0,line=0;
    bytes raw=xrtFileReadAllLimit(path,512u*1024u*1024u,&n);
    int ok=raw!=NULL;
    for (size_t at=0;ok && at<n;) {
        const char* p=(const char*)raw+at;
        const char* end=memchr(p,'\n',n-at);
        ++line;
        if (!end) { if (r->complete) ok=0; break; }
        at+=(size_t)(end-p)+1;
        if (end>p && end[-1]=='\r') --end;
        if (p==end) continue;
        if (end-p>1024*1024 || r->complete) {ok=0;break;}
        if (r->header && end-p>=5 && !memcmp(p,"[\"e\"",4)) ok=xpEventLine(r,p+4,end);
        else {
            xvalue* row=xrtJsonParse((xstrview){p,(size_t)(end-p)});
            ok=row && xpRow(r,row,&offset);
            xrtValueRelease(row);
        }
    }
    xrtFree(raw);
    if (!ok || !r->header || !r->count) {
        xpClear(r);
        snprintf(r->error,sizeof(r->error),"Unreadable or invalid xlprof v1 record at line %lu",(unsigned long)line);
        return 0;
    }
    if (r->eventCount) qsort(r->events,r->eventCount,sizeof(*r->events),xpEventOrder);
    xpAggregate(r,0);
    return 1;
}
#endif
