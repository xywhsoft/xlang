#ifndef XL6_DEBUG_TARGET_H
#define XL6_DEBUG_TARGET_H

/* Included only by debug code generation. Every frame is owned by the
 * generated activation; the transport never discloses target pointers. */
#include "xl6_debug_transport.h"
#define XLD_SITES (sizeof(xld_sites)/sizeof(xld_sites[0]))
typedef struct {
    const char *name,*type;
    unsigned symbol;
    int kind,scope,bound,line,scope_end,read_only;
    void* address;
    size_t size;
    unsigned char* persistent;
} xld_var;
typedef struct {
    unsigned id,kind,resumes,parent_count,parents[16],parent_task;
    unsigned long long caller;
} xld_task;
typedef struct xld_frame {
    struct xld_frame *next,*parent;
    unsigned long long thread;
    const char* name;
    unsigned site,depth;
    xld_task task;
    xld_var* vars;
    size_t count;
} xld_frame;

static xld_frame* xld_live;
static int xld_initialized,xld_pausing,xld_exceptions;
static unsigned char xld_breaks[XLD_SITES];
static unsigned long long xld_step_thread;
static unsigned xld_step_depth,xld_step_task,xld_step_caller_task,xld_next_task;
static unsigned long long xld_step_caller;
static char xld_step;
static char xld_attach_name[96];
static unsigned xld_poll_time;

static void xld_announce(void)
{
    xld_put("{\"event\":\"ready\",\"version\":1,\"pid\":"); xld_number(xld_pid());
#ifdef XLD_HASHES
    xld_put(",\"preprocessSha256\":"); xld_quote(xld_preprocess);
    xld_put(",\"hashes\":[");
    for (unsigned i=0;xld_hashes[i][0];++i) {
        if (i) xld_put(",");
        xld_put("[");xld_quote(xld_hashes[i][0]);xld_put(",");xld_quote(xld_hashes[i][1]);xld_put("]");
    }
    xld_put("]");
#endif
#ifdef XLD_VIRTUAL_SOURCE
    xld_put(",\"sourceName\":"); xld_quote(xld_source_name);
    xld_put(",\"sourceText\":"); xld_quote(xld_source_text);
#endif
    xld_put(",\"sites\":[");
    int comma=0;
    for (size_t i=1; i<XLD_SITES; ++i) {
        const xld_site* s=xld_sites+i;
        if (!s->file || !s->line) continue;
        if (comma++) xld_put(",");
        xld_put("["); xld_number(i); xld_put(","); xld_quote(s->file);
        xld_put(","); xld_number(s->line); xld_put(","); xld_number(s->column);
        xld_put(","); xld_quote(s->name); xld_put(","); xld_number(s->entry); xld_put("]");
    }
    xld_put("]"); xld_end();
}

static void xld_display(const xld_var* v)
{
    char b[96];
    unsigned long long bits=0;
    if (!v->bound) { xld_quote("<uninitialized>"); return; }
    if (!v->address || !v->kind) { xld_quote("<unavailable>"); return; }
    if (v->size<=sizeof(bits)) memcpy(&bits,v->address,v->size);
    switch (v->kind) {
    case 1: xld_quote(bits?"true":"false"); return;
    case 2:
        if (v->size==1) bits=(signed char)bits;
        else if (v->size==2) bits=(short)bits;
        else if (v->size==4) bits=(int)bits;
        snprintf(b,sizeof(b),"%lld",(long long)bits);
        break;
    case 3: snprintf(b,sizeof(b),"%llu",bits); break;
    case 4:
        if (v->size==sizeof(float)) {
            float x; memcpy(&x,v->address,sizeof(x)); snprintf(b,sizeof(b),"%.9g",(double)x);
        } else {
            double x; memcpy(&x,v->address,sizeof(x)); snprintf(b,sizeof(b),"%.17g",x);
        }
        break;
    case 5: {
        xlir_string x;
        if (v->size!=sizeof(x)) { xld_quote("<unavailable>"); return; }
        memcpy(&x,v->address,sizeof(x));
        size_t n=x.Data ? x.Size : 0;
        if (n>4096) {
            n=4096;
            while(n && ((unsigned char)x.Data[n]&192)==128) --n;
        }
        xld_string(x.Data,n); return;
    }
    default: xld_quote(bits?"<object>":"null"); return;
    }
    xld_quote(b);
}
#include "xl6_debug_values.h"
#include "xl6_debug_write.h"
static void xld_snapshot(const xld_frame* top,const char* reason,int exception)
{
    xld_put("{\"event\":\"stop\",\"reason\":"); xld_quote(reason);
    if (exception) {
        const xerror* error=xrtGetError();
        xld_put(",\"exception\":"); xld_number(exception);
        xld_put(",\"message\":"); xld_quote(error?xrtErrorMessage(error):"xlang error");
    }
    xld_put(",\"thread\":"); xld_number((long long)top->thread);
    xld_put(",\"task\":"); xld_number(top->task.id);
    xld_put(",\"taskKind\":"); xld_number(top->task.kind);
    xld_put(",\"resume\":"); xld_number(top->task.resumes);
    /* The gate stabilizes frame links, not native execution. Only the
     * stopping thread's values may be inspected. Report the other live
     * threads by identity and most recent xlang function only. */
    unsigned long long seen[128];
    unsigned listed=0;
    xld_put(",\"running\":[");
    for (const xld_frame* other=xld_live;other && listed<128;other=other->next) {
        if (other->thread==top->thread) continue;
        unsigned i=0;
        while (i<listed && seen[i]!=other->thread) ++i;
        if (i<listed) continue;
        if (listed) xld_put(",");
        seen[listed++]=other->thread;
        xld_put("{\"id\":"); xld_number((long long)other->thread);
        xld_put(",\"name\":"); xld_quote(other->name);
        xld_put("}");
    }
    xld_put("],\"frames\":[");
    unsigned frames=0,remaining=2048;
    const xld_frame* root=top;
    for (const xld_frame* f=top; f && frames<256; f=f->parent) {
        root=f;
        if (frames++) xld_put(",");
        xld_put("{\"name\":"); xld_quote(f->name);
        xld_put(",\"site\":"); xld_number(f->site);
        xld_put(",\"values\":[");
        int line=xld_sites[f->site].line,comma=0;
        for (size_t i=0; i<f->count && remaining; ++i) {
            const xld_var* v=f->vars+i;
            if (v->scope==0 && (line<v->line || (v->scope_end && line>v->scope_end))) continue;
            if (comma++) xld_put(",");
            --remaining;
            xld_put("{\"id\":"); xld_number(v->symbol);
            xld_put(",\"scope\":"); xld_number(v->scope);
            xld_put(",\"kind\":"); xld_number(v->kind);
            xld_put(",\"name\":"); xld_quote(v->name);
            xld_put(",\"type\":"); xld_quote(v->type);
            xld_put(",\"value\":"); xld_display(v);
            if (v->read_only) xld_put(",\"readOnly\":true");
            if (!v->bound) xld_put(",\"uninitialized\":true");
#ifdef XLD_OBJECTS
            if (v->bound && v->kind==6 && v->address && v->size==sizeof(xvalue*)) {
                const xvalue *value,*path[5];
                memcpy(&value,v->address,sizeof(value));
                xerror* prior=xrtTakeError();
                xld_children(value,path,0,&remaining);
                xrtClearError();
                if (prior) xrtSetErrorTake(prior);
            }
#endif
            xld_put("}");
        }
        xld_put("]}");
    }
    /* Historical async launch sites contain no dangling stack or Value
     * pointers. They cannot be edited and are marked as logical frames. */
    for (unsigned j=0;j<root->task.parent_count && frames<256;++j) {
        unsigned id=root->task.parents[j];
        if (!id || id>=XLD_SITES || !xld_sites[id].file) continue;
        ++frames;
        xld_put(",{\"name\":"); xld_quote(xld_sites[id].name);
        xld_put(",\"site\":"); xld_number(id);
        xld_put(",\"async\":true,\"values\":[]}");
    }
    xld_put("]"); xld_end();
}

/* Configuration and stopped state share the same pump. When running, polls
 * happen only at source boundaries. The controller can replace breakpoints
 * inside a BEGIN/END transaction, with no partially applied set. */
static void xld_pump(xld_frame* top,int wait)
{
    char cmd[1024];
    int updating=0;
    while (xld_command(cmd,sizeof(cmd),wait || updating)) {
        if (!strcmp(cmd,"begin")) {
            memset(xld_breaks,0,sizeof(xld_breaks)); updating=1;
        } else if (!strcmp(cmd,"end")) {
            updating=0;
        } else if (!strncmp(cmd,"break ",6)) {
            unsigned long n=strtoul(cmd+6,NULL,10);
            if (n && n<XLD_SITES) xld_breaks[n]=1;
        } else if (!strncmp(cmd,"exceptions ",11)) {
            xld_exceptions=atoi(cmd+11);
        } else if (!strcmp(cmd,"pause")) {
            xld_pausing=1;
        } else if (!strcmp(cmd,"detach")) {
            xld_disconnect(); return;
        } else if (!strcmp(cmd,"kill")) {
            xld_kill();
        } else if (wait && !strncmp(cmd,"go ",3)) {
            if (cmd[3]=='r') return;
            xld_step=cmd[3];
            xld_step_thread=top?top->thread:0;
            xld_step_depth=top?top->depth:0;
            xld_step_task=top?top->task.id:0;
            xld_step_caller=top?top->task.caller:0;
            xld_step_caller_task=top?top->task.parent_task:0;
            xld_pausing=0;
            return;
        } else if (wait && top && !strncmp(cmd,"set ",4)) {
            xld_snapshot(top,xld_edit(top,cmd+4)?"edited":"rejected",0);
        } else if (wait && top && !strcmp(cmd,"snapshot")) {
            xld_snapshot(top,"refresh",0);
        }
    }
}
static void xld_open_channel(const char* endpoint)
{
    if (!xld_connect(endpoint)) return;
    xld_connected=1;
    xld_step=0; xld_pausing=0; xld_exceptions=0;
    memset(xld_breaks,0,sizeof(xld_breaks));
    xld_announce();
    xld_pump(NULL,1);
}
static void xld_start(void)
{
    const char* endpoint=getenv("XLD_PIPE");
    xld_initialized=1;
    if (endpoint && *endpoint) { xld_open_channel(endpoint); return; }
    const char* token=getenv("XLD_ATTACH");
    if (!token || strlen(token)!=32 || strspn(token,"0123456789abcdef")!=32) return;
#ifdef _WIN32
    snprintf(xld_attach_name,sizeof(xld_attach_name),"\\\\.\\pipe\\xld-%s",token);
#else
    snprintf(xld_attach_name,sizeof(xld_attach_name),"/tmp/xld-%s/control",token);
#endif
    const char* wait=getenv("XLD_WAIT");
    unsigned start=xld_tick();
    do {
        xld_open_channel(xld_attach_name);
        if (xld_connected || !wait || strcmp(wait,"1")) break;
        xld_wait();
    } while ((unsigned)(xld_tick()-start)<60000u);
}
static void xld_check(xld_frame* f,unsigned id,int exception)
{
    if (!id || id>=XLD_SITES || !xld_sites[id].file) return;
    f->site=id;
    if (!xld_connected && *xld_attach_name) {
        unsigned now=xld_tick();
        if ((unsigned)(now-xld_poll_time)>=50u) {
            xld_poll_time=now;
            xld_open_channel(xld_attach_name);
        }
    }
    if (!xld_connected) return;
    xld_pump(f,0);
    const char* reason=NULL;
    if (exception) {
        if (exception & xld_exceptions) reason="exception";
    } else if (xld_breaks[id]) reason="breakpoint";
    else if (!xld_sites[id].entry) {
        if (xld_pausing) reason="pause";
        else if (xld_step=='e') reason="entry";
        else {
            int same=xld_step_task?f->task.id==xld_step_task:f->thread==xld_step_thread;
            int caller=xld_step_task && (xld_step_caller_task?f->task.id==xld_step_caller_task:
                (!f->task.id && f->thread==xld_step_caller));
            int child=f->task.id && (xld_step_task?f->task.parent_task==xld_step_task:
                f->task.caller==xld_step_thread);
            if ((xld_step=='i' && (same || child || f->thread==xld_step_thread)) ||
                (xld_step=='n' && ((same && f->depth<=xld_step_depth) || caller)) ||
                (xld_step=='o' && ((same && f->depth<xld_step_depth) || caller))) reason="step";
        }
    }
    if (!xld_connected || !reason) return;
    xld_snapshot(f,reason,exception);
    xld_pump(f,1);
}
static void xld_capture(xld_task* task,unsigned kind)
{
    memset(task,0,sizeof(*task));
    xld_lock();
    task->id=++xld_next_task;
    task->kind=kind;
    task->caller=xld_tid();
    const xld_frame* root=NULL;
    for (xld_frame* f=xld_live;f && task->parent_count<16;f=f->next) {
        if (f->thread!=task->caller) continue;
        if (!root) task->parent_task=f->task.id;
        if (f->site) task->parents[task->parent_count++]=f->site;
        root=f;
    }
    if (root) for (unsigned i=0;i<root->task.parent_count && task->parent_count<16;++i)
        task->parents[task->parent_count++]=root->task.parents[i];
    xld_unlock();
}
static void xld_enter(xld_frame* f,const char* name,unsigned entry,xld_var* vars,size_t count,xld_task* task)
{
    memset(f,0,sizeof(*f));
    xld_lock();
    if (!xld_initialized) xld_start();
    if (xld_connected || *xld_attach_name) {
        f->thread=xld_tid();
        f->parent=xld_live;
        while (f->parent && f->parent->thread!=f->thread) f->parent=f->parent->next;
        f->depth=f->parent?f->parent->depth+1:1;
        f->name=name; f->vars=vars; f->count=count;
        if (task) {
            f->task=*task;
            if (task->resumes++) entry=0;
            for (size_t j=0;j<count;++j)
                if (vars[j].persistent && *vars[j].persistent) vars[j].bound=1;
        }
        f->next=xld_live; xld_live=f;
        xld_check(f,entry,0);
    }
    xld_unlock();
}
static void xld_bound(xld_frame* f,unsigned symbol)
{
    for (size_t i=0; i<f->count; ++i)
        if (f->vars[i].symbol==symbol) {
            f->vars[i].bound=1;
            if (f->vars[i].persistent) *f->vars[i].persistent=1;
            break;
        }
}
static void xld_probe(xld_frame* f,unsigned site,int exception)
{
    if (!f->depth) return;
    xld_lock();
    xld_check(f,site,exception);
    xld_unlock();
}
static void xld_leave(xld_frame* f,int failed)
{
    if (!f->depth) return;
    xld_lock();
    if (failed && !f->parent) xld_check(f,f->site,2);
    xld_frame** slot=&xld_live;
    while (*slot && *slot!=f) slot=&(*slot)->next;
    if (*slot) *slot=f->next;
    f->depth=0;
    xld_unlock();
}
#endif
