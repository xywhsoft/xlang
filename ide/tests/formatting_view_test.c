#define _WIN32_WINNT 0x0601
#include "app/xide_app.h"
#include "ui/editor_view.h"
#include "ui/task_view.h"
#include "services/file_sync.h"
#include "../src/ui/language_view.c"

typedef struct fixture {
 const char *root,*compiler;
 HDESK desktop;
 int started,failed,checks,manual;
} fixture;

#define CHECK(e) do { ++f->checks; if(!(e)) { \
 fprintf(stderr,"formatting_view:%d: %s (%s; %s)\n",__LINE__,#e,error.message,xideLanguageViewMessage(&app)); \
 f->failed=1;goto cleanup; } } while(0)

static int waitFormat(xide_app* app)
{
 uint64_t until=GetTickCount64()+15000;
 do {
  if(xuiDispatchPendingEvents(app->context)!=XUI_OK)return 0;
  xideEditorPoll(app);xideFileSyncPoll(app);xideTaskViewPoll(app);xideLanguageViewPoll(app);
  if(!app->languageView->format.action)return 1;
  Sleep(5);
 } while(GetTickCount64()<until);
 return 0;
}

static int run(void* user)
{
 fixture* f=user;
 if(f->started)return XGE_OK;
 f->started=1;
 xide_app app={.hidden=1,.noSession=1,.compilerPath=f->compiler,.disableAutomaticDiagnostics=f->manual};
 xide_model_error error={0};
 int began=0;
 char *xl=NULL,*c=NULL;
 unsigned char* disk=NULL;
 xvalue* fake=NULL;
 const char* before="func sample() as int\nstring text = \"😀\"  \nreturn 7\nend\n";
 const char* after="func sample() as int\n    string text = \"😀\"\n    return 7\nend\n";
 const char* ranged="func sample() as int\nstring text = \"😀\"  \n    return 7\nend\n";
 xl=xidePathResolve(f->root,"格式化😀.xl");
 c=xidePathResolve(f->root,"source.c");
 const char* code="int main(void) { return 0; }\n";
 CHECK(xl && c && xrtFileWriteAtomic(xl,(xbytesview){(const unsigned char*)before,strlen(before)}) &&
       xrtFileWriteAtomic(c,(xbytesview){(const unsigned char*)code,strlen(code)}));
 CHECK(xideAppCreate(&app)==XUI_OK && xgeBegin()==XGE_OK);
 began=1;
 CHECK(xideEditorOpen(&app,xl,&error));
 xide_document* model=app.activeDocument;
 xui_widget editor=model->editor;
 xui_code_document doc=xuiCodeEditGetDocument(editor);
 xui_code_selection_model selected=xuiCodeEditGetSelection(editor);
 CHECK(xuiCodeEditSetIndentColumns(editor,4)==XUI_OK && xuiCodeEditSetExpandTabs(editor,1)==XUI_OK);
 CHECK(xuiCodeSelectionSetRange(selected,doc,0,0)==XUI_OK);
 CHECK(!xideActionQuery(&app,XIDE_ACTION_FORMAT_SELECTION).enabled);
 CHECK(xideActionExecute(&app,XIDE_ACTION_FORMAT_DOCUMENT)==XIDE_ACTION_DISPATCHED && waitFormat(&app));
 CHECK(!strcmp(xuiCodeDocumentGetText(doc),after) && model->dirty);
 CHECK(xideActionExecute(&app,XIDE_ACTION_EDITOR_UNDO)==XIDE_ACTION_DISPATCHED &&
       !strcmp(xuiCodeDocumentGetText(doc),before) && !xuiCodeDocumentCanUndo(doc));
 CHECK(xideActionExecute(&app,XIDE_ACTION_EDITOR_REDO)==XIDE_ACTION_DISPATCHED &&
       !strcmp(xuiCodeDocumentGetText(doc),after));
 uint32_t version=xuiCodeDocumentGetVersion(doc);
 CHECK(xideActionExecute(&app,XIDE_ACTION_FORMAT_DOCUMENT)==XIDE_ACTION_DISPATCHED && waitFormat(&app));
 CHECK(xuiCodeDocumentGetVersion(doc)==version);
 CHECK(xideActionExecute(&app,XIDE_ACTION_EDITOR_UNDO)==XIDE_ACTION_DISPATCHED);
 int from=(int)(strstr(before,"return 7")-before),to=from+8;
 CHECK(xuiCodeSelectionSetRange(selected,doc,to,from)==XUI_OK &&
       xideActionQuery(&app,XIDE_ACTION_FORMAT_SELECTION).enabled);
 CHECK(xideActionExecute(&app,XIDE_ACTION_FORMAT_SELECTION)==XIDE_ACTION_DISPATCHED && waitFormat(&app));
 xui_code_selection_t state={0};
 CHECK(!strcmp(xuiCodeDocumentGetText(doc),ranged) && xuiCodeSelectionGetState(selected,&state)==XUI_OK &&
       state.iAnchorOffset==to+4 && state.iCaretOffset==from);
 CHECK(xideActionExecute(&app,XIDE_ACTION_EDITOR_UNDO)==XIDE_ACTION_DISPATCHED &&
       !strcmp(xuiCodeDocumentGetText(doc),before));
 CHECK(xideActionExecute(&app,XIDE_ACTION_FORMAT_DOCUMENT)==XIDE_ACTION_DISPATCHED);
 CHECK(xuiCodeDocumentReplace(doc,from+7,from+8,"9")==XUI_OK && waitFormat(&app));
 CHECK(strstr(xuiCodeDocumentGetText(doc),"\nreturn 9\n")!=NULL);
 CHECK(xideActionExecute(&app,XIDE_ACTION_FORMAT_DOCUMENT)==XIDE_ACTION_DISPATCHED);
 CHECK(xuiCodeSelectionSetRange(selected,doc,1,1)==XUI_OK && waitFormat(&app));
 CHECK(strstr(xuiCodeDocumentGetText(doc),"\nreturn 9\n")!=NULL);
 fake=xrtJsonParse(sv("[{\"range\":{\"start\":{\"line\":1,\"character\":0},\"end\":{\"line\":1,\"character\":0}},\"newText\":\"    \"},{\"range\":{\"start\":{\"line\":2,\"character\":0},\"end\":{\"line\":2,\"character\":1}},\"newText\":\" \"}]"));
 document_edit_intent whole={.document=model->id,.action=XIDE_ACTION_FORMAT_DOCUMENT};
 version=xuiCodeDocumentGetVersion(doc);
 CHECK(fake && !commitFormat(app.languageView,&whole,fake,2) && xuiCodeDocumentGetVersion(doc)==version);
 CHECK(xuiCodeEditSetReadonly(editor,1)==XUI_OK && !xideActionQuery(&app,XIDE_ACTION_FORMAT_DOCUMENT).enabled);
 CHECK(xideEditorOpen(&app,c,&error) && !xideActionQuery(&app,XIDE_ACTION_FORMAT_DOCUMENT).enabled);
 size_t bytes=0;
 disk=xrtFileReadAllLimit(xl,1024,&bytes);
 CHECK(disk && bytes==strlen(before) && !memcmp(disk,before,bytes));
 printf("formatting_view_test passed: %d checks; %s synchronization, single undo and redo, Unicode, reverse selection, cancellation and disk preservation.\n",
        f->checks,f->manual?"on-demand":"automatic");
cleanup:
 xrtValueRelease(fake);
 xrtFree(disk);
 if(began)xgeEnd();
 xideAppDestroy(&app);
 free(xl);free(c);
 xgeQuit();
 return XGE_OK;
}

static DWORD WINAPI worker(void* user)
{
 fixture* f=user;
 if(!SetThreadDesktop(f->desktop))return 1;
 xge_desc_t desc={.iWidth=1280,.iHeight=800,.sTitle="IDE formatting validation",
  .iFlags=XGE_INIT_WINDOW|XGE_INIT_HIGHDPI,.iRunMode=XGE_RUN_GAME_LOOP};
 int status=xgeInit(&desc);
 if(status==XGE_OK)status=xgeRun(run,f);
 xgeUnit();
 return status!=XGE_OK || f->failed || !f->started;
}

int main(int argc,char** argv)
{
 if((argc!=3 && (argc!=4 || strcmp(argv[3],"--manual"))) || !xrtDirCreateAll(argv[1]))return 2;
 fixture f={.root=argv[1],.compiler=argv[2],.manual=argc==4};
 wchar_t name[96];swprintf(name,96,L"XlangFormatting-%lu",GetCurrentProcessId());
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
