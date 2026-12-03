#define _WIN32_WINNT 0x0601
#include "../src/ui/language_view.c"

typedef struct selection_fixture {
 const char *root,*compiler;
 HDESK desktop;
 int started,failed,checks,manual;
} selection_fixture;

#define CHECK(e) do { ++fixture->checks; if(!(e)) { \
 fprintf(stderr,"selection_view:%d: %s (%s; %s)\n",__LINE__,#e,error.message,xideLanguageViewMessage(&app)); \
 fixture->failed=1;goto cleanup; } } while(0)

static int waitSelection(xide_app* app)
{
 uint64_t until=GetTickCount64()+15000;
 do {
  if(xuiDispatchPendingEvents(app->context)!=XUI_OK)return 0;
  xideEditorPoll(app);xideFileSyncPoll(app);xideTaskViewPoll(app);xideLanguageViewPoll(app);
  if(!app->languageView->selection.input.action || app->languageView->selection.count)return 1;
  Sleep(5);
 } while(GetTickCount64()<until);
 return 0;
}

static int selected(xui_code_selection_model model,int anchor,int caret)
{
 xui_code_selection_t state={0};
 return xuiCodeSelectionGetState(model,&state)==XUI_OK &&
        state.iAnchorOffset==anchor && state.iCaretOffset==caret;
}

static int selectionKey(xide_app* app,int key)
{
 uint32_t modifiers=XUI_MOD_SHIFT|XUI_MOD_ALT;
 return xuiInputKeyDownEx(app->context,key,modifiers,NULL)==XUI_OK &&
        xuiInputKeyUpEx(app->context,key,modifiers,NULL)==XUI_OK &&
        xuiDispatchPendingEvents(app->context)==XUI_OK;
}

static int run(void* user)
{
 selection_fixture* fixture=user;
 if(fixture->started)return XGE_OK;
 fixture->started=1;
 xide_app app={.hidden=1,.noSession=1,.compilerPath=fixture->compiler,.disableAutomaticDiagnostics=fixture->manual};
 xide_model_error error={0};
 int began=0;
 char *xl=NULL,*c=NULL;
 unsigned char* disk=NULL;
 xvalue* malformed=NULL;
 const char* source="func main(...) as int\n string label = \"中文😀\"\n return 27+1\nend\n";
 const char* cSource="int main(void) { return 0; }\n";
 xl=xidePathResolve(fixture->root,"选区😀.xl");
 c=xidePathResolve(fixture->root,"main.c");
 CHECK(xl && c && xrtFileWriteAtomic(xl,(xbytesview){(const unsigned char*)source,strlen(source)}) &&
       xrtFileWriteAtomic(c,(xbytesview){(const unsigned char*)cSource,strlen(cSource)}));
 CHECK(xideAppCreate(&app)==XUI_OK && xgeBegin()==XGE_OK);
 began=1;
 CHECK(xideEditorOpen(&app,xl,&error));
 xide_document* model=app.activeDocument;
 xui_widget editor=model->editor;
 xui_code_document document=xuiCodeEditGetDocument(editor);
 xui_code_selection_model selection=xuiCodeEditGetSelection(editor);
 uint32_t version=xuiCodeDocumentGetVersion(document);
 int literal=(int)(strstr(source,"27")-source);
 CHECK(xuiCodeSelectionSetRange(selection,document,literal+1,literal+1)==XUI_OK);
 CHECK(!xideActionQuery(&app,XIDE_ACTION_SHRINK_SELECTION).enabled);
 CHECK(xuiSetFocusWidget(app.context,editor)==XUI_OK && selectionKey(&app,XUI_KEY_RIGHT) && waitSelection(&app));
 CHECK(selected(selection,literal,literal+2));
 int before=app.languageView->nextId;
 CHECK(xideActionExecute(&app,XIDE_ACTION_EXPAND_SELECTION)==XIDE_ACTION_DISPATCHED &&
       selected(selection,literal,literal+4) && app.languageView->nextId==before);
 CHECK(selectionKey(&app,XUI_KEY_LEFT) && selected(selection,literal,literal+2));
 CHECK(xideActionExecute(&app,XIDE_ACTION_SHRINK_SELECTION)==XIDE_ACTION_DISPATCHED &&
       selected(selection,literal+1,literal+1) && app.languageView->nextId==before);
 CHECK(xuiCodeDocumentGetVersion(document)==version && !xuiCodeDocumentCanUndo(document) && !model->dirty);

 CHECK(xuiCodeSelectionSetRange(selection,document,literal+2,literal)==XUI_OK);
 CHECK(xideActionExecute(&app,XIDE_ACTION_EXPAND_SELECTION)==XIDE_ACTION_DISPATCHED && waitSelection(&app));
 CHECK(selected(selection,literal+4,literal));
 CHECK(xideActionExecute(&app,XIDE_ACTION_SHRINK_SELECTION)==XIDE_ACTION_DISPATCHED &&
       selected(selection,literal+2,literal));

 /* A reply arriving after typing must not apply its old selection. */
 CHECK(xuiCodeSelectionSetRange(selection,document,literal+1,literal+1)==XUI_OK);
 CHECK(xideActionExecute(&app,XIDE_ACTION_EXPAND_SELECTION)==XIDE_ACTION_DISPATCHED);
 CHECK(xuiCodeDocumentReplace(document,literal,literal+2,"369")==XUI_OK && waitSelection(&app));
 CHECK(!xideActionQuery(&app,XIDE_ACTION_SHRINK_SELECTION).enabled && !app.languageView->selection.input.request);
 CHECK(strstr(xuiCodeDocumentGetText(document),"return 369+1")!=NULL);
 CHECK(xuiCodeSelectionSetRange(selection,document,literal+1,literal+1)==XUI_OK &&
       xideActionExecute(&app,XIDE_ACTION_EXPAND_SELECTION)==XIDE_ACTION_DISPATCHED && waitSelection(&app));
 CHECK(selected(selection,literal,literal+3));

 int unicode=(int)(strstr(source,"😀")-source),line=0,column=0;
 CHECK(xideCodeDocumentOffsetToLsp(document,unicode,&line,&column));
 xide_lsp_position positions[]={{line,column,0},{line,column+2,0},{line,column+2,0},{line,column+3,0}};
 CHECK(xideCodeDocumentLspToOffsets(document,positions,4) && positions[0].offset==unicode &&
       positions[1].offset==unicode+4 && positions[2].offset==unicode+4 && positions[3].offset==unicode+5);
 positions[1].character=column+1;
 CHECK(!xideCodeDocumentLspToOffsets(document,positions,4));
 malformed=xrtJsonParse(sv("[{\"range\":{\"start\":{\"line\":2,\"character\":8},\"end\":{\"line\":2,\"character\":11}},"
     "\"parent\":{\"range\":{\"start\":{\"line\":2,\"character\":8},\"end\":{\"line\":2,\"character\":11}}}}]"));
 selection_history invalid={.input={.anchor=literal+1,.caret=literal+1}};
 CHECK(malformed && !decodeSelection(&invalid,document,malformed) && !invalid.count);

 CHECK(xuiCodeEditSetReadonly(editor,1)==XUI_OK &&
       xideActionExecute(&app,XIDE_ACTION_SHRINK_SELECTION)==XIDE_ACTION_DISPATCHED &&
       selected(selection,literal+1,literal+1));
 CHECK(xideEditorOpen(&app,c,&error) && !xideActionQuery(&app,XIDE_ACTION_EXPAND_SELECTION).enabled &&
       !xideActionQuery(&app,XIDE_ACTION_SHRINK_SELECTION).enabled);
 size_t bytes=0;
 disk=xrtFileReadAllLimit(xl,1024,&bytes);
 CHECK(disk && bytes==strlen(source) && !memcmp(disk,source,bytes));
 printf("selection_view_test passed: %d checks; %s sync, keyboard, nesting, reverse selection, stale response, Unicode and unchanged disk.\n",
        fixture->checks,fixture->manual?"on-demand":"automatic");
cleanup:
 xrtValueRelease(malformed);
 xrtFree(disk);
 if(began)xgeEnd();
 xideAppDestroy(&app);
 free(xl);free(c);
 xgeQuit();
 return XGE_OK;
}

static DWORD WINAPI worker(void* user)
{
 selection_fixture* fixture=user;
 if(!SetThreadDesktop(fixture->desktop))return 1;
 xge_desc_t desc={.iWidth=1280,.iHeight=800,.sTitle="IDE selection validation",
  .iFlags=XGE_INIT_WINDOW|XGE_INIT_HIGHDPI,.iRunMode=XGE_RUN_GAME_LOOP};
 int status=xgeInit(&desc);
 if(status==XGE_OK)status=xgeRun(run,fixture);
 xgeUnit();
 return status!=XGE_OK || fixture->failed || !fixture->started;
}

int main(int argc,char** argv)
{
 if((argc!=3 && (argc!=4 || strcmp(argv[3],"--manual"))) || !xrtDirCreateAll(argv[1]))return 2;
 selection_fixture fixture={.root=argv[1],.compiler=argv[2],.manual=argc==4};
 wchar_t name[96];
 swprintf(name,96,L"XlangSelection-%lu",GetCurrentProcessId());
 fixture.desktop=CreateDesktopW(name,NULL,NULL,0,DESKTOP_CREATEWINDOW|DESKTOP_READOBJECTS|DESKTOP_WRITEOBJECTS|DESKTOP_ENUMERATE,NULL);
 if(!fixture.desktop)return 1;
 HANDLE thread=CreateThread(NULL,0,worker,&fixture,0,NULL);
 DWORD code=1;
 if(thread){
  if(WaitForSingleObject(thread,90000)!=WAIT_OBJECT_0)ExitProcess(1);
  GetExitCodeThread(thread,&code);
  CloseHandle(thread);
 }
 CloseDesktop(fixture.desktop);
 return (int)code;
}
