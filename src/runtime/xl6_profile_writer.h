#ifndef XL6_PROFILE_WRITER_H
#define XL6_PROFILE_WRITER_H

/* One writer owns the stream. Independently parseable JSON lines preserve
 * complete chunks when the target exits abnormally. No console redirection. */
static void xpr_header(void)
{
    fprintf(xpr_fp,"{\"format\":\"xlprof\",\"version\":1,\"method\":\"%s\",\"platform\":\"%s\","
        "\"unit\":\"%s\",\"jit\":%d,\"filtered\":%d,\"subtree\":%d,\"intervalMs\":%d,"
        "\"preview\":%d,\"configuration\":",XPR_METHOD==2?"sample":XPR_METHOD?"trace":"timing",
        XPR_PLATFORM,XPR_METHOD==2?XPR_WEIGHT:"ns",XPR_JIT,XPR_FILTERED,XPR_SUBTREE,XPR_INTERVAL,XPR_PREVIEW);
    xpr_quote(xpr_configuration);
    fprintf(xpr_fp,",\"rules\":\"%s\",\"maxEvents\":%u,\"followTasks\":%d",XPR_RULES,XPR_EVENTS,XPR_FOLLOW);
    fputs(",\"build\":",xpr_fp); xpr_quote(xpr_fingerprint);
    fputs("}\n",xpr_fp);
    for (const xpr_symbol* s=xpr_symbols;s->id;++s) {
        xpr_meta[s->id]=s;
        fprintf(xpr_fp,"[\"s\",%u,",s->id);
        xpr_quote(s->name); fputc(',',xpr_fp); xpr_quote(s->file);
        fprintf(xpr_fp,",%d,%d,%u,",s->line,s->col,s->flags);
        xpr_quote(s->hash);
        if (s->flags&16) {fputc(',',xpr_fp);xpr_quote(s->label);}
        fputs("]\n",xpr_fp);
    }
    fflush(xpr_fp);
}

static void xpr_dump_events(xpr_thread* t)
{
    xpr_event block[64];
    unsigned left;
    xpr_lock(&t->mutex);
    left=t->head-t->tail;
    xpr_unlock(&t->mutex);
    while (left) {
        unsigned n=left>64?64:left;
        xpr_lock(&t->mutex);
        for (unsigned i=0;i<n;++i) block[i]=t->events[t->tail++%XPR_RING];
        xpr_unlock(&t->mutex);
        for (unsigned i=0;i<n;++i) {
            if (xpr_written>=XPR_EVENTS) {++xpr_lost; continue;}
            const xpr_event* e=block+i;
            fprintf(xpr_fp,"[\"e\",%u,%llu,%llu,%u,%llu,%llu,%llu,%u,%u,%u,%u,%u,%llu]\n",
                t->index,e->serial,e->parent,e->id,e->start,e->elapsed,e->self,
                e->task.id,e->task.parent,e->kind,e->result,e->cut,
                e->task.created>xpr_begin?e->task.created-xpr_begin:0);
            ++xpr_written;
        }
        left-=n;
    }
}

/* Weights come from the observed thread's CPU progress, never elapsed wall
 * time. The profiler itself is not registered. A sample describes the
 * shadow stack at the end of the interval, not every intervening call. */
static void xpr_sample(xpr_thread* t)
{
    xpr_u64 value=0;
    if (!t->cpuReady || !xpr_cpu_read(t->cpu,&value)) return;
    xpr_u64 weight=value>=t->baseline?value-t->baseline:0;
    t->baseline=value;
    if (!weight || !xpr_begin) return;
    unsigned stack[XPR_DEPTH],depth=0;
    for (int attempt=0;attempt<4;++attempt) {
        xpr_u64 stamp=XPR_LOAD(&t->published);
        depth=(unsigned)(stamp&1023);
        if (!depth || depth>XPR_DEPTH) {depth=0;break;}
        for (unsigned i=0;i<depth;++i) stack[i]=(unsigned)XPR_LOAD(&t->shadow[i]);
        if (XPR_LOAD(&t->published)==stamp) break;
        depth=0;
    }
    if (!depth) {t->unknown+=weight;return;}
    xpr_path* leaf=NULL;
    for (unsigned i=0;i<depth;++i) {
        leaf=xpr_intern(t,leaf,stack[i]);
        if (!leaf) {t->unknown+=weight;++t->dropped;return;}
    }
    leaf->self+=weight;
    ++leaf->samples;
    for (xpr_path* p=leaf;p;p=p->parent) {
        p->total+=weight;
        if (!p->recursive) p->outer+=weight;
    }
}

static void xpr_dump_thread(xpr_thread* t)
{
    fprintf(xpr_fp,"[\"thread\",%u,%llu,%llu,%llu]\n",t->index,t->tid,t->dropped,t->unknown);
    xpr_lost+=t->dropped;
    xpr_unknown+=t->unknown;
    for (unsigned i=0;i<t->used;++i) {
        xpr_path* p=&t->pages[i/XPR_PAGE][i%XPR_PAGE];
        fprintf(xpr_fp,"[\"p\",%u,%u,%u,%u,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,[",
            t->index,p->index,p->parent?p->parent->index:0,p->id,p->calls,p->total,
            p->self,p->outer,p->minimum,p->maximum,p->errors,p->cuts,p->samples);
        int first=1;
        if (p->hist) for (unsigned b=0;b<XPR_BINS;++b) if (p->hist[b]) {
            fprintf(xpr_fp,"%s%u,%u",first?"":",",b,p->hist[b]); first=0;
        }
        fputs("]]\n",xpr_fp);
    }
}

static void xpr_begin_window(void)
{
    xpr_lock(&xpr_registry);
    for (unsigned i=0;i<xpr_threads;++i) xpr_lock(&xpr_list[i]->mutex);
    if (XPR_METHOD==2) for (unsigned i=0;i<xpr_threads;++i)
        xpr_sample(xpr_list[i]);
    xpr_begin=xpr_clock();
    if (XPR_DURATION) xpr_limit=xpr_begin+(xpr_u64)XPR_DURATION*1000000;
    for (unsigned i=0;i<xpr_threads;++i) xpr_unlock(&xpr_list[i]->mutex);
    xpr_unlock(&xpr_registry);
    fprintf(xpr_fp,"[\"begin\",%llu]\n",xpr_begin-xpr_origin);
    fflush(xpr_fp);
}

static void xpr_seal(void)
{
    xpr_lock(&xpr_registry);
    xpr_done=1;
    XPR_STORE(&xpr_sealed,1);
    unsigned n=xpr_threads;
    for (unsigned i=0;i<n;++i) xpr_lock(&xpr_list[i]->mutex);
    xpr_end=xpr_shutdown?xpr_shutdown:xpr_clock();
    xpr_unlock(&xpr_registry);
    if (xpr_limit && xpr_limit<xpr_end) xpr_end=xpr_limit;
    if (xpr_end<xpr_begin) xpr_end=xpr_begin;
    for (unsigned i=0;i<n;++i) {
        xpr_thread* t=xpr_list[i];
        t->armed=0;
        if (XPR_METHOD==2) {
            xpr_sample(t);
            t->dropped+=XPR_LOAD(&t->overflows);
        } else while (t->depth) xpr_pop(t,xpr_end,0,1);
        xpr_unlock(&t->mutex);
    }
    for (unsigned i=0;i<n;++i) {
        if (XPR_METHOD==1) xpr_dump_events(xpr_list[i]);
        xpr_dump_thread(xpr_list[i]);
    }
    fprintf(xpr_fp,"[\"quality\",%u,%u,%u]\n",xpr_ticks,XPR_RING,XPR_DEPTH);
    fprintf(xpr_fp,"[\"end\",%llu,%llu,%u,%llu,%u,%u]\n",
        xpr_begin?xpr_end-xpr_begin:0,xpr_lost,xpr_written,xpr_unknown,xpr_unavailable,xpr_rejected);
    if (fclose(xpr_fp)) fprintf(stderr,"xl profile: failed to flush report\n");
    xpr_fp=NULL;
}

static XPR_PROC xpr_collect(void* unused)
{
    xpr_u64 poll=0,next=0;
    int requested=!XPR_MANUAL;
    (void)unused;
    xpr_timer_init();
    for (;;) {
        xpr_lock(&xpr_registry);
        int quit=xpr_quit;
        unsigned n=xpr_threads;
        xpr_unlock(&xpr_registry);
        xpr_u64 now=xpr_clock();
        if (quit || (xpr_limit && now>=xpr_limit)) break;
        if (now>=poll) {
            FILE* control=xpr_file(xpr_control,0);
            if (control) {
                int command=fgetc(control);
                fclose(control);
                if (command=='X') break;
                if (command=='R') requested=1;
            }
            poll=now+25000000ULL;
            if (XPR_METHOD==1) fflush(xpr_fp);
        }
        if (requested && !xpr_begin && now-xpr_origin>=(xpr_u64)XPR_DELAY*1000000) xpr_begin_window();
        if (xpr_begin && now>=next) {
            if (XPR_METHOD==2) ++xpr_ticks;
            for (unsigned i=0;i<n;++i) {
                xpr_thread* t=xpr_list[i];
                if (XPR_METHOD==2) {
                    xpr_lock(&t->mutex);
                    xpr_sample(t);
                    xpr_unlock(&t->mutex);
                } else if (XPR_METHOD==1) xpr_dump_events(t);
            }
            next=now+(xpr_u64)(XPR_METHOD==1?1:XPR_INTERVAL)*1000000;
        }
        xpr_sleep(XPR_METHOD==1?1:(XPR_INTERVAL>10?10:XPR_INTERVAL));
    }
    xpr_timer_end();
    xpr_seal();
    return 0;
}

static int xpr_start(void)
{
    if (xpr_ready) return 1;
    size_t n=strlen(xpr_destination);
    xpr_control=(char*)malloc(n+9);
    if (!xpr_control) return 0;
    memcpy(xpr_control,xpr_destination,n);
    memcpy(xpr_control+n,".control",9);
    xpr_fp=xpr_file(xpr_destination,1);
    if (!xpr_fp || !xpr_init_key()) {
        if (xpr_fp) fclose(xpr_fp);
        free(xpr_control); xpr_control=NULL;
        fprintf(stderr,"xl profile: cannot initialize report\n");
        return 0;
    }
    xpr_mutex_init(&xpr_registry);
    xpr_header();
    xpr_origin=xpr_clock();
    if (!XPR_MANUAL && !XPR_DELAY) xpr_begin_window();
    xpr_ready=1;
    if (XPR_PREVIEW) return 1;
#ifdef _WIN32
    xpr_worker=CreateThread(NULL,0,xpr_collect,NULL,0,NULL);
    xpr_running=xpr_worker!=NULL;
#else
    xpr_running=pthread_create(&xpr_worker,NULL,xpr_collect,NULL)==0;
#endif
    if (!xpr_running) {
        fprintf(stderr,"xl profile: collector thread unavailable\n");
        ++xpr_unavailable;
        xpr_seal();
        return 0;
    }
    return 1;
}

/* The host calls this only after draining module activity. In JIT mode the
 * collector must return before the compiler can retire executable memory. */
static void xpr_finish(void)
{
    if (!xpr_ready) return;
    if (xpr_running) {
        xpr_lock(&xpr_registry); xpr_shutdown=xpr_clock(); xpr_quit=1; xpr_unlock(&xpr_registry);
#ifdef _WIN32
        WaitForSingleObject(xpr_worker,INFINITE);
        CloseHandle(xpr_worker);
#else
        pthread_join(xpr_worker,NULL);
#endif
    } else if (!xpr_done) xpr_seal();
    xpr_ready=0;
    for (unsigned i=0;i<xpr_threads;++i) {
        xpr_thread* t=xpr_list[i];
        if (XPR_METHOD==2) xpr_cpu_close(t->cpu);
        xpr_mutex_end(&t->mutex);
        for (unsigned j=0;j<t->used;++j) free(t->pages[j/XPR_PAGE][j%XPR_PAGE].hist);
        for (unsigned j=0;j<XPR_PAGES;++j) free(t->pages[j]);
        free(t->events); free(t);
    }
    xpr_drop_key();
    xpr_mutex_end(&xpr_registry);
    free(xpr_control);
}
#endif
