#define _WIN32_WINNT 0x0601
#include "app/xide_app.h"
#include "ui/editor_view.h"
#include "ui/task_view.h"
#include "services/file_sync.h"
#include "platform/path.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static xui_widget expectedEditor;
static int shown, strings, publications, firstOffset;
static int anchors[4];

static int recordHints(xui_widget editor,uint32_t version,const xui_code_inlay_hint_t* hints,int count)
{
 int status=xuiCodeEditApplyInlayHints(editor,version,hints,count);
 if(status==XUI_OK && editor==expectedEditor) {
  shown=count;strings=0;firstOffset=count?hints[0].iOffset:-1;
  for(int i=0;i<count;++i){
   const char* label=hints[i].sLabel;
   if(!strcmp(label,": string"))++strings;
   if(i<4){
    static const char* const labels[]={": Box",": string","width: ","height: "};
    anchors[i]=!strcmp(label,labels[i]) ? hints[i].iOffset : -1;
   }
  }
  if(count)++publications;
 }
 return status;
}
#define xuiCodeEditApplyInlayHints recordHints
#include "../src/ui/language_view.c"
#undef xuiCodeEditApplyInlayHints

typedef struct fixture {
 const char* root;
 const char* compiler;
 HDESK desktop;
 int started, failed, checks;
} fixture;

#define CHECK(e) do { \
 ++f->checks; \
 if(!(e)) { \
  xide_language_view* v=app.languageView;struct xide_inlay_view* h=v?v->inlays:NULL; \
  fprintf(stderr,"inlay_view:%d %s, hints=%d string=%d ready=%d applied=%d pending=%d failed=%d, %s\n", \
   __LINE__,#e,shown,strings,v?v->receiptReady:0,h?h->applied.count:0,h?h->pending.count:0,h?h->failed.count:0,error.message); \
  f->failed=1;goto cleanup; \
 } \
} while(0)
#define OK(e) ((e)==XUI_OK)

static int writeText(const char* path,const char* text)
{
 return path && xrtFileWriteAtomic(path,(xbytesview){(const unsigned char*)text,strlen(text)});
}

static int settle(xide_app* app)
{
 if(!OK(xuiDispatchPendingEvents(app->context)))return 0;
 xideEditorPoll(app);xideFileSyncPoll(app);xideTaskViewPoll(app);xideLanguageViewPoll(app);
 xideWorkbenchLayout(app);
 return OK(xuiLayout(app->context)) && !app->frameError;
}

static int waitHints(xide_app* app,int first,int stringCount,int runs)
{
 uint64_t deadline=GetTickCount64()+20000;
 do {
  if(!settle(app))return 0;
  struct xide_inlay_view* h=app->languageView->inlays;
  if(h && h->applied.count && h->applied.target.document==app->activeDocument &&
     h->applied.target.version==xuiCodeDocumentGetVersion(xuiCodeEditGetDocument(expectedEditor)) &&
     h->applied.runs[0].iStart>=first && shown>0 && strings==stringCount &&
     (!runs || h->applied.count==runs))return 1;
  Sleep(5);
 }while(GetTickCount64()<deadline);
 return 0;
}

static int waitSent(xide_app* app)
{
 uint64_t deadline=GetTickCount64()+10000;
 do {
  if(!settle(app))return 0;
  struct xide_inlay_view* h=app->languageView->inlays;
  if(h && h->query && h->query->sent>0)return h->query->firstId;
  Sleep(5);
 }while(GetTickCount64()<deadline);
 return 0;
}

static int capture(xide_app* app,const char* directory,const char* name)
{
 char* path=xidePathResolve(directory,name);
 xui_rect_i_t rect={0,0,app->viewportWidth,app->viewportHeight};
 int okay=path && settle(app) && OK(xuiUpdate(app->context,0)) &&
  OK(app->proxy.surfaceClear(&app->proxy,app->target,0xffeeeeeeu)) &&
  OK(xuiRender(app->context,app->target,&rect,1)) && xideAppCapture(app,path)==XGE_OK;
 free(path);
 return okay;
}

static int run(void* user)
{
 fixture* f=user;
 if(f->started)return XGE_OK;
 f->started=1;
 xide_app app={0};
 xide_model_error error={0};
 int began=0;
 char *source=NULL,*cPath=NULL;
 xvalue* late=NULL;
 char contents[8192];
 size_t size=0;
 for(int row=0;row<160;++row) {
  int n=snprintf(contents+size,sizeof(contents)-size,"auto 数%03d = 7%s",row,row==159?"":"\n");
  CHECK(n>0 && (size_t)n<sizeof(contents)-size);
  size+=(size_t)n;
 }
 source=xidePathResolve(f->root,"inlay.xl");
 cPath=xidePathResolve(f->root,"inlay-neighbor.c");
 CHECK(writeText(source,contents) && writeText(cPath,"int main(void) { return 0; }\n"));
 app.hidden=1;app.noSession=1;app.compilerPath=f->compiler;
 CHECK(OK(xideAppCreate(&app)) && xgeBegin()==XGE_OK);
 began=1;
 CHECK(xideEditorOpen(&app,source,&error));
 xide_document* xl=app.activeDocument;
 expectedEditor=xl->editor;
 xui_code_document text=xuiCodeEditGetDocument(xl->editor);
 CHECK(waitHints(&app,0,0,1));
 uint32_t initial=xuiCodeDocumentGetVersion(text);
 CHECK(!strcmp(xuiCodeDocumentGetText(text),contents));
 CHECK(firstOffset==11 && !xuiCodeDocumentCanUndo(text));
 CHECK(capture(&app,f->root,"inlay-top.png"));
 int stable=publications;
 for(int i=0;i<30;++i){CHECK(settle(&app));Sleep(5);}
 CHECK(publications==stable && !app.languageView->inlays->pending.count);

 xui_code_fold_range_t range={.iSize=sizeof(range),.iStartLine=1,.iEndLine=10,
  .iFlags=XUI_CODE_FOLD_HEADER | XUI_CODE_FOLD_COLLAPSED};
 xui_code_fold_state folds=xuiCodeEditGetFoldState(xl->editor);
 CHECK(OK(xuiCodeFoldStateSetRanges(folds,&range,1)));
 CHECK(waitSent(&app)>0);
 CHECK(waitHints(&app,0,0,2));
 CHECK(app.languageView->inlays->applied.count==2 && app.languageView->inlays->applied.runs[0].iEnd==2 &&
  app.languageView->inlays->applied.runs[1].iStart==11);
 CHECK(OK(xuiCodeFoldStateSetRanges(folds,NULL,0)));

 CHECK(OK(xuiCodeEditSetScroll(xl->editor,0.0f,1600.0f)));
 CHECK(waitHints(&app,20,0,0));
 inlay_viewport bottom=app.languageView->inlays->applied;
 CHECK(bottom.runs[0].iStart>=20 && bottom.target.version==initial);
 CHECK(OK(xuiCodeEditSetScroll(xl->editor,0.0f,100000.0f)));
 CHECK(waitHints(&app,100,0,1) && app.languageView->inlays->applied.runs[0].iEnd==160);
 CHECK(OK(xuiCodeEditSetScroll(xl->editor,0.0f,0.0f)));
 int stale=waitSent(&app);
 CHECK(stale>0 && shown>0);
 int end;
 CHECK(OK(xuiCodeDocumentGetLineRange(text,0,NULL,&end)));
 CHECK(OK(xuiSetFocusWidget(app.context,xl->editor)) &&
  OK(xuiEditSetSelection(xl->editor,end-1,end)));
 CHECK(OK(xuiInputText(app.context,'"')) && OK(xuiInputText(app.context,'x')) &&
  OK(xuiInputText(app.context,'"')) && OK(xuiDispatchPendingEvents(app.context)));
 CHECK(xuiCodeDocumentGetVersion(text)>initial && !shown);
 late=xrtJsonParse(sv("{\"jsonrpc\":\"2.0\",\"result\":[{\"position\":{\"line\":0,\"character\":8},\"label\":\": stale\"}]}"));
 CHECK(late && !inlaysReceive(app.languageView,&late,stale,84) && late);
 xrtValueRelease(late);late=NULL;
 CHECK(waitHints(&app,0,1,0));
 CHECK(capture(&app,f->root,"inlay-edited.png"));
 for(int i=0;i<3 && strcmp(xuiCodeDocumentGetText(text),contents);++i)CHECK(OK(xuiCodeDocumentUndo(text)));
 CHECK(waitHints(&app,0,0,0) && !strcmp(xuiCodeDocumentGetText(text),contents));

 xui_ime_composition_t composition={.iSize=sizeof(composition),.sText="",.bActive=1};
 CHECK(OK(xuiSetFocusWidget(app.context,xl->editor)) && OK(xuiInputImeCompositionEx(app.context,&composition)));
 CHECK(settle(&app) && !shown && !app.languageView->inlays->pending.count);
 composition.bActive=0;
 CHECK(OK(xuiInputImeCompositionEx(app.context,&composition)) && waitHints(&app,0,0,0));

 CHECK(xideEditorOpen(&app,cPath,&error));
 xide_document* c=app.activeDocument;
 xui_code_document ctext=xuiCodeEditGetDocument(c->editor);
 CHECK(settle(&app) && !shown && !app.languageView->inlays->pending.count);
 xui_rect_t caret={0};
 CHECK(OK(xuiCodeEditGetTextOffsetRect(c->editor,0,&caret)));
 CHECK(OK(xuiInputPointerDown(app.context,caret.fX,caret.fY+caret.fH/2,XUI_POINTER_BUTTON_LEFT,XUI_POINTER_BUTTON_LEFT)) &&
  OK(xuiInputPointerUp(app.context,caret.fX,caret.fY+caret.fH/2,XUI_POINTER_BUTTON_LEFT,0)) &&
  OK(xuiDispatchPendingEvents(app.context)) && xuiGetFocusWidget(app.context)==c->editor);
 CHECK(OK(xuiInputText(app.context,'/')) && OK(xuiInputText(app.context,'/')) &&
  OK(xuiInputText(app.context,0x6570)) && OK(xuiDispatchPendingEvents(app.context)));
 CHECK(!memcmp(xuiCodeDocumentGetText(ctext),"//数",5));
 CHECK(OK(xuiInputKeyDown(app.context,XUI_KEY_BACKSPACE,0)) &&
  OK(xuiInputKeyUp(app.context,XUI_KEY_BACKSPACE,0)) && OK(xuiDispatchPendingEvents(app.context)));
 CHECK(!memcmp(xuiCodeDocumentGetText(ctext),"//int",5));
 CHECK(OK(xuiCodeDocumentUndo(ctext)) && !memcmp(xuiCodeDocumentGetText(ctext),"//数",5));
 CHECK(xideEditorShow(&app,xl)==XUI_OK && waitHints(&app,0,0,0));
 /* Check offsets actually submitted to CodeEdit, including a mixed result
    binding and parameter names after multi-byte source on the same line. */
 const char* sample="class Box\n int size=0\nend\n"
  "func make() as (Box,string)\n return Box(),\"box\"\nend\n"
  "func resize(int width,int height) as int\n return width+height\nend\n"
  "func run() as int\n auto box,name=make()\n string 文本=\"🙂\"; return resize(800, -600)\nend\n";
 CHECK(OK(xuiCodeEditSetText(xl->editor,sample)) && OK(xuiCodeEditSetScroll(xl->editor,0,0)));
 int point=(int)(strstr(sample,"800")-sample);
 CHECK(OK(xuiEditSetSelection(xl->editor,point,point)));
 uint32_t version=xuiCodeDocumentGetVersion(text);
 int undo=xuiCodeDocumentCanUndo(text),start=0,finish=0;
 CHECK(waitHints(&app,0,1,1) && shown==4);
 CHECK(anchors[0]==strstr(sample,"box,name")-sample+3 &&
  anchors[1]==strstr(sample,"name=make")-sample+4);
 CHECK(anchors[2]==point && anchors[3]==strstr(sample,"-600")-sample);
 CHECK(capture(&app,f->root,"inlay-parameters.png"));
 CHECK(OK(xuiEditGetSelection(xl->editor,&start,&finish)) && start==point && finish==point);
 CHECK(xuiCodeDocumentGetVersion(text)==version && xuiCodeDocumentCanUndo(text)==undo &&
  !strcmp(xuiCodeDocumentGetText(text),sample));
 CHECK(OK(xuiSetFocusWidget(app.context,xl->editor)) && OK(xuiInputText(app.context,'1')) &&
  OK(xuiDispatchPendingEvents(app.context)) && !shown);
 CHECK(waitHints(&app,0,1,1) && shown==4 && anchors[2]==point &&
  anchors[3]==strstr(sample,"-600")-sample+1);
 CHECK(OK(xuiCodeDocumentUndo(text)) && waitHints(&app,0,1,1) && shown==4 &&
  anchors[2]==point && anchors[3]==strstr(sample,"-600")-sample &&
  !strcmp(xuiCodeDocumentGetText(text),sample));
 printf("inlay_view_test passed: %d native checks, %d publications\n",f->checks,publications);
cleanup:
 xrtValueRelease(late);
 if(began)xgeEnd();
 xideAppDestroy(&app);
 free(source);free(cPath);xgeQuit();
 return XGE_OK;
}

static DWORD WINAPI worker(void* user)
{
 fixture* f=user;
 if(!SetThreadDesktop(f->desktop))return 1;
 xge_desc_t desc={0};
 desc.iWidth=1280;desc.iHeight=860;desc.sTitle="Inlay integration";
 desc.iFlags=XGE_INIT_WINDOW|XGE_INIT_HIGHDPI;desc.iRunMode=XGE_RUN_GAME_LOOP;
 int status=xgeInit(&desc);
 if(status==XGE_OK)status=xgeRun(run,f);
 xgeUnit();
 return status==XGE_OK && f->started && !f->failed?0:1;
}

int main(int argc,char** argv)
{
 if(argc!=3 || !xrtDirCreateAll(argv[1]))return 2;
 fixture f={.root=argv[1],.compiler=argv[2]};
 wchar_t name[96];
 swprintf(name,96,L"InlayView-%lu",GetCurrentProcessId());
 f.desktop=CreateDesktopW(name,NULL,NULL,0,DESKTOP_CREATEWINDOW|DESKTOP_READOBJECTS|DESKTOP_WRITEOBJECTS|DESKTOP_ENUMERATE,NULL);
 if(!f.desktop)return 1;
 HANDLE thread=CreateThread(NULL,0,worker,&f,0,NULL);
 DWORD code=1;
 if(thread) {
  if(WaitForSingleObject(thread,150000)!=WAIT_OBJECT_0)ExitProcess(1);
  GetExitCodeThread(thread,&code);CloseHandle(thread);
 }
 CloseDesktop(f.desktop);
 return (int)code;
}
