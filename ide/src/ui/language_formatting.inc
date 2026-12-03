#define FORMAT_EDIT_LIMIT 8192u
#define FORMAT_TEXT_LIMIT (512u * 1024u)
#define FORMAT_WAIT_MS 10000u

typedef struct format_edit {
 int start,end;
 xstrview text;
} format_edit;

static int formatProvider(const xvalue* capabilities,const char* name)
{
 const xvalue* capability=get(capabilities,name);
 bool enabled=false;
 return (xideMetaBool(capability,&enabled) && enabled) ||
        (capability && xrtValueType(capability)==XVALUE_OBJECT);
}

static int formatSupported(const xide_language_view* v,int action)
{
 return action==XIDE_ACTION_FORMAT_SELECTION ? v->formatSelectionSupported : v->formatDocumentSupported;
}

static int documentSelection(xide_app* app,xui_code_selection_t* selection)
{
 xide_document* d=app->activeDocument;
 xide_language_view* v=app->languageView;
 if(!namedXlang(d) || strcmp(d->language,"xlang") || snapshotConflict(d) ||
    v->sourceToken || v->sourceDrain ||
    xideDocumentsSourcesHeld(&app->documents) || xideSourceJobsHeld(&app->sourceJobs)) return 0;
 for(semantic_editor_binding* b=v->bindings;b;b=b->next)
  if(b->editor==d->editor && b->composing) return 0;
 xui_code_selection_model model=xuiCodeEditGetSelection(d->editor);
 return xuiCodeSelectionGetCount(model)==1 && xuiCodeSelectionGetState(model,selection)==XUI_OK;
}

static int documentEditSelection(xide_app* app,int action,xui_code_selection_t* selection)
{
 return documentSelection(app,selection) && !xuiCodeEditIsReadonly(app->activeDocument->editor) &&
        (action!=XIDE_ACTION_FORMAT_SELECTION || selection->iAnchorOffset!=selection->iCaretOffset);
}

int xideLanguageViewCanFormat(xide_app* app,int action)
{
 xide_language_view* v=app ? app->languageView : NULL;
 xui_code_selection_t selection={0};
 return v && !v->format.action && !v->quickFix.input.action && !v->busy &&
        (!v->initialized || formatSupported(v,action)) &&
        documentEditSelection(app,action,&selection) && xideTaskViewCompiler(app);
}

static int documentEditCurrent(xide_language_view* v,const document_edit_intent* intent)
{
 xide_app* app=v->app;
 xui_code_selection_t selection={0};
 xide_document* d=app->activeDocument;
 return intent->action && d && d->id==intent->document && d->revision==intent->revision &&
        xideDocumentsSourceEpoch(&app->documents)==intent->sourceEpoch &&
        documentEditSelection(app,intent->action,&selection) &&
        selection.iAnchorOffset==intent->anchor && selection.iCaretOffset==intent->caret &&
        xuiCodeDocumentGetVersion(xuiCodeEditGetDocument(d->editor))==intent->version;
}

static void documentEditStatus(xide_language_view* v,const char* status)
{
 snprintf(v->message,sizeof(v->message),"%s",status);
 xuiStatusBarSetItemText(v->app->statusBar,0,v->message);
 xgeRenderRequest();
}

static xvalue* documentPositionValue(xui_code_document document,int offset)
{
 int line=0,character=0;
 if(!xideCodeDocumentOffsetToLsp(document,offset,&line,&character)) return NULL;
 xvalue* value=xrtValueObject();
 if(value && put(value,"line",xrtValueInt(line)) && put(value,"character",xrtValueInt(character))) return value;
 xrtValueRelease(value);
 return NULL;
}

static int sendFormat(xide_language_view* v,document_binding* binding)
{
 xide_document* d=v->app->activeDocument;
 document_edit_intent* intent=&v->format;
 int selection=intent->action==XIDE_ACTION_FORMAT_SELECTION;
 int columns=xuiCodeEditGetIndentColumns(d->editor);
 xvalue *params=xrtValueObject(),*item=xrtValueObject(),*options=xrtValueObject(),*range=NULL;
 int okay=params && item && options && v->nextId<INT_MAX &&
  put(item,"uri",xrtValueString(sv(binding->uri))) &&
  put(params,"version",xrtValueInt(binding->wireVersion)) &&
  put(options,"tabSize",xrtValueInt(columns>=1 && columns<=32 ? columns : 4)) &&
  put(options,"insertSpaces",xrtValueBool(xuiCodeEditGetExpandTabs(d->editor)!=0)) &&
  put(options,"trimTrailingWhitespace",xrtValueBool(true));
 if(okay){okay=put(params,"textDocument",item);item=NULL;}
 if(okay){okay=put(params,"options",options);options=NULL;}
 if(okay && selection) {
  int left=intent->anchor<intent->caret ? intent->anchor : intent->caret;
  int right=intent->anchor>intent->caret ? intent->anchor : intent->caret;
  xui_code_document document=xuiCodeEditGetDocument(d->editor);
  range=xrtValueObject();
  okay=range && put(range,"start",documentPositionValue(document,left)) &&
                put(range,"end",documentPositionValue(document,right));
  if(okay){okay=put(params,"range",range);range=NULL;}
 }
 xrtValueRelease(range);
 xrtValueRelease(item);
 xrtValueRelease(options);
 if(!okay){xrtValueRelease(params);return 0;}
 intent->wireVersion=binding->wireVersion;
 intent->request=++v->nextId;
 return sendMessage(v,selection ? "textDocument/rangeFormatting" : "textDocument/formatting",params,intent->request);
}

static void pollFormat(xide_language_view* v)
{
 document_edit_intent* intent=&v->format;
 if(!intent->action) return;
 const char* status=NULL;
 if(!documentEditCurrent(v,intent)) status="文档或选区已变化，已取消格式化。";
 else if(v->initialized && !formatSupported(v,intent->action)) status="当前语言服务不支持此格式化操作。";
 else if(GetTickCount64()>=intent->deadline) status="格式化超时，请重试。";
 else if(!intent->request && readySymbols(v->app)) {
  document_binding* binding=inputPath(v,v->app->activeDocument->path);
  if(!binding || binding->id!=intent->document || binding->revision!=intent->revision ||
     binding->version!=intent->version || !sendFormat(v,binding)) status="无法向语言服务发送格式化请求。";
 }
 if(status) {
  cancelQuery(v,intent->request);
  *intent=(document_edit_intent){0};
  documentEditStatus(v,status);
 } else xgeRenderRequestAfter(.025f);
}

int xideLanguageViewFormatAction(xide_app* app,int action)
{
 if(!xideLanguageViewCanFormat(app,action)) return 0;
 xide_language_view* v=app->languageView;
 xide_document* d=app->activeDocument;
 xui_code_selection_t selection={0};
 if(!documentEditSelection(app,action,&selection) || !prepareSymbolsDocument(app,d)) {
  documentEditStatus(v,"无法准备要格式化的 xlang 文档。");
  return 0;
 }
 v->format=(document_edit_intent){.document=d->id,.revision=d->revision,
  .sourceEpoch=xideDocumentsSourceEpoch(&app->documents),.deadline=GetTickCount64()+FORMAT_WAIT_MS,
  .version=xuiCodeDocumentGetVersion(xuiCodeEditGetDocument(d->editor)),
  .action=action,.anchor=selection.iAnchorOffset,.caret=selection.iCaretOffset};
 documentEditStatus(v,"正在格式化 xlang 代码…");
 pollFormat(v);
 return 1;
}

static int formatOffset(xui_code_document document,const xvalue* position,int* offset)
{
 int line=0,character=0;
 return number(get(position,"line"),&line) && number(get(position,"character"),&character) &&
        xideCodeDocumentLspToOffset(document,line,character,offset);
}

static int formatWhitespace(xstrview text)
{
 for(size_t i=0;i<text.Size;++i)
  if(text.Data[i]!=' ' && text.Data[i]!='\t' && text.Data[i]!='\n') return 0;
 return 1;
}

static int mapFormatOffset(const format_edit* edits,size_t count,int offset,int right)
{
 int delta=0;
 for(size_t i=0;i<count;++i) {
  const format_edit* edit=edits+i;
  if(offset<edit->start) break;
  if(offset<edit->end || (offset==edit->start && !right))
   return edit->start+delta+(right ? (int)edit->text.Size : 0);
  delta+=(int)edit->text.Size-(edit->end-edit->start);
 }
 return offset+delta;
}

/* Validate the entire response before staging an atomic XUI undo record. */
static int commitFormat(xide_language_view* v,const document_edit_intent* intent,const xvalue* result,size_t count)
{
 xide_document* d=v->app->activeDocument;
 xui_widget editor=d->editor;
 xui_code_document document=xuiCodeEditGetDocument(editor);
 int from=0,to=xuiCodeDocumentGetLength(document);
 if(intent->action==XIDE_ACTION_FORMAT_SELECTION) {
  from=intent->anchor<intent->caret ? intent->anchor : intent->caret;
  to=intent->anchor>intent->caret ? intent->anchor : intent->caret;
 }
 format_edit* edits=xrtCalloc(count,sizeof(*edits));
 if(!edits) return 0;
 const char* before=xuiCodeDocumentGetText(document);
 size_t inserted=0,removed=0;
 int okay=before && to>=0;
 for(size_t i=0;okay && i<count;++i) {
  format_edit* edit=edits+i;
  const xvalue* item=xrtValueArrayGet(result,i);
  const xvalue* range=get(item,"range");
  okay=formatOffset(document,get(range,"start"),&edit->start) &&
       formatOffset(document,get(range,"end"),&edit->end) &&
       edit->start>=from && edit->end>=edit->start && edit->end<=to &&
       (!i || (edit->start>=edits[i-1].end && edit->start>edits[i-1].start)) &&
       xideMetaString(get(item,"newText"),&edit->text) && edit->text.Size<=FORMAT_TEXT_LIMIT-inserted &&
       formatWhitespace(edit->text) &&
       formatWhitespace((xstrview){before+edit->start,(size_t)(edit->end-edit->start)});
  if(okay){inserted+=edit->text.Size;removed+=(size_t)(edit->end-edit->start);}
 }
 char* after=NULL;
 bool committed=false;
 if(okay) {
  size_t length=(size_t)xuiCodeDocumentGetLength(document);
  size_t output=length-removed+inserted;
  after=xrtMalloc(output+1);
  if(after) {
   size_t at=0,written=0;
   for(size_t i=0;i<count;++i) {
    size_t unchanged=(size_t)edits[i].start-at;
    memcpy(after+written,before+at,unchanged);
    written+=unchanged;
    if(edits[i].text.Size) memcpy(after+written,edits[i].text.Data,edits[i].text.Size);
    written+=edits[i].text.Size;
    at=(size_t)edits[i].end;
   }
   memcpy(after+written,before+at,length-at);
   after[output]=0;
   xui_code_document_batch_item_t item={.pDocument=document,.iChangeVersion=xuiCodeDocumentGetChangeVersion(document),
    .Before={before,length},.After={after,output}};
   xui_code_document_batch batch=NULL;
   if(xuiCodeDocumentBatchPrepare(&item,1,0,&batch)==XUI_OK) {
    int anchor=mapFormatOffset(edits,count,intent->anchor,intent->anchor>=intent->caret);
    int caret=mapFormatOffset(edits,count,intent->caret,intent->caret>=intent->anchor);
    xuiCodeDocumentBatchCommit(batch,&committed);
    xuiCodeDocumentBatchDestroy(batch);
    if(committed && v->app->activeDocument==d && d->open && d->id==intent->document && d->editor==editor) {
     xuiCodeSelectionSetRange(xuiCodeEditGetSelection(editor),document,anchor,caret);
     xuiCodeEditEnsureCaretVisible(editor);
    }
   }
  }
 }
 xrtFree(after);
 xrtFree(edits);
 return committed;
}

static void applyFormat(xide_language_view* v,const xvalue* result,const xvalue* error)
{
 document_edit_intent intent=v->format;
 int live=documentEditCurrent(v,&intent) && !v->syncMode && GetTickCount64()<intent.deadline;
 document_binding* binding=live ? inputPath(v,v->app->activeDocument->path) : NULL;
 v->format=(document_edit_intent){0};
 if(!binding || binding->id!=intent.document || binding->revision!=intent.revision ||
    binding->version!=intent.version || binding->wireVersion!=intent.wireVersion) {
  documentEditStatus(v,"格式化结果已过期，已保留当前内容。");
  return;
 }
 if(error || !result || (xrtValueType(result)!=XVALUE_ARRAY && xrtValueType(result)!=XVALUE_NULL)) {
  documentEditStatus(v,"语言服务未能完成格式化。");
  return;
 }
 size_t count=xideMetaCount(result);
 if(!count) documentEditStatus(v,"格式化未产生修改。");
 else if(count<=FORMAT_EDIT_LIMIT && commitFormat(v,&intent,result,count)) documentEditStatus(v,"xlang 格式化完成。");
 else documentEditStatus(v,"无法应用格式化结果，已保留当前内容。");
}
