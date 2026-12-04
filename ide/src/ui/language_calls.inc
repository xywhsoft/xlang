#define CALL_PAGE 100u
#define CALL_HISTORY 32u

struct xide_call_view {
 xui_widget panel,tree,status,incoming,outgoing,back,jump,cancel,previous,next;
 xui_widget_event_proc treeKey,treeDouble;
 void *treeKeyUser,*treeDoubleUser;
 xide_reference_decoder* volatile decoder;
 xide_reference_result *answer,*retired;
 xvalue* history[CALL_HISTORY];
 document_binding inputs[SNAPSHOT_DOCS];
 size_t count,depth,page;
 xide_document* source;
 uint64_t serial,token,deadline,epoch,watch,session;
 int caret,supported,typesSupported,typeMode,kind,request,direction,visible;
};

static void callMessage(xide_language_view* v,const char* message)
{xuiLabelSetText(v->calls->status,message);xgeRenderRequest();}

static const char* callDirection(const struct xide_call_view* r,int direction)
{
 if(r->typeMode)return direction==XIDE_CALL_INCOMING ? "子类型" : "父类型";
 return direction==XIDE_CALL_INCOMING ? "调用者" : "被调用者";
}

static void callMode(struct xide_call_view* r,int types)
{
 if(r->typeMode==types)return;
 r->typeMode=types;
 xuiButtonSetText(r->incoming,callDirection(r,XIDE_CALL_INCOMING));
 xuiButtonSetText(r->outgoing,callDirection(r,XIDE_CALL_OUTGOING));
 xuiWidgetSetAccessibleName(r->tree,types ? "类型层级结果" : "调用层级结果");
}

static int hierarchySupported(const struct xide_call_view* r,int types)
{return types ? r->typesSupported : r->supported;}

static int hierarchyDecodeKind(const struct xide_call_view* r,int kind)
{
 if(!r->typeMode)return kind;
 switch(kind){
 case XIDE_CALL_PREPARE:return XIDE_TYPE_PREPARE;
 case XIDE_CALL_INCOMING:return XIDE_TYPE_SUBTYPES;
 case XIDE_CALL_OUTGOING:return XIDE_TYPE_SUPERTYPES;
 case XIDE_CALL_JUMP:return XIDE_TYPE_JUMP;
 default:return 0;
 }
}

static int callsCurrent(xide_language_view* v)
{
 struct xide_call_view* r=v->calls;
 xide_app* app=v->app;
 /* Opening a tab can rebind file subscriptions before the first send.
    The document and configuration guards still cover queued preparation. */
 int awaitingPrepare=r->kind==XIDE_CALL_PREPARE && !r->request;
 return !v->sourceToken && !v->sourceDrain && !xideDocumentsSourcesHeld(&app->documents) &&
        r->session==v->highlightSession && r->epoch==xideDocumentsSourceEpoch(&app->documents) &&
        (awaitingPrepare || r->watch==xideFileSyncRevision(app)) && navigationInputsCurrent(app,r->inputs,r->count);
}

static xide_call_result* callList(const struct xide_call_view* r)
{return r->visible && r->answer ? r->answer->payload : NULL;}

static void callRows(xide_language_view* v)
{
 struct xide_call_view* r=v->calls;
 xide_call_result* list=callList(r);
 size_t count=list ? list->rows : 0;
 if(r->page>=count)r->page=count ? ((count-1)/CALL_PAGE)*CALL_PAGE : 0;
 size_t shown=count-r->page;
 if(shown>CALL_PAGE)shown=CALL_PAGE;
 xui_tree_view_node_t nodes[CALL_PAGE];
 char labels[CALL_PAGE][88];
 int parent=-1;
 for(size_t i=0;i<shown;++i){
  size_t site;
  const xide_call_group* group=xideCallResultRow(list,r->page+i,&site);
  if(site==SIZE_MAX){
   parent=(int)i+1;
   nodes[i]=(xui_tree_view_node_t){.iId=parent,.iParent=-1,.sText=group->label,.bEnabled=1,.bExpanded=1};
  }else{
   const xvalue* start=get(xrtValueArrayGet(group->sites,site),"start");
   int line=0,column=0;number(get(start,"line"),&line);number(get(start,"character"),&column);
   snprintf(labels[i],sizeof(labels[i]),"调用点  %u:%u",(unsigned)line+1,(unsigned)column+1);
   nodes[i]=(xui_tree_view_node_t){.iId=(int)i+1,.iParent=parent,.iDepth=parent<0?0:1,.sText=labels[i],.bEnabled=1};
  }
 }
 if(!shown){
  const char* text=r->kind ? "正在查询…" : list ? "没有直接关系。" :
   r->typeMode ? "在 xlang 类型或表达式处按 Ctrl+Alt+H。" : "在 xlang 函数或调用处按 Ctrl+Shift+H。";
  nodes[0]=(xui_tree_view_node_t){.iId=0,.iParent=-1,.sText=text};
  shown=1;
 }
 xuiTreeViewSetNodes(r->tree,nodes,(int)shown);
}

static void callButtons(xide_language_view* v)
{
 struct xide_call_view* r=v->calls;
 xide_call_result* list=callList(r);
 int idle=!r->kind && r->depth!=0;
 xuiWidgetSetEnabled(r->incoming,idle && r->direction==XIDE_CALL_OUTGOING);
 xuiWidgetSetEnabled(r->outgoing,idle && r->direction==XIDE_CALL_INCOMING);
 xuiWidgetSetEnabled(r->back,idle && r->depth>1);
 xuiWidgetSetEnabled(r->jump,idle);
 xuiWidgetSetEnabled(r->cancel,r->kind!=0);
 xuiWidgetSetEnabled(r->previous,idle && r->page>0);
 xuiWidgetSetEnabled(r->next,idle && list && list->rows>r->page+CALL_PAGE);
}

static void callDiscard(xide_language_view* v,const char* message)
{
 struct xide_call_view* r=v?v->calls:NULL;
 if(!r || (!r->kind && !r->depth && !r->visible))return;
 cancelQuery(v,r->request);xideReferenceDecoderCancel(r->decoder);
 r->request=r->kind=r->visible=0;r->page=0;r->source=NULL;
 while(r->depth)xrtValueRelease(r->history[--r->depth]);
 navigationInputsFree(r->inputs,&r->count);
 callRows(v);callButtons(v);callMessage(v,message);
}

static void resetCalls(xide_language_view* v)
{if(v && v->calls){callDiscard(v,"语言服务或分析配置已变化，请重新查询。");v->calls->supported=v->calls->typesSupported=0;}}
static int callsBusy(xide_language_view* v){return v && v->calls && (v->calls->kind || v->calls->depth);}
static void callsCapabilities(xide_language_view* v,const xvalue* cap)
{
 if(v->calls){
  v->calls->supported=v->nativeBackend && formatProvider(cap,"callHierarchyProvider");
  v->calls->typesSupported=v->nativeBackend && formatProvider(cap,"typeHierarchyProvider");
 }
}

static void destroyCalls(xide_language_view* v)
{
 struct xide_call_view* r=v->calls;
 if(!r)return;
 xideReferenceDecoderDestroy(r->decoder);
 xideReferenceResultRelease(r->answer);xideReferenceResultRelease(r->retired);
 while(r->depth)xrtValueRelease(r->history[--r->depth]);
 navigationInputsFree(r->inputs,&r->count);
 free(r);v->calls=NULL;
}

static int canHierarchy(xide_app* app,int types)
{
 xide_language_view* v=app?app->languageView:NULL;
 return v && v->calls && !v->busy && canSnapshot(app,app->activeDocument) && xideTaskViewCompiler(app) &&
        (!v->initialized || (v->onDemandSupported && hierarchySupported(v->calls,types)));
}
int xideLanguageViewCanCalls(xide_app* app){return canHierarchy(app,0);}
int xideLanguageViewCanTypes(xide_app* app){return canHierarchy(app,1);}

static void callBegin(xide_language_view* v,int kind)
{
 struct xide_call_view* r=v->calls;
 r->kind=kind;r->request=0;r->token=++r->serial;
 r->deadline=GetTickCount64()+30000;
 if(kind!=XIDE_CALL_JUMP){r->visible=0;r->page=0;callRows(v);}
 callButtons(v);
 callMessage(v,kind==XIDE_CALL_JUMP?"正在核对跳转位置…":r->typeMode?"正在查询类型层级…":"正在查询调用层级…");
 xgeRenderRequestAfter(30.0f);
}

static int requestHierarchy(xide_app* app,int types)
{
 if(!canHierarchy(app,types))return 0;
 xide_language_view* v=app->languageView;
 struct xide_call_view* r=v->calls;
 xide_document* source=app->activeDocument;
 xui_code_selection_t selection={0};
 if(xuiCodeSelectionGetState(xuiCodeEditGetSelection(source->editor),&selection)!=XUI_OK ||
    !prepareSymbolsDocument(app,source) || xideWorkbenchRevealBottom(app,XIDE_CALLS)!=XUI_OK)return 0;
 callDiscard(v,"正在准备层级查询…");
 callMode(r,types);
 if(!r->decoder)InterlockedExchangePointer((void* volatile*)&r->decoder,xideReferenceDecoderCreateWith(xideCallDecode,languageWake,app));
 if(!r->decoder || !navigationInputsCapture(app,r->inputs,&r->count)){
  navigationInputsFree(r->inputs,&r->count);callMessage(v,"无法准备层级查询。");return 0;
 }
 r->source=source;r->caret=selection.iCaretOffset;r->session=v->highlightSession;
 r->epoch=xideDocumentsSourceEpoch(&app->documents);
 r->direction=XIDE_CALL_INCOMING;
 callBegin(v,XIDE_CALL_PREPARE);
 return 1;
}
static int callsReceive(xide_language_view* v,xvalue* message,size_t bytes)
{
 xide_reference_decoder* decoder=v->calls?InterlockedCompareExchangePointer((void* volatile*)&v->calls->decoder,NULL,NULL):NULL;
 return decoder && xideReferenceDecoderReceive(message,bytes,decoder);
}

static int callSend(xide_language_view* v)
{
 struct xide_call_view* r=v->calls;
 int prepare=r->kind==XIDE_CALL_PREPARE;
 xvalue* params=prepare ? queryParams(v,r->source,r->caret) : xrtValueObject();
 int okay=params && (prepare || (r->depth && xrtValueObjectSet(params,sv("item"),r->history[r->depth-1])));
 if(!okay || v->nextId==INT_MAX){xrtValueRelease(params);return 0;}
 const char* method;
 if(r->typeMode)method=prepare ? "textDocument/prepareTypeHierarchy" :
                               r->kind==XIDE_CALL_INCOMING ? "typeHierarchy/subtypes" : "typeHierarchy/supertypes";
 else method=prepare ? "textDocument/prepareCallHierarchy" :
                       r->kind==XIDE_CALL_INCOMING ? "callHierarchy/incomingCalls" : "callHierarchy/outgoingCalls";
 r->request=++v->nextId;
 if(!xideReferenceDecoderArmKind(r->decoder,r->token,r->request,hierarchyDecodeKind(r,r->kind))){xrtValueRelease(params);return 0;}
 if(prepare)r->watch=xideFileSyncRevision(v->app);
 return sendMessage(v,method,params,r->request);
}

static int takeCalls(xide_language_view* v,xvalue* message)
{
 struct xide_call_view* r=v->calls;int id;
 if(!r || !r->request || !number(get(message,"id"),&id) || id!=r->request)return 0;
 if(!xideReferenceDecoderSubmit(r->decoder,r->token,message)){v->deferredMessage=message;v->deferredDiscard=0;v->deferredSession=v->highlightSession;}
 return 1;
}

static int callApplyJump(xide_language_view* v,xide_call_result* incoming)
{
 xide_app* app=v->app;
 struct xide_call_view* r=v->calls;
 const char* path=incoming->groups[0].path;
 xide_document* target=openPath(app,path);
 int disk=incoming->snapshot.raw!=NULL;
 if(disk){
  xide_model_error error={0};
  if(target || !xideCallDiskCurrent(path,&incoming->identity))return 0;
  target=xideDocumentOpenPrepared(&app->documents,path,&incoming->snapshot,r->epoch,&error);
  if(!target)return 0;
  if(!xideCallDiskCurrent(path,&incoming->identity)){xideDocumentClose(target,0,&error);return 0;}
 }else if(!target || snapshotConflict(target))return 0;
 xui_code_document_t* doc=xuiCodeEditGetDocument(target->editor);
 if(incoming->end.offset>xuiCodeDocumentGetLength(doc) || xideEditorShow(app,target)!=XUI_OK ||
    xideGotoRevealLine(target->editor,incoming->start.line)!=XUI_OK ||
    xuiCodeSelectionSetRange(xuiCodeEditGetSelection(target->editor),doc,incoming->start.offset,incoming->end.offset)!=XUI_OK)return 0;
 xuiCodeEditEnsureCaretVisible(target->editor);
 xuiSetFocusWidget(app->context,target->editor);
 if(disk){xideHomeRemember(app,path);callDiscard(v,"已转到源码。打开文件后可在新位置重新查询。");}
 return 1;
}

static void callRetire(struct xide_call_view* r,xide_reference_result* result)
{if(!xideReferenceDecoderRetire(r->decoder,result))r->retired=result;}

static void pollCalls(xide_app* app)
{
 xide_language_view* v=app->languageView;
 struct xide_call_view* r=v->calls;
 if(!r || !r->decoder)return;
 if(r->retired && xideReferenceDecoderRetire(r->decoder,r->retired))r->retired=NULL;
 if(!r->visible && r->answer && xideReferenceDecoderRetire(r->decoder,r->answer))r->answer=NULL;
 if((r->kind || r->depth) && !callsCurrent(v)){callDiscard(v,"源码或工作空间已变化，请重新查询。");return;}
 if(!r->kind)return;
 if(GetTickCount64()>=r->deadline){callDiscard(v,"层级查询超时。");return;}
 if(r->kind!=XIDE_CALL_JUMP && !r->request && v->initialized && !v->waitingInitialize && !v->syncMode && !v->receiptRequest){
  if(!hierarchySupported(r,r->typeMode)){callDiscard(v,r->typeMode?"当前语言服务不支持类型层级。":"当前语言服务不支持调用层级。");return;}
  if(referenceReady(v) && !callSend(v)){callDiscard(v,"无法发送层级查询。");return;}
 }
 if(r->retired || (r->kind!=XIDE_CALL_JUMP && r->answer))return;
 xide_reference_result* ready=xideReferenceDecoderTake(r->decoder);
 if(!ready)return;
 int kind=r->kind;r->kind=r->request=0;
 xide_call_result* result=ready->payload;
 const char* reason=boundedString(get(get(ready->message,"error"),"message"),512);
 if(!ready->valid || ready->token!=r->token){
  callMessage(v,reason?reason:(kind==XIDE_CALL_JUMP?"源码与查询时不一致，未跳转。":"层级结果无效或过期。"));
  callRetire(r,ready);callRows(v);callButtons(v);return;
 }
 if(kind==XIDE_CALL_PREPARE){
  if(result && result->count){r->history[r->depth++]=xrtValueRetain((xvalue*)result->groups[0].item);callBegin(v,r->direction);}
  else {callMessage(v,r->typeMode?"当前位置没有可查询的类型。":"当前位置没有可查询的具名函数。");callRows(v);callButtons(v);}
  callRetire(r,ready);
 }else if(kind==XIDE_CALL_JUMP){
  if(!result || !callApplyJump(v,result))callMessage(v,"源码与查询时不一致，未跳转。");
  else if(r->depth)callMessage(v,"已转到源码。");
  callRetire(r,ready);callButtons(v);
 }else {
  r->answer=ready;r->visible=1;callRows(v);callButtons(v);
  char summary[768];
  snprintf(summary,sizeof(summary),"%s  ·  %s %zu 项",
   boundedString(get(r->history[r->depth-1],"name"),512),
   callDirection(r,r->direction),result?result->count:0);
  callMessage(v,summary);
 }
}

static const xide_call_group* callSelected(struct xide_call_view* r,size_t* site)
{
 int id=xuiTreeViewGetSelected(r->tree);
 return id>0 ? xideCallResultRow(callList(r),r->page+(size_t)id-1,site) : NULL;
}

static int callJump(xide_language_view* v,int declaration)
{
 struct xide_call_view* r=v->calls;
 if(r->kind || !r->depth || !callsCurrent(v) || !referenceReady(v))return 0;
 size_t site=SIZE_MAX;
 const xide_call_group* peer=callSelected(r,&site);
 const xvalue* item=peer ? peer->item : r->history[r->depth-1];
 const xvalue* range=get(item,"selectionRange");
 if(peer && !declaration && site!=SIZE_MAX){
  range=xrtValueArrayGet(peer->sites,site);
  if(r->direction==XIDE_CALL_OUTGOING)item=r->history[r->depth-1];
 }
 char* path=xideLspUriToPath(string(get(item,"uri")),NULL);
 if(!path)return 0;
 document_binding* binding=inputPath(v,path);
 int consistent=(binding!=NULL)==(openPath(v->app,path)!=NULL);
 free(path);
 xvalue* job=xrtValueObject();
 int okay=consistent && job && item && range && xrtValueObjectSet(job,sv("item"),item) &&
          xrtValueObjectSet(job,sv("range"),range) &&
          (!binding || (binding->textValue && xrtValueObjectSet(job,sv("text"),binding->textValue))) &&
          xideReferenceDecoderLocal(r->decoder,r->serial+1,hierarchyDecodeKind(r,XIDE_CALL_JUMP),job);
 if(!okay){xrtValueRelease(job);return 0;}
 callBegin(v,XIDE_CALL_JUMP);
 return 1;
}

static int callEvent(xui_widget widget,const xui_event_t* event,void* user)
{
 xide_app* app=user;
 xide_language_view* v=app->languageView;
 struct xide_call_view* r=v->calls;
 if(event->iPhase==XUI_EVENT_PHASE_TARGET){
  if(event->iType==XUI_EVENT_KEY_DOWN && event->iKey==XUI_KEY_ESCAPE && r->kind){
   callDiscard(v,"层级查询已取消。");return XUI_EVENT_DISPATCH_STOP;
  }
  if(!r->kind && r->depth && callsCurrent(v) &&
     (event->iType==XUI_EVENT_POINTER_DOUBLE_CLICK || (event->iType==XUI_EVENT_KEY_DOWN && event->iKey==XUI_KEY_ENTER))){
   size_t site=SIZE_MAX;
   const xide_call_group* peer=callSelected(r,&site);
   if(peer && site!=SIZE_MAX){if(callJump(v,0))return XUI_EVENT_DISPATCH_STOP;}
   else if(peer && r->depth<CALL_HISTORY){
    r->history[r->depth++]=xrtValueRetain((xvalue*)peer->item);callBegin(v,r->direction);return XUI_EVENT_DISPATCH_STOP;
   }else if(peer){callMessage(v,"已到达可保留的展开层数。");return XUI_EVENT_DISPATCH_STOP;}
  }
 }
 xui_widget_event_proc handler=event->iType==XUI_EVENT_KEY_DOWN?r->treeKey:r->treeDouble;
 return handler?handler(widget,event,event->iType==XUI_EVENT_KEY_DOWN?r->treeKeyUser:r->treeDoubleUser):XUI_OK;
}

static void callClicked(xui_widget widget,void* user)
{
 xide_app* app=user;
 xide_language_view* v=app->languageView;
 struct xide_call_view* r=v->calls;
 if(widget==r->cancel){callDiscard(v,"层级查询已取消。");return;}
 if(r->kind || !r->depth || !callsCurrent(v))return;
 if(widget==r->jump){if(!callJump(v,1))callMessage(v,"无法核对所选声明。");}
 else if(widget==r->back && r->depth>1){xrtValueRelease(r->history[--r->depth]);callBegin(v,r->direction);}
 else if(widget==r->incoming || widget==r->outgoing){
  r->direction=widget==r->incoming?XIDE_CALL_INCOMING:XIDE_CALL_OUTGOING;callBegin(v,r->direction);
 }else if(widget==r->previous || widget==r->next){
  const xide_call_result* list=callList(r);
  if(widget==r->previous && r->page>=CALL_PAGE)r->page-=CALL_PAGE;
  if(widget==r->next && list && list->rows>r->page+CALL_PAGE)r->page+=CALL_PAGE;
  callRows(v);callButtons(v);
 }
}

static int createCalls(xide_app* app)
{
 xide_language_view* v=app->languageView;
 struct xide_call_view* r=calloc(1,sizeof(*r));
 if(!r)return XUI_ERROR_OUT_OF_MEMORY;
 v->calls=r;
#define CALL_TRY(call) do{int code=(call);if(code!=XUI_OK)return code;}while(0)
 xui_widget bar;
 CALL_TRY(xuiWidgetCreate(app->context,&r->panel));
 CALL_TRY(xuiWidgetSetLayoutType(r->panel,XUI_LAYOUT_COLUMN));
 CALL_TRY(xuiWidgetSetGap(r->panel,4));
 CALL_TRY(xuiWidgetSetPadding(r->panel,(xui_thickness_t){4,4,4,4}));
 CALL_TRY(xuiWidgetCreate(app->context,&bar));
 CALL_TRY(xuiWidgetSetLayoutType(bar,XUI_LAYOUT_ROW));
 CALL_TRY(xuiWidgetSetGap(bar,6));
 CALL_TRY(xuiWidgetSetSizeMode(bar,XUI_SIZE_FILL,XUI_SIZE_FIXED));
 CALL_TRY(xuiWidgetSetPreferredSize(bar,(xui_vec2_t){0,30}));
 CALL_TRY(xuiWidgetAddChild(r->panel,bar));
 xui_widget* buttons[]={&r->incoming,&r->outgoing,&r->back,&r->jump,&r->previous,&r->next,&r->cancel};
 const char* titles[]={"调用者","被调用者","返回","转到声明","上一页","下一页","取消"};
 for(size_t i=0;i<sizeof(buttons)/sizeof(*buttons);++i){
  xui_button_desc_t button={.iSize=sizeof(button),.pFont=app->uiFont,.sText=titles[i]};
  CALL_TRY(xuiButtonCreate(app->context,buttons[i],&button));
  CALL_TRY(xuiWidgetSetSizeMode(*buttons[i],XUI_SIZE_FIXED,XUI_SIZE_FILL));
  CALL_TRY(xuiWidgetSetPreferredSize(*buttons[i],(xui_vec2_t){i==1||i==3?88:64,30}));
  CALL_TRY(xuiButtonSetClick(*buttons[i],callClicked,app));
  CALL_TRY(xuiWidgetAddChild(bar,*buttons[i]));
 }
 xui_label_desc_t label={.iSize=sizeof(label),.pFont=app->uiFont,.sText="双击或按 Enter 展开函数、跳转调用点。"};
 CALL_TRY(xuiLabelCreate(app->context,&r->status,&label));
 CALL_TRY(xuiWidgetSetSizeMode(r->status,XUI_SIZE_FILL,XUI_SIZE_FIXED));
 CALL_TRY(xuiWidgetSetPreferredSize(r->status,(xui_vec2_t){0,24}));
 CALL_TRY(xuiWidgetAddChild(r->panel,r->status));
 xui_tree_view_desc_t tree={.iSize=sizeof(tree),.pFont=app->uiFont,.fItemHeight=26,.fPadding=4,.fIndent=16};
 CALL_TRY(xuiTreeViewCreate(app->context,&r->tree,&tree));
 CALL_TRY(xuiWidgetSetAccessibleName(r->tree,"调用层级结果"));
 CALL_TRY(xuiWidgetSetSizeMode(r->tree,XUI_SIZE_FILL,XUI_SIZE_FILL));
 CALL_TRY(xuiWidgetAddChild(r->panel,r->tree));
 CALL_TRY(xuiWidgetGetEventHandler(r->tree,XUI_EVENT_KEY_DOWN,&r->treeKey,&r->treeKeyUser));
 CALL_TRY(xuiWidgetGetEventHandler(r->tree,XUI_EVENT_POINTER_DOUBLE_CLICK,&r->treeDouble,&r->treeDoubleUser));
 CALL_TRY(xuiWidgetSetEventHandler(r->tree,XUI_EVENT_POINTER_DOUBLE_CLICK,callEvent,app));
 CALL_TRY(xuiWidgetSetEventHandler(r->tree,XUI_EVENT_KEY_DOWN,callEvent,app));
 app->panels[XIDE_CALLS]=r->panel;
 callRows(v);callButtons(v);
 return XUI_OK;
#undef CALL_TRY
}
