#ifndef XL6_PROFILE_TARGET_H
#define XL6_PROFILE_TARGET_H
#include <__xl_runtime/xl6_profile_platform.h>

/* Per-thread call trees. Path IDs are never reused. A saturated tree drops
 * descendants explicitly, retaining their time in the nearest visible node. */
#define XPR_THREADS 128
#define XPR_DEPTH 512
#define XPR_BUCKETS 1024
#define XPR_RING 4096
#define XPR_BINS 256
#define XPR_PAGE 128
#define XPR_PAGES 128
typedef struct {
    unsigned id,parent,linked;
    xpr_u64 created;
} xpr_task;
typedef struct xpr_path {
    struct xpr_path *next,*parent;
    unsigned index,id,recursive;
    xpr_u64 calls,total,self,outer,minimum,maximum,errors,cuts,samples;
    unsigned* hist;
} xpr_path;
typedef struct {
    xpr_path* path;
    xpr_u64 start,child,serial;
    xpr_task task;
    unsigned kind;
} xpr_active;
typedef struct {
    xpr_u64 serial,parent,start,elapsed,self;
    xpr_task task;
    unsigned id,kind,result,cut;
} xpr_event;
/* A sampling producer is the only writer of its stack. Publish one
 * generation/depth word after a push or a pop. A reader retries if a slot
 * could have been recycled. TCC targets here are x86-64, where aligned
 * volatile loads/stores are atomic and load/load and store/store ordered.
 * Native builds additionally need compiler acquire/release barriers. */
#if defined(__TINYC__) && (defined(__x86_64__) || defined(_WIN64))
#define XPR_LOAD(p) (*(volatile xpr_u64*)(p))
#define XPR_STORE(p,v) (*(volatile xpr_u64*)(p)=(v))
#else
#define XPR_LOAD(p) __atomic_load_n((p),__ATOMIC_ACQUIRE)
#define XPR_STORE(p,v) __atomic_store_n((p),(v),__ATOMIC_RELEASE)
#endif
typedef struct {
    xpr_mutex mutex;
    xpr_u64 published,shadow[XPR_DEPTH],overflows;
    unsigned index,depth,used,head,tail;
    int armed;
    xpr_cpu cpu;
    int cpuReady;
    xpr_u64 tid,baseline,serial,dropped,unknown;
    xpr_path* paths[XPR_BUCKETS];
    xpr_path* pages[XPR_PAGES];
    xpr_active stack[XPR_DEPTH];
    xpr_event* events;
} xpr_thread;
typedef struct { xpr_thread* t; unsigned depth; } xpr_scope;

static FILE* xpr_fp;
static xpr_mutex xpr_registry;
static int xpr_ready,xpr_running,xpr_quit,xpr_done;
static unsigned xpr_ticks,xpr_threads,xpr_next_task,xpr_written,xpr_rejected,xpr_unavailable;
static xpr_thread* xpr_list[XPR_THREADS];
static const xpr_symbol* xpr_meta[XPR_COUNT];
static xpr_u64 xpr_sealed,xpr_shutdown,xpr_origin,xpr_begin,xpr_end,xpr_limit,xpr_lost,xpr_unknown;
static char* xpr_control;

static void xpr_quote(const char* p)
{
    fputc('"',xpr_fp);
    for (;p && *p;++p) {
        unsigned char c=*p;
        if (c<32) fprintf(xpr_fp,"\\u%04x",(unsigned)c);
        else { if (c=='"' || c=='\\') fputc('\\',xpr_fp); fputc(c,xpr_fp); }
    }
    fputc('"',xpr_fp);
}

static xpr_thread* xpr_register(void)
{
    xpr_lock(&xpr_registry);
    xpr_thread* t=NULL;
    if (!xpr_done && xpr_threads<XPR_THREADS) {
        t=(xpr_thread*)calloc(1,sizeof(*t));
        if (t && XPR_METHOD==1) t->events=(xpr_event*)calloc(XPR_RING,sizeof(xpr_event));
        if (!t || (XPR_METHOD==1 && !t->events) || !xpr_set(t)) {
            if (t) { free(t->events); free(t); t=NULL; }
        } else {
            xpr_mutex_init(&t->mutex);
            t->tid=xpr_thread_id();
            t->armed=1;
            if (XPR_METHOD==2) {
                t->cpuReady=xpr_cpu_open(&t->cpu) && xpr_cpu_read(t->cpu,&t->baseline);
                if (!t->cpuReady) ++xpr_unavailable;
            }
            xpr_list[xpr_threads++]=t;
            t->index=xpr_threads;
        }
    }
    if (!t && !xpr_done) ++xpr_rejected;
    xpr_unlock(&xpr_registry);
    return t;
}

static xpr_path* xpr_intern(xpr_thread* t,xpr_path* parent,unsigned id)
{
    unsigned bucket=(id*2654435761u+(parent?parent->index*37:0))%XPR_BUCKETS;
    xpr_path* node;
    for (node=t->paths[bucket];node;node=node->next)
        if (node->parent==parent && node->id==id) return node;
    unsigned page=t->used/XPR_PAGE;
    if (page>=XPR_PAGES) return NULL;
    if (!t->pages[page]) {
        t->pages[page]=(xpr_path*)calloc(XPR_PAGE,sizeof(xpr_path));
        if (!t->pages[page]) return NULL;
    }
    node=t->pages[page]+t->used%XPR_PAGE;
    node->id=id; node->parent=parent; node->index=++t->used;
    for (xpr_path* p=parent;p;p=p->parent) if (p->id==id) {node->recursive=1;break;}
    node->next=t->paths[bucket]; t->paths[bucket]=node;
    return node;
}

/* A task identity follows a continuation across worker threads. Its creation
 * time is carried separately and never charged as synchronous execution. */
static xpr_task xpr_capture(void)
{
    xpr_task job={0};
    if (!xpr_ready || XPR_LOAD(&xpr_sealed)) return job;
    XPR_SAVE;
    xpr_thread* t=(xpr_thread*)xpr_get();
    xpr_lock(&xpr_registry);
    job.id=++xpr_next_task;
    job.created=xpr_clock();
    xpr_unlock(&xpr_registry);
    if (t) {
        xpr_lock(&t->mutex);
        if (t->depth) {
            job.parent=t->stack[t->depth-1].task.id;
            job.linked=XPR_FOLLOW;
        }
        xpr_unlock(&t->mutex);
    }
    XPR_RESTORE;
    return job;
}

#if XPR_METHOD==2
/* No clock, maps, heap operations or locks on a steady-state sampled call.
 * The collector alone interns observed stacks. Preserve the host error slots
 * on first registration and GetLastError across TlsGetValue. */
static xpr_scope xpr_resume(unsigned id,const xpr_task* job,unsigned kind)
{
    xpr_scope s={0};
    if (!xpr_ready || XPR_LOAD(&xpr_sealed)) return s;
#ifdef _WIN32
    DWORD previous=GetLastError();
#endif
    xpr_thread* t=(xpr_thread*)xpr_get();
    int root=(xpr_meta[id]->flags&21) || (job && job->linked);
    if (!t && root) {
        int saved=errno;
        t=xpr_register();
        errno=saved;
    }
#ifdef _WIN32
    SetLastError(previous);
#endif
    if (!t || (!root && !t->depth)) return s;
    if (t->depth==XPR_DEPTH) {
        XPR_STORE(&t->overflows,XPR_LOAD(&t->overflows)+1);
        return s;
    }
    unsigned depth=t->depth;
    t->stack[depth].task.id=job?job->id:depth?t->stack[depth-1].task.id:0;
    XPR_STORE(&t->shadow[depth],id);
    s.t=t;s.depth=++t->depth;
    XPR_STORE(&t->published,(++t->serial<<10)|t->depth);
    return s;
}
#else
static xpr_scope xpr_resume(unsigned id,const xpr_task* job,unsigned kind)
{
    xpr_scope s={0};
    if (!xpr_ready || XPR_LOAD(&xpr_sealed)) return s;
    XPR_SAVE;
    xpr_thread* t=(xpr_thread*)xpr_get();
    int root=(xpr_meta[id]->flags&21) || (job && job->linked);
    if (!t && root) t=xpr_register();
    if (t) {
        xpr_lock(&t->mutex);
        if (t->armed && (t->depth || root)) {
            xpr_active* parent=t->depth?&t->stack[t->depth-1]:NULL;
            xpr_path* path=t->depth<XPR_DEPTH?xpr_intern(t,parent?parent->path:NULL,id):NULL;
            if (path) {
                xpr_active* f=&t->stack[t->depth++];
                f->path=path; f->child=0; f->serial=++t->serial;
                f->kind=kind;
                if (job) f->task=*job;
                else if (parent) f->task=parent->task;
                else memset(&f->task,0,sizeof(f->task));
                s.t=t; s.depth=t->depth;
                if (XPR_METHOD!=2) f->start=xpr_clock();
            } else ++t->dropped;
        }
        xpr_unlock(&t->mutex);
    }
    XPR_RESTORE;
    return s;
}
#endif
static xpr_scope xpr_enter(unsigned id)
{
    return xpr_resume(id,NULL,0);
}

/* Eight sub-buckets per octave, starting at 1 ns. */
static unsigned xpr_bin(xpr_u64 value)
{
    unsigned n=0;
    while (value>=16 && n<XPR_BINS-16) { value>>=1; n+=8; }
    return value>=16?XPR_BINS-1:n+(unsigned)value;
}
static void xpr_pop(xpr_thread* t,xpr_u64 now,unsigned result,int forced)
{
    xpr_active* f=&t->stack[--t->depth];
    if (XPR_METHOD==2 || !xpr_begin || now<=xpr_begin) return;
    xpr_u64 start=f->start<xpr_begin?xpr_begin:f->start;
    xpr_u64 end=xpr_limit && now>xpr_limit?xpr_limit:now;
    if (end<start) return;
    unsigned cut=forced || start!=f->start || end!=now;
    xpr_u64 elapsed=end-start;
    xpr_u64 self=f->child>elapsed?0:elapsed-f->child;
    xpr_path* p=f->path;
    xpr_active* caller=t->depth?&t->stack[t->depth-1]:NULL;
    if (caller) caller->child+=elapsed;
    p->self+=self;
    if (!p->recursive) p->outer+=elapsed;
    if (cut) ++p->cuts;
    else {
        if (!p->calls || elapsed<p->minimum) p->minimum=elapsed;
        if (elapsed>p->maximum) p->maximum=elapsed;
        ++p->calls;
        p->total+=elapsed;
        if (result==1) ++p->errors;
        if (!p->hist && p->calls==1) p->hist=(unsigned*)calloc(XPR_BINS,sizeof(unsigned));
        if (p->hist) {
            unsigned bin=xpr_bin(elapsed);
            if (p->hist[bin]!=0xffffffffu) ++p->hist[bin];
        }
    }
    if (XPR_METHOD==1) {
        if (t->head-t->tail>=XPR_RING) { ++t->dropped; return; }
        xpr_event* e=t->events+(t->head++%XPR_RING);
        e->serial=f->serial; e->parent=caller?caller->serial:0;
        e->start=start-xpr_begin; e->elapsed=elapsed; e->self=self;
        e->id=p->id; e->task=f->task;
        e->kind=f->kind; e->result=result; e->cut=cut;
    }
}

static void xpr_leave(xpr_scope* s,unsigned result)
{
    xpr_thread* t=s->t;
    if (!t) return;
#if XPR_METHOD==2
    t->depth=s->depth-1;
    XPR_STORE(&t->published,(++t->serial<<10)|t->depth);
#else
    XPR_SAVE;
    xpr_u64 now=XPR_METHOD==2?0:xpr_clock();
    xpr_lock(&t->mutex);
    if (t->armed) {
        while (t->depth>s->depth) xpr_pop(t,now,0,1);
        if (t->depth==s->depth) xpr_pop(t,now,result,0);
    }
    xpr_unlock(&t->mutex);
    XPR_RESTORE;
#endif
}

#include <__xl_runtime/xl6_profile_writer.h>
#endif
