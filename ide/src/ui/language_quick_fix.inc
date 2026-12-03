static int quickFixAdvertise(xvalue* capabilities,xvalue* document)
{
 xvalue *workspace=xrtValueObject(),*edit=xrtValueObject(),*action=xrtValueObject(),
        *literal=xrtValueObject(),*kind=xrtValueObject(),*values=xrtValueArray(),
        *quick=xrtValueString(sv("quickfix"));
 int okay=workspace && edit && action && literal && kind && values && quick &&
    xrtValueArrayAppend(values,quick) && xrtValueObjectSet(kind,sv("valueSet"),values) &&
    xrtValueObjectSet(literal,sv("codeActionKind"),kind) &&
    xrtValueObjectSet(action,sv("codeActionLiteralSupport"),literal) &&
    xrtValueObjectSet(document,sv("codeAction"),action) &&
    put(edit,"documentChanges",xrtValueBool(true)) &&
    xrtValueObjectSet(workspace,sv("workspaceEdit"),edit) &&
    xrtValueObjectSet(capabilities,sv("workspace"),workspace);
 xrtValueRelease(quick);xrtValueRelease(values);xrtValueRelease(kind);xrtValueRelease(literal);
 xrtValueRelease(action);xrtValueRelease(edit);xrtValueRelease(workspace);
 return okay;
}

static int quickFixCapability(const xvalue* capabilities)
{
 if(!formatProvider(capabilities,"codeActionProvider"))return 0;
 const xvalue* kinds=get(get(capabilities,"codeActionProvider"),"codeActionKinds");
 if(!kinds)return 1;
 if(xrtValueType(kinds)!=XVALUE_ARRAY)return 0;
 for(size_t i=0;i<xideMetaCount(kinds);++i){
  if(formatted(xrtValueArrayGet(kinds,i),"quickfix"))return 1;
 }
 return 0;
}

int xideLanguageViewCanQuickFix(xide_app* app)
{
 xide_language_view* v=app ? app->languageView : NULL;
 xui_code_selection_t selection={0};
 return v && !v->quickFix.input.action && !v->format.action && !v->busy &&
        (!v->initialized || v->quickFixSupported) &&
        documentEditSelection(app,XIDE_ACTION_QUICK_FIX,&selection) && xideTaskViewCompiler(app);
}

static document_binding* quickFixBinding(xide_language_view* v,const document_edit_intent* intent)
{
 if(!documentEditCurrent(v,intent) || v->syncMode)return NULL;
 document_binding* binding=inputPath(v,v->app->activeDocument->path);
 return binding && binding->id==intent->document && binding->revision==intent->revision &&
        binding->version==intent->version ? binding : NULL;
}

static int sendQuickFix(xide_language_view* v,document_binding* binding)
{
 document_edit_intent* intent=&v->quickFix.input;
 xui_code_document document=xuiCodeEditGetDocument(v->app->activeDocument->editor);
 int first=intent->anchor<intent->caret ? intent->anchor : intent->caret;
 int last=intent->anchor>intent->caret ? intent->anchor : intent->caret;
 xvalue *params=xrtValueObject(),*item=xrtValueObject(),*range=xrtValueObject(),
        *context=xrtValueObject(),*kinds=xrtValueArray(),*kind=xrtValueString(sv("quickfix"));
 int okay=params && item && range && context && kinds && kind && v->nextId<INT_MAX &&
    put(item,"uri",xrtValueString(sv(binding->uri))) &&
    put(params,"version",xrtValueInt(binding->wireVersion)) &&
    put(range,"start",documentPositionValue(document,first)) && put(range,"end",documentPositionValue(document,last)) &&
    put(context,"diagnostics",xrtValueArray()) && put(context,"triggerKind",xrtValueInt(1)) &&
    xrtValueArrayAppend(kinds,kind) && xrtValueObjectSet(context,sv("only"),kinds) &&
    xrtValueObjectSet(params,sv("textDocument"),item) && xrtValueObjectSet(params,sv("range"),range) &&
    xrtValueObjectSet(params,sv("context"),context);
 xrtValueRelease(kind);xrtValueRelease(kinds);xrtValueRelease(context);xrtValueRelease(range);xrtValueRelease(item);
 if(!okay){xrtValueRelease(params);return 0;}
 intent->wireVersion=binding->wireVersion;
 intent->request=++v->nextId;
 return sendMessage(v,"textDocument/codeAction",params,intent->request);
}

static void finishQuickFix(xide_language_view* v,const char* status)
{
 cancelQuery(v,v->quickFix.input.request);
 v->quickFix=(quick_fix_intent){0};
 documentEditStatus(v,status);
}

static void pollQuickFix(xide_language_view* v)
{
 document_edit_intent* intent=&v->quickFix.input;
 if(!intent->action || v->quickFix.awaitingAnswer)return;
 if(!documentEditCurrent(v,intent))finishQuickFix(v,"文档或选区已变化，已取消快速修复。");
 else if(v->initialized && !v->quickFixSupported)finishQuickFix(v,"当前语言服务不支持快速修复。");
 else if(GetTickCount64()>=intent->deadline)finishQuickFix(v,"查询快速修复超时，请重试。");
 else if(!intent->request && readySymbols(v->app)) {
  document_binding* binding=quickFixBinding(v,intent);
  if(!binding || !sendQuickFix(v,binding))finishQuickFix(v,"无法向语言服务查询快速修复。");
 }
 if(v->quickFix.input.action)xgeRenderRequestAfter(.025f);
}

int xideLanguageViewQuickFixAction(xide_app* app,int action)
{
 if(action!=XIDE_ACTION_QUICK_FIX || !xideLanguageViewCanQuickFix(app))return 0;
 xide_language_view* v=app->languageView;
 xide_document* d=app->activeDocument;
 xui_code_selection_t selection={0};
 if(!documentEditSelection(app,action,&selection) || !prepareSymbolsDocument(app,d)){
  documentEditStatus(v,"无法同步当前 xlang 文档。");
  return 0;
 }
 v->quickFix=(quick_fix_intent){.input={.document=d->id,.revision=d->revision,
    .sourceEpoch=xideDocumentsSourceEpoch(&app->documents),.deadline=GetTickCount64()+FORMAT_WAIT_MS,
    .version=xuiCodeDocumentGetVersion(xuiCodeEditGetDocument(d->editor)),
    .action=action,.anchor=selection.iAnchorOffset,.caret=selection.iCaretOffset}};
 documentEditStatus(v,"正在查询快速修复…");
 pollQuickFix(v);
 return 1;
}

static void quickFixAnswered(xide_app* app,int answer)
{
 xide_language_view* v=app->languageView;
 if(!v || !v->quickFix.awaitingAnswer)return;
 quick_fix_intent fix=v->quickFix;
 document_binding* binding=quickFixBinding(v,&fix.input);
 v->quickFix=(quick_fix_intent){0};
 if(answer!=XUI_MSGBOX_RESULT_OK){documentEditStatus(v,"已取消快速修复。");return;}
 if(!binding || binding->wireVersion!=fix.input.wireVersion){
  documentEditStatus(v,"快速修复已过期，已保留当前内容。");return;
 }
 xide_document* d=app->activeDocument;
 xui_widget editor=d->editor;
 xui_code_document document=xuiCodeEditGetDocument(editor);
 if(xuiCodeDocumentBeginEdit(document)!=XUI_OK){documentEditStatus(v,"无法开始快速修复编辑。");return;}
 int changed=xuiCodeDocumentReplace(document,fix.start,fix.end,fix.replacement)==XUI_OK;
 xuiCodeDocumentEndEdit(document);
 if(changed && app->activeDocument==d && d->open && d->id==fix.input.document && d->editor==editor){
  int caret=fix.start+(int)strlen(fix.replacement);
  xuiCodeSelectionSetRange(xuiCodeEditGetSelection(editor),document,caret,caret);
  xuiCodeEditEnsureCaretVisible(editor);
 }
 documentEditStatus(v,changed ? "快速修复已应用。" : "无法应用快速修复，已保留当前内容。");
}

static const char* decodeQuickFix(quick_fix_intent* fix,const document_binding* binding,xui_code_document document,
                                  const xvalue* result)
{
 const xvalue* action=xrtValueArrayGet(result,0);
 const char* title=boundedString(get(action,"title"),160);
 const xvalue* edit=get(action,"edit"),*changes=get(edit,"documentChanges");
 if(!title || !*title || strpbrk(title,"\r\n") || !formatted(get(action,"kind"),"quickfix") ||
    get(action,"command") || get(action,"disabled") || get(edit,"changes") ||
    xrtValueType(changes)!=XVALUE_ARRAY || xideMetaCount(changes)!=1)return NULL;
 const xvalue* documentEdit=xrtValueArrayGet(changes,0);
 const xvalue *target=get(documentEdit,"textDocument"),*edits=get(documentEdit,"edits");
 int version=0;
 if(!formatted(get(target,"uri"),binding->uri) || !number(get(target,"version"),&version) ||
    version!=fix->input.wireVersion || xrtValueType(edits)!=XVALUE_ARRAY || xideMetaCount(edits)!=1)return NULL;
 const xvalue* textEdit=xrtValueArrayGet(edits,0);
 const xvalue* range=get(textEdit,"range");
 xstrview replacement={0};
 if(!formatOffset(document,get(range,"start"),&fix->start) ||
    !formatOffset(document,get(range,"end"),&fix->end) ||
    fix->end<fix->start || (size_t)(fix->end-fix->start)>=sizeof(fix->replacement) ||
    !xideMetaString(get(textEdit,"newText"),&replacement) || replacement.Size>=sizeof(fix->replacement) ||
    !xrtUtf8Valid(replacement,NULL) || memchr(replacement.Data,0,replacement.Size) ||
    memchr(replacement.Data,'\r',replacement.Size) || (fix->start==fix->end && !replacement.Size))return NULL;
 if(replacement.Size)memcpy(fix->replacement,replacement.Data,replacement.Size);
 fix->replacement[replacement.Size]=0;
 return title;
}

static void receiveQuickFix(xide_language_view* v,const xvalue* result,const xvalue* error)
{
 quick_fix_intent* fix=&v->quickFix;
 fix->input.request=0;
 document_binding* binding=quickFixBinding(v,&fix->input);
 if(!binding || binding->wireVersion!=fix->input.wireVersion || GetTickCount64()>=fix->input.deadline){
  finishQuickFix(v,"快速修复已过期，已保留当前内容。");return;
 }
 if(error || xrtValueType(result)!=XVALUE_ARRAY){
  finishQuickFix(v,"语言服务未能返回快速修复。");return;
 }
 size_t count=xideMetaCount(result);
 if(!count){finishQuickFix(v,"光标或选区内没有可用的快速修复。");return;}
 xui_code_document document=xuiCodeEditGetDocument(v->app->activeDocument->editor);
 const char* title=count==1 ? decodeQuickFix(fix,binding,document,result) : NULL;
 if(!title){finishQuickFix(v,"快速修复建议不适用于当前文档。");return;}
 if(!xideMessageAsk(v->app,"快速修复",title,"应用",quickFixAnswered)){
  finishQuickFix(v,"无法显示快速修复建议，请重试。");return;
 }
 fix->awaitingAnswer=1;
}
