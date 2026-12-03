static int selectionCurrent(xide_language_view* v)
{
 const document_edit_intent* input=&v->selection.input;
 xide_document* document=v->app->activeDocument;
 xui_code_selection_t state={0};
 return input->action && document && document->id==input->document &&
        document->revision==input->revision &&
        documentSelection(v->app,&state) &&
        xuiCodeDocumentGetVersion(xuiCodeEditGetDocument(document->editor))==input->version &&
        state.iAnchorOffset==input->anchor && state.iCaretOffset==input->caret;
}

static void clearSelectionHistory(xide_language_view* v)
{
 cancelQuery(v,v->selection.input.request);
 v->selection.input=(document_edit_intent){0};
 v->selection.count=v->selection.index=0;
}

static document_binding* selectionBinding(xide_language_view* v)
{
 if(!selectionCurrent(v) || v->syncMode)return NULL;
 xide_document* document=v->app->activeDocument;
 document_binding* binding=inputPath(v,document->path);
 return binding && binding->document==document && bindingRevisionCurrent(binding) &&
        binding->version==v->selection.input.version && binding->wireVersion>0 ? binding : NULL;
}

static int sendSelection(xide_language_view* v,const document_binding* binding)
{
 document_edit_intent* input=&v->selection.input;
 xui_code_document document=xuiCodeEditGetDocument(v->app->activeDocument->editor);
 int offset=input->anchor<input->caret ? input->anchor : input->caret;
 xvalue *params=xrtValueObject(),*item=xrtValueObject(),*positions=xrtValueArray();
 xvalue* position=documentPositionValue(document,offset);
 int okay=params && item && positions && position && v->nextId<INT_MAX &&
     put(item,"uri",xrtValueString(sv(binding->uri))) &&
     put(params,"version",xrtValueInt(binding->wireVersion)) &&
     xrtValueArrayAppend(positions,position) &&
     xrtValueObjectSet(params,sv("textDocument"),item) &&
     xrtValueObjectSet(params,sv("positions"),positions);
 xrtValueRelease(position);
 xrtValueRelease(positions);
 xrtValueRelease(item);
 if(!okay){xrtValueRelease(params);return 0;}
 input->wireVersion=binding->wireVersion;
 input->request=++v->nextId;
 return sendMessage(v,"textDocument/selectionRange",params,input->request);
}

static int selectionPosition(const xvalue* value,xide_lsp_position* position)
{
 return number(get(value,"line"),&position->line) &&
        number(get(value,"character"),&position->character);
}

static int decodeSelection(selection_history* history,xui_code_document document,const xvalue* result)
{
 if(xrtValueType(result)!=XVALUE_ARRAY || xideMetaCount(result)!=1)return 0;
 xide_lsp_position points[2*XIDE_SELECTION_DEPTH];
 const xvalue* node=xrtValueArrayGet(result,0);
 size_t depth=0;
 for(;node;node=get(node,"parent")) {
  if(depth==XIDE_SELECTION_DEPTH || xrtValueType(node)!=XVALUE_OBJECT)return 0;
  const xvalue* range=get(node,"range");
  if(!selectionPosition(get(range,"start"),&points[XIDE_SELECTION_DEPTH-1-depth]) ||
     !selectionPosition(get(range,"end"),&points[XIDE_SELECTION_DEPTH+depth]))return 0;
  ++depth;
 }
 if(!depth || !xideCodeDocumentLspToOffsets(document,points+XIDE_SELECTION_DEPTH-depth,2*depth))return 0;

 const document_edit_intent* input=&history->input;
 int reversed=input->anchor>input->caret;
 int first=reversed ? input->caret : input->anchor;
 int last=reversed ? input->anchor : input->caret;
 int innerStart=points[XIDE_SELECTION_DEPTH-1].offset;
 int innerEnd=points[XIDE_SELECTION_DEPTH].offset;
 if(first<innerStart || first>innerEnd)return 0;
 size_t count=1;
 history->steps[0]=(selection_span){input->anchor,input->caret};
 for(size_t i=0;i<depth;++i) {
  int start=points[XIDE_SELECTION_DEPTH-1-i].offset;
  int end=points[XIDE_SELECTION_DEPTH+i].offset;
  if(i && start==innerStart && end==innerEnd)return 0;
  innerStart=start;
  innerEnd=end;
  if(end<last || (start==first && end==last))continue;
  history->steps[count++]=reversed ? (selection_span){end,start} : (selection_span){start,end};
 }
 history->count=count;
 return 1;
}

static int applySelectionStep(xide_language_view* v,size_t index)
{
 xui_widget editor=v->app->activeDocument->editor;
 xui_code_document document=xuiCodeEditGetDocument(editor);
 selection_span span=v->selection.steps[index];
 if(xuiCodeSelectionSetRange(xuiCodeEditGetSelection(editor),document,span.anchor,span.caret)!=XUI_OK)return 0;
 v->selection.index=index;
 v->selection.input.anchor=span.anchor;
 v->selection.input.caret=span.caret;
 xuiCodeEditEnsureCaretVisible(editor);
 xgeRenderRequest();
 return 1;
}

static void receiveSelection(xide_language_view* v,const xvalue* result,const xvalue* error)
{
 selection_history* history=&v->selection;
 history->input.request=0;
 document_binding* binding=selectionBinding(v);
 if(!binding || binding->wireVersion!=history->input.wireVersion || GetTickCount64()>=history->input.deadline) {
  clearSelectionHistory(v);
  return;
 }
 xui_code_document document=xuiCodeEditGetDocument(v->app->activeDocument->editor);
 if(error || !decodeSelection(history,document,result) ||
    (history->count>1 && !applySelectionStep(v,1))) {
  clearSelectionHistory(v);
  documentEditStatus(v,"无法获取当前文档的语法选区。");
 }
}

static void pollSelection(xide_language_view* v)
{
 selection_history* history=&v->selection;
 if(!history->input.action)return;
 if(!selectionCurrent(v)){clearSelectionHistory(v);return;}
 if(history->count)return;
 const char* status=NULL;
 if(v->initialized && !v->selectionSupported)status="当前语言服务不支持语法选区。";
 else if(GetTickCount64()>=history->input.deadline)status="查询语法选区超时，请重试。";
 else if(!history->input.request && v->initialized) {
  document_binding* binding=selectionBinding(v);
  /* The stdio queue sends didOpen/didChange first. The server checks the
     version in the selection request against the open document. */
  if(binding && !sendSelection(v,binding))status="无法向语言服务查询语法选区。";
 }
 if(status){clearSelectionHistory(v);documentEditStatus(v,status);}
 else xgeRenderRequestAfter(.025f);
}

int xideLanguageViewCanSelectSyntax(xide_app* app,int action)
{
 xide_language_view* v=app ? app->languageView : NULL;
 if(!v)return 0;
 const selection_history* history=&v->selection;
 if(history->count && selectionCurrent(v)) {
  return action==XIDE_ACTION_EXPAND_SELECTION ? history->index+1<history->count :
         action==XIDE_ACTION_SHRINK_SELECTION && history->index>0;
 }
 xui_code_selection_t state={0};
 return action==XIDE_ACTION_EXPAND_SELECTION && (!history->input.action || !selectionCurrent(v)) &&
        !v->busy && !v->format.action && !v->quickFix.input.action &&
        (!v->initialized || v->selectionSupported) &&
        documentSelection(app,&state) && xideTaskViewCompiler(app);
}

int xideLanguageViewSelectSyntaxAction(xide_app* app,int action)
{
 if(!xideLanguageViewCanSelectSyntax(app,action))return 0;
 xide_language_view* v=app->languageView;
 selection_history* history=&v->selection;
 if(history->count && selectionCurrent(v)) {
  size_t index=action==XIDE_ACTION_EXPAND_SELECTION ? history->index+1 : history->index-1;
  return applySelectionStep(v,index);
 }
 clearSelectionHistory(v);
 xide_document* document=app->activeDocument;
 xui_code_selection_t state={0};
 if(!documentSelection(app,&state) || (!readySymbols(app) && !prepareSymbolsDocument(app,document)))return 0;
 history->input=(document_edit_intent){.document=document->id,.revision=document->revision,
     .deadline=GetTickCount64()+FORMAT_WAIT_MS,
     .version=xuiCodeDocumentGetVersion(xuiCodeEditGetDocument(document->editor)),
     .action=action,.anchor=state.iAnchorOffset,.caret=state.iCaretOffset};
 pollSelection(v);
 return 1;
}
