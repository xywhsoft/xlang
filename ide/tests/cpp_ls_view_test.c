#define _WIN32_WINNT 0x0601
#include "app/xide_app.h"
#include "ui/editor_view.h"
#include "ui/language_view.h"
#include "ui/task_view.h"
#include "ui/font_view.h"
#include "ui/configuration_view.h"
#include "platform/path.h"
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/ui/c_completion_view.c"
#include "../src/ui/c_language_view.c"
typedef struct fixture { const char *directory,*server; HDESK desktop; int started,failed,checks; } fixture;
#define CHECK(t) do { if(!(t)) { fprintf(stderr,"cpp_ls_view_test:%d: %s; %s; C %s\n",__LINE__,#t,error.message,xideCLanguageViewMessage(&app)); f->failed=1; goto cleanup; } ++f->checks; } while(0)
static int writeText(const char* p,const char* s) { return xrtFileWriteAtomic(p,(xbytesview){(const unsigned char*)s,strlen(s)}); }
static int settle(xide_app* a) { if(xuiDispatchPendingEvents(a->context)!=XUI_OK) return 0; xideEditorPoll(a); xideTaskViewPoll(a); xideLanguageViewPoll(a); xideCLanguageViewPoll(a); xideWorkbenchLayout(a); return xuiLayout(a->context)==XUI_OK && !a->frameError; }
static int idle(xide_app* a,int ms) { uint64_t until=GetTickCount64()+(uint64_t)ms; do { if(!settle(a)) return 0; Sleep(5); } while(GetTickCount64()<until); return 1; }
static int key(xide_app* a,int k,uint32_t mods) { return xuiInputKeyDownEx(a->context,k,mods,NULL)==XUI_OK && xuiInputKeyUpEx(a->context,k,mods,NULL)==XUI_OK && settle(a); }
static int position(xide_app* a,xide_document* d,int offset) { return xideEditorShow(a,d)==XUI_OK && xuiCodeSelectionGotoOffset(xuiCodeEditGetSelection(d->editor),xuiCodeEditGetDocument(d->editor),offset,0)==XUI_OK && xuiSetFocusWidget(a->context,d->editor)==XUI_OK && settle(a); }
static int replace(xide_document* d,const char* s) { return xuiCodeDocumentReplace(xuiCodeEditGetDocument(d->editor),0,xuiCodeDocumentGetLength(xuiCodeEditGetDocument(d->editor)),s)==XUI_OK; }

static int input(xide_app* a,xide_document* d)
{
 if(!position(a,d,0) || !idle(a,80) || xuiSetFocusWidget(a->context,a->commands)!=XUI_OK) {fprintf(stderr,"input line %d focus=%d text=%s\n",__LINE__,xuiGetFocusWidget(a->context)==d->editor,xuiCodeEditGetText(d->editor));return 0;}
 xui_rect_t r=xuiWidgetGetWorldRect(d->editor);
 int x=(int)(r.fX+r.fW/2),y=(int)(r.fY+12);
 if(xuiInputPointerMove(a->context,x,y,0)!=XUI_OK ||
    xuiInputPointerDown(a->context,x,y,XUI_POINTER_BUTTON_LEFT,XUI_POINTER_BUTTON_LEFT)!=XUI_OK ||
    xuiInputPointerUp(a->context,x,y,XUI_POINTER_BUTTON_LEFT,0)!=XUI_OK || !settle(a) ||
    xuiGetFocusWidget(a->context)!=d->editor) {fprintf(stderr,"input line %d focus=%d text=%s\n",__LINE__,xuiGetFocusWidget(a->context)==d->editor,xuiCodeEditGetText(d->editor));return 0;}
 if(!position(a,d,0) || xuiInputSetModifiers(a->context,0)!=XUI_OK ||
    xuiInputTextEx(a->context,0x4e2d,NULL)!=XUI_OK || !settle(a) || strncmp(xuiCodeEditGetText(d->editor),"中",3)) {fprintf(stderr,"input line %d focus=%d text=%s\n",__LINE__,xuiGetFocusWidget(a->context)==d->editor,xuiCodeEditGetText(d->editor));return 0;}
 if(!key(a,XUI_KEY_BACKSPACE,0) || !strncmp(xuiCodeEditGetText(d->editor),"中",3)) {fprintf(stderr,"input line %d focus=%d text=%s\n",__LINE__,xuiGetFocusWidget(a->context)==d->editor,xuiCodeEditGetText(d->editor));return 0;}
 return key(a,'Z',XUI_MOD_CTRL) && !strncmp(xuiCodeEditGetText(d->editor),"中",3);
}
static int complete(xide_app* app,xide_document* d,const char* code,const char* at,char trigger,const char* name)
{
 ccdismiss(app->cCompletionView);
 if(!replace(d,code) || !position(app,d,(int)(strstr(code,at)-code+strlen(at)))) return 0;
 if(xuiInputSetModifiers(app->context,0)!=XUI_OK) return 0;
 if(trigger) {
  if(xuiInputTextEx(app->context,trigger,NULL)!=XUI_OK) return 0;
 } else if(!key(app,XUI_KEY_SPACE,XUI_MOD_CTRL)) return 0;
 xide_c_completion_view* v=app->cCompletionView;
 uint64_t until=GetTickCount64()+40000;
 do {
  if(!settle(app) || xuiUpdate(app->context,0.01f)!=XUI_OK) return 0;
  if(v->ready) {
   for(int i=0;i<v->count;++i) if(!strcmp(v->items[i].sFilterText,name)) return xuiCodeEditIsCompletionOpen(d->editor);
   break;
  }
  if(app->cLanguageView->paused) break;
  Sleep(5);
 } while(GetTickCount64()<until);
 fprintf(stderr,"wanted=%d pending=%d ready=%d count=%d token=%llu epoch=%llu current=%llu message=%s\n",
   v->wanted,v->pending,v->ready,v->count,(unsigned long long)v->token,(unsigned long long)v->epoch,
   (unsigned long long)app->cLanguageView->epoch,xideCLanguageViewMessage(app));
 return 0;
}
#define WAIT(cond) do { uint64_t until=GetTickCount64()+20000; while(!(cond) && GetTickCount64()<until) {CHECK(settle(&app)); Sleep(10);} CHECK(cond); } while(0)
static int verify(void* user)
{
 fixture* f=user; if(f->started) return XGE_OK; f->started=1;
 xide_app app={0}; xide_model_error error={0}; xide_project project={0}; xide_workspace ws={0};
 int began=0, projectMode=!strcmp(f->server,"broken") || !strcmp(f->server,"project") || !strcmp(f->server,"workspace");
 char* root=xidePathResolve(f->directory,"工程 test");
 char *entry=xidePathResolve(root,"入口.c"),*header=xidePathResolve(root,"types.h"),
      *xl=xidePathResolve(root,"main.xl"),*manifest=xidePathResolve(root,"demo.xlp"),
      *workspace=xidePathResolve(root,"demo.xlw"),*settings=xidePathResolve(root,"settings.json"),
      *force=xidePathResolve(root,"force.h");
 CHECK(root && entry && header && xl && manifest && workspace && settings && force && xrtDirCreateAll(root));
 CHECK(writeText(entry,"int main(void){return 0;}\n") && writeText(header,"typedef struct Box {int value;} Box;\n")
       && writeText(force,"typedef struct Forced {int enabled;} Forced;\n") &&
       writeText(xl,"func main(...) as int\n    return 0\nend\n"));
 if(projectMode) {
  CHECK(xideProjectCreate(&project,manifest,"cpp_ls test",xl,&error) &&
        xideProjectAddFile(&project,entry,"c",&error) && xideProjectAddFile(&project,header,"header",&error));
  xvalue* cfg=xideProjectConfigurationsJson(&project);
  xvalue* ca=xrtJsonParse(cvsv("{\"systemIncludes\":[],\"forcedIncludes\":[\"force.h\"],\"defines\":[\"FEATURE=1\"],\"undefines\":[]}"));
  CHECK(cfg && ca && xrtValueObjectSetNew(xrtValueArrayGet(cfg,0),cvsv("cAnalysis"),ca) &&
        xideProjectApplyConfigurations(&project,cfg,project.activeConfiguration,&error));
  xrtValueRelease(cfg);
  CHECK(xideProjectSave(&project,manifest,&error));
  if(!strcmp(f->server,"workspace")) {
   CHECK(xideWorkspaceCreate(&ws,"test",&error) && xideWorkspaceAddProject(&ws,manifest,NULL,&error) &&
         xideWorkspaceSave(&ws,workspace,&error));
   app.workspacePath=workspace;
  } else app.projectPath=manifest;
 }
 app.hidden=1; app.noSession=1; app.settingsPath=settings; app.disableAutomaticDiagnostics=1;
 if(!strcmp(f->server,"missing")) app.cServerPath="Z:/missing/cpp_ls.exe";
 CHECK(xideAppCreate(&app)==XUI_OK && xgeBegin()==XGE_OK); began=1;
 xide_c_language_view* v=app.cLanguageView;
 CHECK(xideEditorOpen(&app,xl,&error)); CHECK(input(&app,app.activeDocument)); CHECK(idle(&app,160) && !v->job);
 xide_document* xldoc=app.activeDocument;
 const char* draft="export \"xl_add\" func 加法(c_int a,c_int b) as c_int\n return a+b\nend\nfunc main(...) as int\n    return 0\nend\n";
 if(strcmp(f->server,"broken")) CHECK(replace(xldoc,draft));
 CHECK(xideEditorOpen(&app,entry,&error)); xide_document* c=app.activeDocument;
 CHECK(input(&app,c));
 if(!strcmp(f->server,"missing")) { CHECK(idle(&app,850) && replace(c,"int test;\n") && input(&app,c)); goto cleanup; }
 CHECK(xideCCompletionViewServer(&app));
 if(!strcmp(f->server,"sdk")) {
  CHECK(complete(&app,c,"#include <stdio.h>\nint main(void){pri;}\n","{pri",'n',"printf"));
  CHECK(key(&app,XUI_KEY_ESCAPE,0));
  CHECK(complete(&app,c,"#include <stdio.h>\nint main(void){prin;}\n","{prin",0,"printf"));
  CHECK(key(&app,XUI_KEY_ESCAPE,0));
  CHECK(complete(&app,c,"#include <xrt_decl.h>\nint main(void){xstrview str={0}; str;}\n","0}; str",'.',"Size"));
  CHECK(key(&app,XUI_KEY_ESCAPE,0));
  CHECK(complete(&app,c,"#include <xge.h>\n#include <xui.h>\nint main(void){xui_rect_t rect={0}; rect;}\n","0}; rect",'.',"fH"));
  goto cleanup;
 }
 const char* initial="#include \"types.h\"\nint main(void){ Box box={0}; /*中文😀*/ box; return 0; }\n";
 CHECK(complete(&app,c,initial,"*/ box",'.',"value"));
 fprintf(stderr,"bridge: %s\n",xideCLanguageViewMessage(&app));
 if(projectMode && strcmp(f->server,"broken")) CHECK(!strstr(xideCLanguageViewMessage(&app),"声明暂不可用"));
 xide_c_completion_job* original=v->job;
 CHECK(key(&app,XUI_KEY_ENTER,0) && strstr(xuiCodeEditGetText(c->editor),"box.value"));
 CHECK(key(&app,'Z',XUI_MOD_CTRL) && !strstr(xuiCodeEditGetText(c->editor),"box.value"));
 CHECK(complete(&app,c,"#include <time.h>\nint main(void){struct tm *ptr; ptr-;}\n","ptr-",'>',"tm_sec"));
 CHECK(v->job==original && key(&app,XUI_KEY_ESCAPE,0));
 if(projectMode) {
  CHECK(complete(&app,c,"#if FEATURE\nint main(void){Forced f; f;}\n#endif\n","f; f",'.',"enabled"));
  CHECK(key(&app,XUI_KEY_ESCAPE,0));
 }
 CHECK(replace(c,"int plus(int a,int b){return a+b;}\nint main(void){return plus(1);}\n"));
 WAIT(v->diagnosticCount>0);
 const char* clean="#include \"types.h\"\nint main(void){Box box={0};return box.value;}\n";
 CHECK(replace(c,clean) && position(&app,c,(int)(strstr(clean,".value")-clean+2)));
 WAIT(v->symbolCount && !v->diagnosticCount && cvcurrent(v));
 CHECK(xideCLanguageViewAction(&app,XIDE_ACTION_HOVER));
 WAIT(v->hoverResult!=NULL);
 CHECK(strstr(xuiTextEditGetText(v->hoverText),"value"));
 CHECK(key(&app,XUI_KEY_ESCAPE,0) && xideCLanguageViewAction(&app,XIDE_ACTION_DEFINITION));
 WAIT(app.activeDocument!=c);
 xide_document* h=app.activeDocument;
 CHECK(xidePathLexicalEqual(h->path,header) && replace(h,"typedef struct Box { int unsaved; } Box;\n"));
 CHECK(complete(&app,c,initial,"*/ box",'.',"unsaved"));
 CHECK(key(&app,XUI_KEY_ESCAPE,0) && replace(h,"typedef struct Box { int edited; } Box;\n"));
 CHECK(complete(&app,c,initial,"*/ box",'.',"edited"));
 if(projectMode) {
  if(!strcmp(f->server,"broken")) CHECK(replace(xldoc,draft) && settle(&app));
  const char* exported="int main(void){ return xl_add(2,3); }\n";
  CHECK(replace(c,exported) && position(&app,c,(int)(strstr(exported,"xl_add")-exported+2)));
  WAIT(v->symbolCount && cvcurrent(v));
  CHECK(xideCLanguageViewAction(&app,XIDE_ACTION_DEFINITION));
  WAIT(!v->definition.token);
  CHECK(app.activeDocument==xldoc);
 }
 char* cache=xidePathResolve(root,".cppls"); char* database=xidePathResolve(root,"compile_commands.json");
 CHECK(cache && database && !xidePathExists(cache) && !xidePathExists(database)); free(cache); free(database);
cleanup:
 printf("cpp_ls %s: %d checks, failed=%d\n",f->server,f->checks,f->failed);
 if(began) xgeEnd();
 xideAppDestroy(&app); xideWorkspaceClear(&ws); xideProjectClear(&project);
 free(root); free(entry); free(header); free(xl); free(manifest); free(workspace); free(settings); free(force);
 xgeQuit(); return XGE_OK;
}
static DWORD WINAPI worker(void* data) { fixture* f=data; if(!SetThreadDesktop(f->desktop)) return 1; xge_desc_t d={0}; d.iWidth=1600; d.iHeight=1000; d.sTitle="C semantic verification"; d.iFlags=XGE_INIT_WINDOW|XGE_INIT_HIGHDPI; d.iRunMode=XGE_RUN_GAME_LOOP; int r=xgeInit(&d); if(r==XGE_OK) r=xgeRun(verify,f); xgeUnit(); return r==XGE_OK && f->started && !f->failed ? 0 : 1; }
int main(int argc,char** argv) { if(argc!=3 || !xrtDirCreateAll(argv[1])) return 2; fixture f={.directory=argv[1],.server=argv[2]}; wchar_t name[100]; swprintf(name,100,L"CSemanticVerification-%lu",GetCurrentProcessId()); f.desktop=CreateDesktopW(name,NULL,NULL,0,DESKTOP_CREATEWINDOW|DESKTOP_READOBJECTS|DESKTOP_WRITEOBJECTS|DESKTOP_ENUMERATE,NULL); if(!f.desktop) return 1; HANDLE t=CreateThread(NULL,0,worker,&f,0,NULL); DWORD code=1; if(t) { if(WaitForSingleObject(t,240000)!=WAIT_OBJECT_0) { fputs("cpp_ls_view_test timed out\n",stderr); ExitProcess(1); } GetExitCodeThread(t,&code); CloseHandle(t); } CloseDesktop(f.desktop); return (int)code; }
