#if XIDE_ENABLE_XUI_INLAYS

enum {
 INLAY_RUN_LIMIT=128, INLAY_RUN_BATCH=8, INLAY_ITEM_LIMIT=4096,
 INLAY_WIRE_LIMIT=2*1024*1024, INLAY_VIEW_DELAY=65, INLAY_REPLY_LIMIT=5000
};

typedef struct inlay_target {
 xide_document* document;
 uint64_t id, revision, session;
 uint32_t version;
 int wire;
} inlay_target;

typedef struct inlay_viewport {
 inlay_target target;
 xui_code_range_t runs[INLAY_RUN_LIMIT];
 int count;
} inlay_viewport;

typedef struct inlay_query {
 inlay_viewport viewport;
 xls_text* text;
 char* uri;
 xide_language_batch* outgoing[INLAY_RUN_LIMIT/INLAY_RUN_BATCH];
 xvalue* replies[INLAY_RUN_LIMIT];
 xls_position ends[INLAY_RUN_LIMIT];
 size_t wireBytes;
 int firstId, sent, received, rejected;
 xui_code_inlay_hint_t* items;
 char* labels;
 int itemCount;
} inlay_query;

typedef struct inlay_task {
 inlay_query* query;
 struct inlay_worker* worker;
 uint64_t generation;
 int decode;
} inlay_task;

typedef struct inlay_worker {
 xthread* thread;
 xmutex lock;
 xcond changed;
 uint64_t generation;
 inlay_task pending, completed;
 inlay_query* retired;
 int stop, ready;
} inlay_worker;

struct xide_inlay_view {
 inlay_worker worker;
 inlay_query* query;
 inlay_viewport observed, pending, applied, failed;
 uint64_t due, deadline;
 int supported, clearPending, working;
};

static int inlaySameTarget(inlay_target a,inlay_target b)
{
 return a.document==b.document && a.id==b.id && a.revision==b.revision &&
  a.session==b.session && a.version==b.version && a.wire==b.wire;
}

static int inlayCovers(const inlay_viewport* known,const inlay_viewport* visible)
{
 if(!inlaySameTarget(known->target,visible->target))return 0;
 int j=0;
 for(int i=0;i<visible->count;++i) {
  xui_code_range_t run=visible->runs[i];
  while(j<known->count && known->runs[j].iEnd<=run.iStart)++j;
  if(j==known->count || known->runs[j].iStart>run.iStart || known->runs[j].iEnd<run.iEnd)return 0;
 }
 return 1;
}

static void inlayQueryFree(inlay_query* q)
{
 if(!q)return;
 for(int i=0;i<q->viewport.count;++i)xrtValueRelease(q->replies[i]);
 for(size_t i=0;i<sizeof(q->outgoing)/sizeof(q->outgoing[0]);++i)xideLanguageBatchDestroy(q->outgoing[i]);
 xlsTextRelease(q->text);
 xrtFree(q->uri);xrtFree(q->items);xrtFree(q->labels);xrtFree(q);
}

static int inlayStopped(const inlay_task* task)
{
 inlay_worker* w=task->worker;
 xrtMutexLock(&w->lock);
 int stopped=w->stop || task->generation!=w->generation;
 xrtMutexUnlock(&w->lock);
 return stopped;
}

static xvalue* inlayPosition(xls_position pos)
{
 xvalue* value=xrtValueObject();
 if(value && put(value,"line",xrtValueInt((int64)pos.line)) &&
    put(value,"character",xrtValueInt((int64)pos.character)))return value;
 xrtValueRelease(value);
 return NULL;
}

static xvalue* inlayParams(const inlay_query* q,int index)
{
 xvalue *params=xrtValueObject(),*document=xrtValueObject(),*range=xrtValueObject();
 int ok=params && document && range && put(document,"uri",xrtValueString(sv(q->uri))) &&
  put(params,"version",xrtValueInt(q->viewport.target.wire)) &&
  put(range,"start",inlayPosition((xls_position){(size_t)q->viewport.runs[index].iStart,0})) &&
  put(range,"end",inlayPosition(q->ends[index]));
 if(ok){ok=put(params,"textDocument",document);document=NULL;}
 if(ok){ok=put(params,"range",range);range=NULL;}
 xrtValueRelease(document);xrtValueRelease(range);
 if(ok)return params;
 xrtValueRelease(params);
 return NULL;
}

static int inlayPrepare(inlay_query* q,const inlay_task* task)
{
 size_t lines=xlsTextLines(q->text);
 for(int i=0;i<q->viewport.count;++i) {
  if(inlayStopped(task))return 0;
  size_t end=(size_t)q->viewport.runs[i].iEnd;
  q->ends[i]=(xls_position){end,0};
  if(end>=lines && (end!=lines || !xlsTextPosition(q->text,xlsTextSize(q->text),&q->ends[i])))return 0;
  int group=i/INLAY_RUN_BATCH;
  if(i%INLAY_RUN_BATCH==0)q->outgoing[group]=xideLanguageBatchCreate();
  if(!q->outgoing[group])return 0;
  xvalue* params=inlayParams(q,i);
  int ok=params && xideLanguageBatchAppendRequest(q->outgoing[group],"textDocument/inlayHint",params,q->firstId+i);
  xrtValueRelease(params);
  if(!ok)return 0;
 }
 return 1;
}

static int inlayItemOrder(const void* a,const void* b)
{
 const xui_code_inlay_hint_t *left=a,*right=b;
 if(left->iOffset!=right->iOffset)return left->iOffset<right->iOffset?-1:1;
 /* The label storage uses response order, including equal anchors. */
 return left->sLabel<right->sLabel?-1:left->sLabel!=right->sLabel;
}

static int inlayDecode(inlay_query* q,const inlay_task* task)
{
 size_t count=0;
 for(int i=0;i<q->viewport.count;++i) {
  const xvalue* result=get(q->replies[i],"result");
  if(xrtValueIs(result,XVALUE_NULL))continue;
  if(!xrtValueIs(result,XVALUE_ARRAY) || xideMetaCount(result)>INLAY_ITEM_LIMIT-count)return 0;
  count+=xideMetaCount(result);
 }
 if(count) {
  q->items=xrtMalloc(count*sizeof(*q->items));
  q->labels=xrtMalloc(q->wireBytes+count);
  if(!q->items || !q->labels)return 0;
 }
 size_t used=0,characterWork=0;
 for(int i=0;i<q->viewport.count;++i) {
  const xvalue* result=get(q->replies[i],"result");
  size_t rows=xrtValueIs(result,XVALUE_ARRAY)?xideMetaCount(result):0;
  for(size_t j=0;j<rows;++j) {
   if(inlayStopped(task))return 0;
   const xvalue* item=xrtValueArrayGet(result,j);
   xide_lsp_position position={0};
   xstrview label={0};
   if(!readPosition(get(item,"position"),&position) ||
      position.line<q->viewport.runs[i].iStart || (size_t)position.line>q->ends[i].line ||
      ((size_t)position.line==q->ends[i].line && (size_t)position.character>=q->ends[i].character) ||
      !xideMetaString(get(item,"label"),&label) || !label.Size || label.Size>8194 ||
      label.Size+1>q->wireBytes+count-used || memchr(label.Data,0,label.Size) ||
      (size_t)position.character>TEXT_LIMIT-characterWork)return 0;
   characterWork+=(size_t)position.character;
   xls_position wire={(size_t)position.line,(size_t)position.character},checked;
   size_t offset=0;
   if(!xlsTextOffset(q->text,wire,&offset) || offset>INT_MAX || !xlsTextPosition(q->text,offset,&checked) ||
      checked.line!=wire.line || checked.character!=wire.character)return 0;
   char* text=q->labels+used;
   memcpy(text,label.Data,label.Size);text[label.Size]=0;used+=label.Size+1;
   q->items[q->itemCount++]=(xui_code_inlay_hint_t){sizeof(*q->items),(int)offset,text};
  }
  xrtValueRelease(q->replies[i]);q->replies[i]=NULL;
 }
 if(q->itemCount>1)qsort(q->items,(size_t)q->itemCount,sizeof(*q->items),inlayItemOrder);
 xlsTextRelease(q->text);q->text=NULL;
 return 1;
}

static int32 inlayWork(void* raw)
{
 inlay_worker* w=raw;
 for(;;) {
  xrtMutexLock(&w->lock);
  while(!w->stop && !w->pending.query && !w->retired &&
        (!w->ready || w->completed.generation==w->generation))xrtCondWait(&w->changed,&w->lock);
  if(w->stop){xrtMutexUnlock(&w->lock);break;}
  inlay_task task=w->pending;w->pending=(inlay_task){0};
  inlay_query* retired=w->retired;
  inlay_query* stale=NULL;
  w->retired=NULL;
  if(w->ready && w->completed.generation!=w->generation) {
   stale=w->completed.query;w->completed=(inlay_task){0};w->ready=0;
  }
  xrtMutexUnlock(&w->lock);
  inlayQueryFree(retired);inlayQueryFree(stale);
  if(!task.query)continue;
  int ok=!inlayStopped(&task) && (task.decode?inlayDecode(task.query,&task):inlayPrepare(task.query,&task));
  if(!ok){inlayQueryFree(task.query);task.query=NULL;}
  xrtMutexLock(&w->lock);
  if(!w->stop && task.generation==w->generation) {
   w->completed=task;w->ready=1;task.query=NULL;
  }
  xrtMutexUnlock(&w->lock);
  inlayQueryFree(task.query);
  languageWake(NULL);
 }
 inlayQueryFree(w->pending.query);inlayQueryFree(w->completed.query);inlayQueryFree(w->retired);
 return 0;
}

static int inlaySubmit(struct xide_inlay_view* h,int decode)
{
 inlay_worker* w=&h->worker;
 xrtMutexLock(&w->lock);
 int ok=!w->pending.query && (!w->ready || w->completed.generation!=w->generation);
 if(ok) {
  w->pending=(inlay_task){h->query,w,w->generation,decode};
  h->query=NULL;h->working=1;
  xrtCondSignal(&w->changed);
 }
 xrtMutexUnlock(&w->lock);
 return ok;
}

static void inlayCancel(xide_language_view* v)
{
 struct xide_inlay_view* h=v->inlays;
 inlay_query* q=h->query;
 if(q && !v->sourceToken && !v->sourceDrain && q->viewport.target.session==v->highlightSession)
  for(int i=0;i<q->sent;++i)if(!q->replies[i])cancelQuery(v,q->firstId+i);
 if(h->working || q) {
  inlay_worker* w=&h->worker;
  xrtMutexLock(&w->lock);
  ++w->generation;
  if(!w->retired){w->retired=q;q=NULL;}
  xrtCondSignal(&w->changed);
  xrtMutexUnlock(&w->lock);
  inlayQueryFree(q);
 }
 h->query=NULL;h->working=0;
 h->pending.count=0;
 h->deadline=0;
}

static int inlayClearPaint(struct xide_inlay_view* h)
{
 inlay_target old=h->applied.target;
 xide_document* d=old.document;
 if(d && d->open && d->id==old.id && d->editor &&
    xuiCodeEditApplyInlayHints(d->editor,xuiCodeDocumentGetVersion(xuiCodeEditGetDocument(d->editor)),NULL,0)==XUI_ERROR_BUSY) {
  h->clearPending=1;
  xgeRenderRequestAfter(.02f);
  return 0;
 }
 h->applied=(inlay_viewport){0};
 h->clearPending=0;
 return 1;
}

static void inlaysInvalidate(xide_language_view* v)
{
 struct xide_inlay_view* h=v?v->inlays:NULL;
 if(!h)return;
 inlayCancel(v);inlayClearPaint(h);
 h->observed.count=h->failed.count=0;
 h->due=0;
}

static void inlaysReset(xide_language_view* v)
{
 inlaysInvalidate(v);
 if(v->inlays)v->inlays->supported=0;
}

static void inlaysDestroy(xide_language_view* v)
{
 struct xide_inlay_view* h=v->inlays;
 if(!h)return;
 inlayQueryFree(h->query);
 inlay_worker* w=&h->worker;
 xrtMutexLock(&w->lock);w->stop=1;xrtCondSignal(&w->changed);xrtMutexUnlock(&w->lock);
 xrtThreadWait(w->thread);xrtThreadDestroy(w->thread);
 xrtCondUnit(&w->changed);xrtMutexUnit(&w->lock);
 xrtFree(h);v->inlays=NULL;
}

static int inlaysAdvertise(xvalue* textDocument)
{
 return put(textDocument,"inlayHint",xrtValueObject());
}

static void inlaysCapabilities(xide_language_view* v,const xvalue* capabilities)
{
 const xvalue* provider=get(capabilities,"inlayHintProvider");
 bool enabled=false;
 if(!v->nativeBackend || (!xrtValueIs(provider,XVALUE_OBJECT) &&
    !(xideMetaBool(provider,&enabled) && enabled)))return;
 if(!v->inlays) {
  struct xide_inlay_view* h=xrtCalloc(1,sizeof(*h));
  if(!h)return;
  inlay_worker* w=&h->worker;
  if(!xrtMutexInit(&w->lock)){xrtFree(h);return;}
  if(!xrtCondInit(&w->changed)){xrtMutexUnit(&w->lock);xrtFree(h);return;}
  w->thread=xrtThreadCreate(inlayWork,w,0);
  if(!w->thread){xrtCondUnit(&w->changed);xrtMutexUnit(&w->lock);xrtFree(h);return;}
  v->inlays=h;
 }
 v->inlays->supported=1;
}

static int inlaysReceive(xide_language_view* v,xvalue** message,int id,size_t wireBytes)
{
 inlay_query* q=v->inlays?v->inlays->query:NULL;
 if(!q || id<q->firstId || id-q->firstId>=q->sent)return 0;
 int index=id-q->firstId;
 if(q->replies[index])return 1;
 if(!wireBytes || wireBytes>INLAY_WIRE_LIMIT-q->wireBytes || get(*message,"error"))q->rejected=1;
 else {
  q->replies[index]=*message;*message=NULL;
  q->wireBytes+=wireBytes;++q->received;
 }
 return 1;
}

static void inlaysDocumentChanged(xide_language_view* v,xide_document* d)
{
 if(!v || !v->inlays || !d)return;
 struct xide_inlay_view* h=v->inlays;
 if(!namedXlang(d) && h->applied.target.document!=d && h->pending.target.document!=d)return;
 document_binding* binding=d->open && d->path?inputPath(v,d->path):NULL;
 if(!binding || binding->document!=d || binding->id!=d->id || !bindingRevisionCurrent(binding) ||
    binding->externalState!=d->externalState || !d->language || strcmp(binding->language,d->language) ||
    binding->version!=xuiCodeDocumentGetVersion(xuiCodeEditGetDocument(d->editor)))inlaysInvalidate(v);
}

static document_binding* inlayBinding(xide_language_view* v,inlay_viewport* visible)
{
 xide_document* d=v->app->activeDocument;
 if(!namedXlang(d) || !d->editor || !d->language || strcmp(d->language,"xlang") || snapshotConflict(d))return NULL;
 for(semantic_editor_binding* i=v->bindings;i;i=i->next)if(i->editor==d->editor && i->composing)return NULL;
 document_binding* b=inputPath(v,d->path);
 if(!b || b->document!=d || b->id!=d->id || !bindingRevisionCurrent(b) || b->externalState!=d->externalState ||
    b->version!=xuiCodeDocumentGetVersion(xuiCodeEditGetDocument(d->editor)) || xlsSyncVersion(v->sync,b->uri)!=b->wireVersion)
  return NULL;
 uint32_t version=0;
 if(xuiCodeEditGetVisibleLineRanges(d->editor,visible->runs,INLAY_RUN_LIMIT,&visible->count,&version)!=XUI_OK ||
    version!=b->version || visible->count<=0 || visible->count>INLAY_RUN_LIMIT)return NULL;
 visible->target=(inlay_target){d,d->id,d->revision,v->highlightSession,version,b->wireVersion};
 return b;
}

static void inlayFail(xide_language_view* v)
{
 v->inlays->failed=v->inlays->pending;
 inlayCancel(v);
}

static void inlayAdvance(xide_language_view* v,uint64_t now)
{
 struct xide_inlay_view* h=v->inlays;
 if(h->working) {
  inlay_worker* w=&h->worker;
  inlay_task done={0};
  xrtMutexLock(&w->lock);
  int ready=w->ready && w->completed.generation==w->generation;
  if(ready){done=w->completed;w->completed=(inlay_task){0};w->ready=0;}
  xrtMutexUnlock(&w->lock);
  if(!ready){xgeRenderRequestAfter((float)(h->deadline-now)/1000.0f);return;}
  h->working=0;
  if(!done.query){inlayFail(v);return;}
  h->query=done.query;
  if(done.decode) {
   inlay_query* q=h->query;
   inlay_target target=q->viewport.target;
   int status=xuiCodeEditApplyInlayHints(target.document->editor,target.version,q->items,q->itemCount);
   if(status==XUI_OK)h->applied=q->viewport;
   else h->failed=q->viewport;
   inlayQueryFree(q);h->query=NULL;h->pending.count=0;h->deadline=0;
   return;
  }
 }
 inlay_query* q=h->query;
 if(q->rejected){inlayFail(v);return;}
 if(q->received!=q->sent){xgeRenderRequestAfter((float)(h->deadline-now)/1000.0f);return;}
 if(q->sent==q->viewport.count) {
  if(!inlaySubmit(h,1))inlayFail(v);
  else xgeRenderRequestAfter((float)(h->deadline-now)/1000.0f);
  return;
 }
 int group=q->sent/INLAY_RUN_BATCH;
 if(!xideLanguageBatchSend(v->client,q->outgoing[group])){inlayFail(v);return;}
 q->outgoing[group]=NULL;
 q->sent+=INLAY_RUN_BATCH;
 if(q->sent>q->viewport.count)q->sent=q->viewport.count;
 xgeRenderRequestAfter((float)(h->deadline-now)/1000.0f);
}

static void pollInlays(xide_language_view* v)
{
 struct xide_inlay_view* h=v->inlays;
 if(!h)return;
 if(h->clearPending && !inlayClearPaint(h))return;
 if(!h->supported || !v->client || automaticPaused(v) || !colorInputsReady(v)) {
  if(h->pending.count || h->applied.count)inlaysInvalidate(v);
  return;
 }
 inlay_viewport visible={0};
 document_binding* binding=inlayBinding(v,&visible);
 if(!binding){if(h->pending.count || h->applied.count)inlaysInvalidate(v);return;}
 if(h->applied.count && !inlaySameTarget(h->applied.target,visible.target) && !inlayClearPaint(h))return;
 uint64_t now=GetTickCount64();
 if(h->pending.count) {
  if(!inlayCovers(&h->pending,&visible))inlayCancel(v);
  else {
   if(now>=h->deadline)inlayFail(v);
   else inlayAdvance(v,now);
   return;
  }
 }
 if(inlayCovers(&h->applied,&visible) || inlayCovers(&h->failed,&visible))return;
 if(!h->due || !inlayCovers(&h->observed,&visible) || !inlayCovers(&visible,&h->observed)) {
  h->observed=visible;h->due=now+INLAY_VIEW_DELAY;
 }
 if(now<h->due){xgeRenderRequestAfter((float)(h->due-now)/1000.0f);return;}
 h->pending=visible;
 h->query=xrtCalloc(1,sizeof(*h->query));
 if(!h->query || v->nextId>INT_MAX-visible.count){inlayFail(v);return;}
 inlay_query* q=h->query;
 q->viewport=visible;q->firstId=v->nextId+1;v->nextId+=visible.count;
 q->text=xlsSyncRetainText(v->sync,binding->uri,visible.target.wire);
 q->uri=xrtStrDup(binding->uri);
 if(!q->text || !q->uri || !inlaySubmit(h,0)){inlayFail(v);return;}
 h->deadline=now+INLAY_REPLY_LIMIT;
 xgeRenderRequestAfter((float)INLAY_REPLY_LIMIT/1000.0f);
}

#else
static int inlaysAdvertise(xvalue* textDocument){(void)textDocument;return 1;}
static void inlaysCapabilities(xide_language_view* v,const xvalue* cap){(void)v;(void)cap;}
static void inlaysInvalidate(xide_language_view* v){(void)v;}
static void inlaysReset(xide_language_view* v){(void)v;}
static void inlaysDestroy(xide_language_view* v){(void)v;}
static void inlaysDocumentChanged(xide_language_view* v,xide_document* d){(void)v;(void)d;}
static int inlaysReceive(xide_language_view* v,xvalue** m,int id,size_t bytes)
{(void)v;(void)m;(void)id;(void)bytes;return 0;}
static void pollInlays(xide_language_view* v){(void)v;}
#endif
