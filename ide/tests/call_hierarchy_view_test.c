#define main referencesViewFixtureMain
#include "references_view_test.c"
#undef main
#undef CHECK

typedef struct calls_fixture {const char *directory,*compiler;HDESK desktop;int started,failed,checks,manual,legacy,types;} calls_fixture;
#define CHECK(v) do{++f->checks;if(!(v)){fprintf(stderr,"call_hierarchy_view_test:%d:%s; %s; %s; %s\n",__LINE__,#v, \
 error.message,xideLanguageViewMessage(&app),app.languageView && app.languageView->calls?xuiLabelGetText(app.languageView->calls->status):""); \
 f->failed=1;goto cleanup;}}while(0)

static int waitCalls(xide_app* app)
{
 uint64_t end=GetTickCount64()+35000;
 do {if(!pump(app))return 0;if(!app->languageView->calls->kind)return 1;Sleep(2);}while(GetTickCount64()<end);
 return 0;
}

static int startCalls(xide_app* app,xide_document* d)
{return gotoSymbol(app,d,"compute(7)") && key(app,'H',XUI_MOD_CTRL|XUI_MOD_SHIFT);}

static const char* anchorName(struct xide_call_view* r)
{return r->depth ? string(get(r->history[r->depth-1],"name")) : NULL;}

static size_t callGroupRow(struct xide_call_view* r,const char* path)
{
 xide_call_result* list=callList(r);
 for(size_t i=0;list && i<list->count;++i)if(xidePathLexicalEqual(path,list->groups[i].path))return list->groups[i].first;
 return SIZE_MAX;
}

static int selectCallRow(xide_app* app,size_t index)
{
 struct xide_call_view* r=app->languageView->calls;
 if(index==SIZE_MAX || !callList(r) || index>=callList(r)->rows)return 0;
 r->page=(index/CALL_PAGE)*CALL_PAGE;callRows(app->languageView);
 return xuiTreeViewSetSelected(r->tree,(int)(index-r->page)+1)==XUI_OK &&
        xuiSetFocusWidget(app->context,r->tree)==XUI_OK;
}

static int showCalls(void* user)
{
 calls_fixture* f=user;
 if(f->started)return XGE_OK;
 f->started=1;
 xide_app app={.hidden=1,.noSession=1,.compilerPath=f->compiler,.disableAutomaticDiagnostics=f->manual};
 xide_model_error error={0};
 int began=0;
 char *entry=NULL,*other=NULL,*library=NULL,*manifest=NULL,*image=NULL,*dark=NULL,*c=NULL,*large=NULL;
 const char* body="import shared\nfunc main(...) as int\n string label = \"😀\"; return shared.compute(7)\nend\n";
 const char* member="import shared\nfunc main(...) as int\n return shared.compute(9)+shared.compute(8)\nend\n";
 const char* lib="\xef\xbb\xbf" "export func compute(int value) as int\r\n return leaf(value)\r\nend\r\n"
                 "func leaf(int value) as int\r\n return value+1\r\nend\r\n";
 const char* changed="\xef\xbb\xbf" "export func compute(int value) as int\r\n return leaf(value)\r\nend\r\n"
                     "func leaf(int value) as int\r\n return value+2\r\nend\r\n";
 entry=xidePathResolve(f->directory,"调用😀.xl");other=xidePathResolve(f->directory,"member.xl");
 library=xidePathResolve(f->directory,"shared.xl");manifest=xidePathResolve(f->directory,"calls.xlp");
 image=xidePathResolve(f->directory,"calls-light.png");dark=xidePathResolve(f->directory,"calls-dark.png");
 c=xidePathResolve(f->directory,"source.c");
 CHECK(entry && other && library && manifest && image && dark && c);
 CHECK(writeText(entry,body) && writeText(other,member) && writeText(library,lib) && writeText(c,"int main(void){return 0;}\n"));
 CHECK(writeText(manifest,"{\"format\":\"xlang-project-1\",\"entry\":\"调用😀.xl\",\"ide\":{"
    "\"files\":[{\"id\":\"member\",\"path\":\"member.xl\"},{\"id\":\"shared\",\"path\":\"shared.xl\"}],"
    "\"activeConfiguration\":\"debug\",\"configurations\":[{\"id\":\"debug\",\"output\":\"build/debug.exe\"},"
    "{\"id\":\"release\",\"output\":\"build/release.exe\"}]}}"));
 CHECK(xideAppCreate(&app)==XUI_OK && xgeBegin()==XGE_OK);
 began=1;
 CHECK(xideWorkspaceCreate(&app.workspaceModel,"调用层级验证",&error) &&
       xideWorkspaceAddProject(&app.workspaceModel,manifest,NULL,&error) && xideWorkspaceViewRefresh(&app)==XUI_OK &&
       xideWorkspaceViewSelectProject(&app,app.workspaceModel.projects[0].id));
 CHECK(xideEditorOpen(&app,entry,&error) && pump(&app));
 xide_document* mainDoc=app.activeDocument;
 struct xide_call_view* r=app.languageView->calls;
 CHECK(startCalls(&app,mainDoc) && waitCalls(&app));
 if(f->legacy){
  CHECK(app.languageView->initialized && !r->supported && !r->depth && !callList(r) &&
         !xideActionQuery(&app,XIDE_ACTION_CALL_HIERARCHY).enabled &&
        !xideActionQuery(&app,XIDE_ACTION_TYPE_HIERARCHY).enabled);
  goto verified;
 }
 CHECK(r->supported && anchorName(r) && !strcmp(anchorName(r),"compute") && r->direction==XIDE_CALL_INCOMING &&
       callList(r) && callList(r)->count==2 && callList(r)->rows==5 && xideReferenceDecoderReceived(r->decoder)>=2);
 xui_dock_window_info_t dock={.iSize=sizeof(dock)};
 CHECK(xuiDockPanelGetWindowInfo(app.dock,app.windows[XIDE_CALLS],&dock)==XUI_OK &&
       dock.iRegion==XUI_DOCK_PANEL_REGION_DOCUMENT && dock.iPane==app.helpPane &&
       !xideDocumentsFind(&app.documents,other) && capture(&app,image));
 size_t row=callGroupRow(r,entry);
 CHECK(selectCallRow(&app,row) && key(&app,XUI_KEY_ENTER,0) && waitCalls(&app) &&
       r->depth==2 && !strcmp(anchorName(r),"main") && callList(r) && !callList(r)->count);
 CHECK(click(&app,r->outgoing) && waitCalls(&app) && callList(r) && callGroupRow(r,library)==0);
 CHECK(selectCallRow(&app,1) && key(&app,XUI_KEY_ENTER,0) && waitCalls(&app) &&
       app.activeDocument==mainDoc && xuiGetFocusWidget(app.context)==mainDoc->editor);
 xui_code_selection_t caret={0};
 CHECK(xuiCodeSelectionGetState(xuiCodeEditGetSelection(mainDoc->editor),&caret)==XUI_OK &&
       abs(caret.iCaretOffset-caret.iAnchorOffset)==(int)strlen("shared.compute(7)"));
 CHECK(click(&app,r->back) && waitCalls(&app) && r->depth==1 && !strcmp(anchorName(r),"compute") &&
       callList(r) && callList(r)->count==1 && callGroupRow(r,library)==0);
 if(f->manual){
  xide_language_view* v=app.languageView;
  document_binding* input=inputPath(v,entry);
  CHECK(input && referenceReady(v));
  xvalue* notice=xrtValueObject();
  int ready=notice && put(notice,"uri",xrtValueString(sv(input->uri))) &&
   put(notice,"version",xrtValueInt(input->wireVersion)) && put(notice,"checkId",xrtValueNull());
  if(ready){
   xideLanguageViewDiskChanged(&app,library,2);
   publishedInvalidation(&app,notice);
   ready=!v->receiptReady && !r->depth && !callList(r) &&
    !strcmp(v->message,"磁盘文件已变化，正在更新语义分析。");
  }
  xrtValueRelease(notice);
  CHECK(ready);
  CHECK(startCalls(&app,mainDoc) && waitCalls(&app) && r->depth==1 &&
        click(&app,r->outgoing) && waitCalls(&app) && callGroupRow(r,library)==0);
 }
 uint64_t diskRevision=xideFileSyncRevision(&app);
 CHECK(selectCallRow(&app,0) && writeText(library,changed) && click(&app,r->jump) && waitCalls(&app) &&
       !xideDocumentsFind(&app.documents,library) && mainDoc==app.activeDocument && waitDiskChange(&app,diskRevision));
 CHECK(startCalls(&app,mainDoc) && waitCalls(&app) && r->depth==1 && click(&app,r->outgoing) && waitCalls(&app) &&
       selectCallRow(&app,0) && click(&app,r->jump) && waitCalls(&app) && app.activeDocument!=mainDoc &&
       xidePathLexicalEqual(app.activeDocument->path,library) && !r->depth);
 CHECK(xuiCodeSelectionGetState(xuiCodeEditGetSelection(app.activeDocument->editor),&caret)==XUI_OK &&
       abs(caret.iCaretOffset-caret.iAnchorOffset)==4);

 /* Adding a watched editor can advance the subscription revision before
    the first request goes out, even with the source documents unchanged. */
 CHECK(xideEditorOpen(&app,c,&error) && gotoSymbol(&app,mainDoc,"compute(7)"));
 uint64_t subscription=xideFileSyncRevision(&app);
 CHECK(xideActionExecute(&app,XIDE_ACTION_CALL_HIERARCHY)==XIDE_ACTION_DISPATCHED &&
       r->kind==XIDE_CALL_PREPARE && !r->request);
 CHECK(xideFileSyncRebind(&app,&error) && xideFileSyncRevision(&app)>subscription);
 CHECK(waitCalls(&app) && callList(r));
 CHECK(xideWorkspaceViewSelectConfiguration(&app,"release",&error) && !r->depth && !callList(r));
 CHECK(startCalls(&app,mainDoc) && waitCalls(&app) && callList(r));
 CHECK(xideActionExecute(&app,XIDE_ACTION_THEME_GRAPHITE)==XIDE_ACTION_DISPATCHED && capture(&app,dark));
 CHECK(startCalls(&app,mainDoc) && callsBusy(app.languageView) &&
       xuiSetFocusWidget(app.context,r->tree)==XUI_OK && key(&app,XUI_KEY_ESCAPE,0) && waitCalls(&app) && !r->depth);

 large=malloc(12000);CHECK(large);
 size_t size=(size_t)snprintf(large,12000,"import shared\nfunc main(...) as int\n int total=shared.compute(7)\n");
 for(int i=0;i<125;++i)size+=(size_t)snprintf(large+size,12000-size," total=total+shared.compute(%d)\n",i+10);
 snprintf(large+size,12000-size," return total\nend\n");
 xui_code_document_t* doc=xuiCodeEditGetDocument(mainDoc->editor);
 CHECK(xuiCodeDocumentReplace(doc,0,xuiCodeDocumentGetLength(doc),large)==XUI_OK && pump(&app) && !r->depth &&
       startCalls(&app,mainDoc) && waitCalls(&app) && callList(r) && callList(r)->rows==130);
 CHECK(click(&app,r->next) && r->page==CALL_PAGE && click(&app,r->previous) && !r->page);
 CHECK(startCalls(&app,mainDoc) && xuiCodeDocumentInsert(doc,0,"// typed while query pending\n")==XUI_OK && pump(&app) &&
       waitCalls(&app) && !callList(r) && !r->depth && strstr(xuiCodeDocumentGetText(doc),"typed while"));
 CHECK(xideEditorOpen(&app,c,&error) && !xideActionQuery(&app,XIDE_ACTION_CALL_HIERARCHY).enabled);

verified:;
 xide_text_file original={0};
 CHECK(xideTextFileRead(entry,&original,&error) && original.rawLength==strlen(body) && !memcmp(original.raw,body,original.rawLength));
 xideTextFileClear(&original);
 printf("call_hierarchy_view_test passed: %d checks; %s language service.\n",f->checks,f->legacy?"legacy":f->manual?"on-demand":"automatic");
cleanup:
 if(began)xgeEnd();
 xideAppDestroy(&app);
 free(entry);free(other);free(library);free(manifest);free(image);free(dark);free(c);free(large);
 xgeQuit();
 return XGE_OK;
}


static int startTypes(xide_app* app,xide_document* document)
{return gotoSymbol(app,document,"target=") && key(app,'H',XUI_MOD_CTRL|XUI_MOD_ALT);}

static int showTypes(void* user)
{
 calls_fixture* f=user;
 if(f->started)return XGE_OK;
 f->started=1;
 xide_app app={.hidden=1,.noSession=1,.compilerPath=f->compiler,.disableAutomaticDiagnostics=f->manual};
 xide_model_error error={0};
 int began=0;
 char *entry=NULL,*member=NULL,*library=NULL,*manifest=NULL,*image=NULL,*c=NULL;
 const char* body="import shared\nfunc main(...) as int\n auto target=shared.类😀()\n return 0\nend\n";
 const char* children="import shared\nclass Child extends shared.类😀\nend\nclass Grandchild extends Child\nend\n";
 const char* lib="\xef\xbb\xbf" "export class 根😀\r\nend\r\nexport class 类😀 extends 根😀\r\nend\r\n";
 const char* shifted="\xef\xbb\xbf" "// source changed\r\nexport class 根😀\r\nend\r\nexport class 类😀 extends 根😀\r\nend\r\n";
 entry=xidePathResolve(f->directory,"层级😀.xl");member=xidePathResolve(f->directory,"member.xl");
 library=xidePathResolve(f->directory,"shared.xl");manifest=xidePathResolve(f->directory,"types.xlp");
 image=xidePathResolve(f->directory,"type-hierarchy.png");c=xidePathResolve(f->directory,"source.c");
 CHECK(entry && member && library && manifest && image && c);
 CHECK(writeText(entry,body) && writeText(member,children) && writeText(library,lib) &&
       writeText(c,"int main(void){return 0;}\n"));
 CHECK(writeText(manifest,"{\"format\":\"xlang-project-1\",\"entry\":\"层级😀.xl\","
       "\"ide\":{\"files\":[{\"id\":\"member\",\"path\":\"member.xl\"},"
       "{\"id\":\"shared\",\"path\":\"shared.xl\"}]}}"));
 CHECK(xideAppCreate(&app)==XUI_OK && xgeBegin()==XGE_OK);
 began=1;
 CHECK(xideWorkspaceCreate(&app.workspaceModel,"类型层级验证",&error) &&
       xideWorkspaceAddProject(&app.workspaceModel,manifest,NULL,&error) && xideWorkspaceViewRefresh(&app)==XUI_OK &&
       xideWorkspaceViewSelectProject(&app,app.workspaceModel.projects[0].id));
 CHECK(xideEditorOpen(&app,entry,&error) && pump(&app));
 xide_document* mainDoc=app.activeDocument;
 struct xide_call_view* r=app.languageView->calls;
 CHECK(startTypes(&app,mainDoc) && waitCalls(&app));
 CHECK(r->typesSupported && r->typeMode && anchorName(r) && !strcmp(anchorName(r),"类😀") &&
       r->direction==XIDE_CALL_INCOMING && callList(r) && callList(r)->count==1 && callList(r)->rows==1);
 CHECK(xideActionQuery(&app,XIDE_ACTION_TYPE_HIERARCHY).enabled &&
       callGroupRow(r,member)==0 && !xideDocumentsFind(&app.documents,member));
 xui_dock_window_info_t dock={.iSize=sizeof(dock)};
 CHECK(xuiDockPanelGetWindowInfo(app.dock,app.windows[XIDE_CALLS],&dock)==XUI_OK &&
       dock.iRegion==XUI_DOCK_PANEL_REGION_DOCUMENT && dock.iPane==app.helpPane && capture(&app,image));
 CHECK(selectCallRow(&app,0) && key(&app,XUI_KEY_ENTER,0) && waitCalls(&app) &&
       r->depth==2 && !strcmp(anchorName(r),"Child") && callList(r) && callList(r)->rows==1);
 CHECK(selectCallRow(&app,0) && key(&app,XUI_KEY_ENTER,0) && waitCalls(&app) &&
       r->depth==3 && !strcmp(anchorName(r),"Grandchild") && callList(r) && !callList(r)->rows);
 CHECK(click(&app,r->outgoing) && waitCalls(&app) && callList(r) && callGroupRow(r,member)==0);
 CHECK(click(&app,r->back) && waitCalls(&app) && r->depth==2 &&
       !strcmp(anchorName(r),"Child") && callGroupRow(r,library)==0);
 CHECK(click(&app,r->back) && waitCalls(&app) && r->depth==1 &&
       !strcmp(anchorName(r),"类😀") && callGroupRow(r,library)==0);

 uint64_t diskRevision=xideFileSyncRevision(&app);
 CHECK(selectCallRow(&app,0) && writeText(library,shifted) && click(&app,r->jump) && waitCalls(&app) &&
       !xideDocumentsFind(&app.documents,library) && app.activeDocument==mainDoc && waitDiskChange(&app,diskRevision));
 CHECK(startTypes(&app,mainDoc) && waitCalls(&app) && r->depth==1 && click(&app,r->outgoing) && waitCalls(&app) &&
       selectCallRow(&app,0) && click(&app,r->jump) && waitCalls(&app) && app.activeDocument!=mainDoc &&
       xidePathLexicalEqual(app.activeDocument->path,library) && !r->depth);
 xui_code_selection_t caret={0};
 CHECK(xuiCodeSelectionGetState(xuiCodeEditGetSelection(app.activeDocument->editor),&caret)==XUI_OK &&
       abs(caret.iCaretOffset-caret.iAnchorOffset)==(int)strlen("根😀") &&
       xuiGetFocusWidget(app.context)==app.activeDocument->editor);

 /* Re-selecting an already open type declaration preserves the hierarchy
    and automatically exposes an input edit as an expired result. */
 CHECK(startTypes(&app,mainDoc) && waitCalls(&app) && click(&app,r->outgoing) && waitCalls(&app) &&
       selectCallRow(&app,0) && click(&app,r->jump) && waitCalls(&app) && r->depth==1);
 xui_code_document_t* source=xuiCodeEditGetDocument(mainDoc->editor);
 CHECK(startTypes(&app,mainDoc) && callsBusy(app.languageView) &&
       xuiCodeDocumentInsert(source,0,"// edit while hierarchy pending\n")==XUI_OK &&
       pump(&app) && waitCalls(&app) && !r->depth && !callList(r));
 CHECK(startTypes(&app,mainDoc) && callsBusy(app.languageView) &&
       xuiSetFocusWidget(app.context,r->tree)==XUI_OK && key(&app,XUI_KEY_ESCAPE,0) && waitCalls(&app) && !r->depth);
 CHECK(xideEditorOpen(&app,c,&error) && !xideActionQuery(&app,XIDE_ACTION_TYPE_HIERARCHY).enabled);

 xide_text_file original={0};
 CHECK(xideTextFileRead(entry,&original,&error) && original.rawLength==strlen(body) && !memcmp(original.raw,body,original.rawLength));
 xideTextFileClear(&original);
 printf("call_hierarchy_view_test passed: %d checks; type hierarchy, %s language service.\n",f->checks,f->manual?"on-demand":"automatic");
cleanup:
 if(began)xgeEnd();
 xideAppDestroy(&app);
 free(entry);free(member);free(library);free(manifest);free(image);free(c);
 xgeQuit();
 return XGE_OK;
}

static DWORD WINAPI callsWorker(void* user)
{
 calls_fixture* f=user;
 if(!SetThreadDesktop(f->desktop))return 1;
 xge_desc_t desc={.iWidth=1280,.iHeight=800,.sTitle="IDE call hierarchy",
   .iFlags=XGE_INIT_WINDOW|XGE_INIT_HIGHDPI,.iRunMode=XGE_RUN_GAME_LOOP};
 int status=xgeInit(&desc);
 if(status==XGE_OK)status=xgeRun(f->types?showTypes:showCalls,f);
 xgeUnit();
 return status!=XGE_OK || !f->started || f->failed;
}

int main(int argc,char** argv)
{
 if((argc!=3 && argc!=4) || !xrtDirCreateAll(argv[1]))return 2;
 calls_fixture f={.directory=argv[1],.compiler=argv[2],
   .manual=argc==4 && (!strcmp(argv[3],"--manual") || !strcmp(argv[3],"--types-manual")),
   .legacy=argc==4 && !strcmp(argv[3],"--legacy"),
   .types=argc==4 && (!strcmp(argv[3],"--types") || !strcmp(argv[3],"--types-manual"))};
 if(argc==4 && !f.manual && !f.legacy && !f.types)return 2;
 wchar_t name[96];swprintf(name,96,L"XlangCalls-%lu",GetCurrentProcessId());
 f.desktop=CreateDesktopW(name,NULL,NULL,0,DESKTOP_CREATEWINDOW|DESKTOP_READOBJECTS|DESKTOP_WRITEOBJECTS|DESKTOP_ENUMERATE,NULL);
 if(!f.desktop)return 1;
 HANDLE thread=CreateThread(NULL,0,callsWorker,&f,0,NULL);
 DWORD code=1;
 if(thread){
  if(WaitForSingleObject(thread,120000)!=WAIT_OBJECT_0)ExitProcess(1);
  GetExitCodeThread(thread,&code);CloseHandle(thread);
 }
 CloseDesktop(f.desktop);
 return (int)code;
}
