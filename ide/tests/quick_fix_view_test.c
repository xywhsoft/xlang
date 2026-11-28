#define _WIN32_WINNT 0x0601
#include "app/xide_app.h"
#include "ui/editor_view.h"
#include "ui/task_view.h"
#include "services/file_sync.h"
#include "../src/ui/language_view.c"

typedef struct fixture {
 const char *root,*compiler;
 HDESK desktop;
 int started,failed,checks,manual,legacy;
} fixture;

#define CHECK(e) do { ++f->checks; if(!(e)) { \
 fprintf(stderr,"quick_fix_view:%d: %s (%s; %s)\n",__LINE__,#e,error.message,xideLanguageViewMessage(&app)); \
 f->failed=1;goto cleanup; } } while(0)

static int pump(xide_app* app)
{
 if(xidePlatformHandleInput(app)!=XUI_OK || xuiDispatchPendingEvents(app->context)!=XUI_OK)return 0;
 xideMessagePoll(app);xideEditorPoll(app);xideFileSyncPoll(app);xideTaskViewPoll(app);xideLanguageViewPoll(app);
 xideWorkbenchLayout(app);
 return xuiLayout(app->context)==XUI_OK;
}

static int waitQuickFix(xide_app* app,int suggestion)
{
 uint64_t until=GetTickCount64()+15000;
 do {
  if(!pump(app))return 0;
  if(!app->languageView->quickFix.input.action || xideMessageCurrent(app))
   return suggestion==!!xideMessageCurrent(app);
  Sleep(5);
 } while(GetTickCount64()<until);
 return 0;
}

static int selectAnswer(xide_app* app,int index)
{
 xui_msgbox box=xideMessageCurrent(app);
 if(!box || !pump(app))return 0;
 xui_widget button=xuiMsgBoxGetButtonWidget(box,index);
 if(!button)return 0;
 xui_rect_t rect=xuiWidgetGetWorldRect(button);
 float x=rect.fX+rect.fW/2,y=rect.fY+rect.fH/2;
 return xuiInputPointerMove(app->context,x,y,0)==XUI_OK &&
    xuiInputPointerDown(app->context,x,y,XUI_POINTER_BUTTON_LEFT,XUI_POINTER_BUTTON_LEFT)==XUI_OK &&
    xuiInputPointerUp(app->context,x,y,XUI_POINTER_BUTTON_LEFT,0)==XUI_OK && pump(app) && !xideMessageCurrent(app);
}

static int quickFixKey(xide_app* app)
{
 xge_input_event_t event={.iSize=sizeof(event),.iType=XGE_EVENT_KEY_DOWN,.iKey='.',
    .iModifiers=XGE_KEY_MOD_CTRL,.iFlags=XGE_INPUT_EVENT_FLAG_SYNTHETIC};
 if(xgeInputEventPost(&event)!=XGE_OK)return 0;
 event.iType=XGE_EVENT_KEY_UP;
 return xgeInputEventPost(&event)==XGE_OK && pump(app);
}

static int run(void* user)
{
 fixture* f=user;
 if(f->started)return XGE_OK;
 f->started=1;
 xide_app app={.hidden=1,.noSession=1,.compilerPath=f->compiler,.disableAutomaticDiagnostics=f->manual};
 xide_model_error error={0};
 int began=0;
 char *xl=NULL,*c=NULL,*image=NULL;
 unsigned char* disk=NULL;
 const char* before="func main(...) as int\n string text = \"😀\"; bool flag = true&&false\n return 0\nend\n";
 const char* after="func main(...) as int\n string text = \"😀\"; bool flag = true and false\n return 0\nend\n";
 const char* code="int main(void) { return 0; }\n";
 xl=xidePathResolve(f->root,"快速修复😀.xl");
 c=xidePathResolve(f->root,"source.c");
 CHECK(xl && c && xrtFileWriteAtomic(xl,(xbytesview){(const unsigned char*)before,strlen(before)}) &&
       xrtFileWriteAtomic(c,(xbytesview){(const unsigned char*)code,strlen(code)}));
 CHECK(xideAppCreate(&app)==XUI_OK && xgeBegin()==XGE_OK);
 began=1;
 CHECK(xideEditorOpen(&app,xl,&error) && pump(&app));
 xide_document* model=app.activeDocument;
 xui_widget editor=model->editor;
 xui_code_document doc=xuiCodeEditGetDocument(editor);
 xui_code_selection_model selection=xuiCodeEditGetSelection(editor);
 int at=(int)(strstr(before,"&&")-before);
 CHECK(xuiCodeSelectionSetRange(selection,doc,at,at)==XUI_OK && xuiSetFocusWidget(app.context,editor)==XUI_OK);
 CHECK(quickFixKey(&app) && waitQuickFix(&app,!f->legacy));
 if(f->legacy){
  CHECK(app.languageView->initialized && !app.languageView->quickFixSupported &&
        !xideActionQuery(&app,XIDE_ACTION_QUICK_FIX).enabled && !strcmp(xuiCodeDocumentGetText(doc),before));
  goto verified;
 }
 xui_msgbox box=xideMessageCurrent(&app);
 CHECK(box && xuiMsgBoxIsOpen(box) && xuiWidgetIsType(xuiMsgBoxGetWindowWidget(box),xuiWindowGetType(app.context)) &&
       !strcmp(xuiMsgBoxGetMessage(box),"Use 'and' for '&&'") &&
       !strcmp(xuiMsgBoxGetPresetButtonTitle(box,XUI_MSGBOX_BUTTON_TITLE_OK),"应用"));
 CHECK(!strcmp(xuiCodeDocumentGetText(doc),before) && !xuiCodeDocumentCanUndo(doc) &&
       xideActionExecute(&app,XIDE_ACTION_NEW)==XIDE_ACTION_DISABLED);
 image=xidePathResolve(f->root,"suggestion.png");
 xui_rect_i_t viewport={0,0,app.viewportWidth,app.viewportHeight};
 CHECK(image && xuiUpdate(app.context,0)==XUI_OK && app.proxy.surfaceClear(&app.proxy,app.target,0)==XUI_OK &&
       xuiRender(app.context,app.target,&viewport,1)==XUI_OK && xideAppCapture(&app,image)==XGE_OK);
 xideMessageBeginAction(&app,XIDE_ACTION_STOP);xideMessageEndOperation(&app);
 CHECK(selectAnswer(&app,0) && !strcmp(xuiCodeDocumentGetText(doc),after) && model->dirty &&
       xuiGetFocusWidget(app.context)==editor && !app.languageView->quickFix.input.action);
 CHECK(xideActionExecute(&app,XIDE_ACTION_EDITOR_UNDO)==XIDE_ACTION_DISPATCHED &&
       !strcmp(xuiCodeDocumentGetText(doc),before) && !xuiCodeDocumentCanUndo(doc));
 CHECK(xideActionExecute(&app,XIDE_ACTION_EDITOR_REDO)==XIDE_ACTION_DISPATCHED &&
       !strcmp(xuiCodeDocumentGetText(doc),after));
 CHECK(xideActionExecute(&app,XIDE_ACTION_EDITOR_UNDO)==XIDE_ACTION_DISPATCHED);

 CHECK(xuiCodeSelectionSetRange(selection,doc,at+2,at)==XUI_OK &&
       xideActionExecute(&app,XIDE_ACTION_QUICK_FIX)==XIDE_ACTION_DISPATCHED && waitQuickFix(&app,1));
 uint32_t version=xuiCodeDocumentGetVersion(doc);
 CHECK(selectAnswer(&app,1) && xuiCodeDocumentGetVersion(doc)==version && !strcmp(xuiCodeDocumentGetText(doc),before));

 CHECK(xideActionExecute(&app,XIDE_ACTION_QUICK_FIX)==XIDE_ACTION_DISPATCHED && waitQuickFix(&app,1));
 CHECK(xuiCodeDocumentInsert(doc,xuiCodeDocumentGetLength(doc),"// later edit\n")==XUI_OK);
 CHECK(selectAnswer(&app,0) && strstr(xuiCodeDocumentGetText(doc),"true&&false") &&
       strstr(xuiCodeDocumentGetText(doc),"// later edit"));

 CHECK(xuiCodeSelectionSetRange(selection,doc,at,at)==XUI_OK && pump(&app) &&
       xideActionExecute(&app,XIDE_ACTION_QUICK_FIX)==XIDE_ACTION_DISPATCHED);
 CHECK(xuiCodeSelectionSetRange(selection,doc,0,0)==XUI_OK && waitQuickFix(&app,0) &&
       strstr(xuiCodeDocumentGetText(doc),"true&&false"));
 CHECK(xideActionExecute(&app,XIDE_ACTION_QUICK_FIX)==XIDE_ACTION_DISPATCHED && waitQuickFix(&app,0) &&
       strstr(xuiCodeDocumentGetText(doc),"true&&false"));
 CHECK(xuiCodeEditSetReadonly(editor,1)==XUI_OK && !xideActionQuery(&app,XIDE_ACTION_QUICK_FIX).enabled);
 CHECK(xideEditorOpen(&app,c,&error) && !xideActionQuery(&app,XIDE_ACTION_QUICK_FIX).enabled);

verified:;
 size_t bytes=0;
 disk=xrtFileReadAllLimit(xl,1024,&bytes);
 CHECK(disk && bytes==strlen(before) && !memcmp(disk,before,bytes));
 printf("quick_fix_view_test passed: %d checks; %s language service.\n",f->checks,
        f->legacy?"legacy":f->manual?"on-demand":"automatic");
cleanup:
 xrtFree(disk);
 if(began)xgeEnd();
 xideAppDestroy(&app);
 free(xl);free(c);free(image);
 xgeQuit();
 return XGE_OK;
}

static DWORD WINAPI worker(void* user)
{
 fixture* f=user;
 if(!SetThreadDesktop(f->desktop))return 1;
 xge_desc_t desc={.iWidth=1280,.iHeight=800,.sTitle="IDE quick fix validation",
    .iFlags=XGE_INIT_WINDOW|XGE_INIT_HIGHDPI,.iRunMode=XGE_RUN_GAME_LOOP};
 int status=xgeInit(&desc);
 if(status==XGE_OK)status=xgeRun(run,f);
 xgeUnit();
 return status!=XGE_OK || f->failed || !f->started;
}

int main(int argc,char** argv)
{
 if((argc!=3 && argc!=4) || !xrtDirCreateAll(argv[1]))return 2;
 fixture f={.root=argv[1],.compiler=argv[2],
    .manual=argc==4 && !strcmp(argv[3],"--manual"),.legacy=argc==4 && !strcmp(argv[3],"--legacy")};
 if(argc==4 && !f.manual && !f.legacy)return 2;
 wchar_t name[96];swprintf(name,96,L"XlangQuickFix-%lu",GetCurrentProcessId());
 f.desktop=CreateDesktopW(name,NULL,NULL,0,DESKTOP_CREATEWINDOW|DESKTOP_READOBJECTS|DESKTOP_WRITEOBJECTS|DESKTOP_ENUMERATE,NULL);
 if(!f.desktop)return 1;
 HANDLE thread=CreateThread(NULL,0,worker,&f,0,NULL);
 DWORD code=1;
 if(thread){
  if(WaitForSingleObject(thread,90000)!=WAIT_OBJECT_0)ExitProcess(1);
  GetExitCodeThread(thread,&code);CloseHandle(thread);
 }
 CloseDesktop(f.desktop);
 return (int)code;
}
