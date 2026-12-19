#include "app/xide_app.h"
#include "ui/form_view.h"
#include "ui/form_preview.h"
#include "theme/theme.h"
#include "platform/startup_alias.h"
#include "platform/path.h"
#include "platform/file_io.h"
#include "services/catalog_sources.h"
#include "platform/window_state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <shellapi.h>
#include <math.h>
#if XIDE_ENABLE_C_LSP
#define XIDE_C_SERVER_HELP "  --c-server PATH.exe  select cpp_ls for C completion\n"
#else
#define XIDE_C_SERVER_HELP ""
#endif
static int parseArguments(xide_app* app, int argc, char** argv)
{
    int positional=0;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--help")) {
            puts("  --preview-form PATH [--size WIDTH HEIGHT]  open a standalone form preview");
            puts("xlang IDE development workbench\n  [file.c|file.xl|project.xlp|workspace.xlw]  open a build target\n  --size WIDTH HEIGHT  initial window size\n  --dpi-scale N  diagnostic render scale (0.5-8)\n  --frames N  bounded render smoke test\n  --hidden    hide this program's smoke-test window\n  --screenshot PATH.png  capture the final bounded frame\n  --workspace PATH.xlw  open a workspace\n  --project PATH.xlp    open a standalone project\n  --open-file PATH  open an editable UTF-8 file\n  --select-project ID   initially selected project\n  --catalog PATH.json  use an explicit command catalog\n  --command ID         initially selected command help\n  --help-chapter N      initially scroll to a help chapter (0-based)\n  --command-search TEXT filter command catalog\n  --compiler PATH.exe  select xlang toolchain\n" XIDE_C_SERVER_HELP "  --settings PATH.json  use an explicit preferences file\n  --session-root PATH  isolate session and recovery storage\n  --diagnostic-root PATH  isolate fatal error reports\n  --no-session         disable session restore and persistence\n  --no-auto-diagnostics use explicit xlang checks\n  --configuration ID   select project build configuration\n  --show-settings open unified settings\n  --font-settings open diagnostic code font preferences\n  --ui-font-settings open interface font preferences\n  --recovery-manager open session and recovery manager\n  --edit-configurations open selected project configuration editor\n  --task build|run|build-file|run-file|test  start a task\n  --wait-task          wait up to 30s before bounded render exits\n  --theme classic-light|graphite-dark|warm-white|ocean"); return 1;
        }
        if (!strcmp(argv[i], "--hidden")) app->hidden = 1;
        else if (!strcmp(argv[i],"--profile-smoke") && i+1<argc) app->profileSmoke=argv[++i];
        else if (!strcmp(argv[i],"--xlpm-smoke") && i+1<argc) app->packageSmoke=argv[++i];
        else if (!strcmp(argv[i],"--debug-smoke")) app->debugSmoke=1;
        else if(!strcmp(argv[i],"--dpi-scale") && i+1<argc) { char* end; float scale=strtof(argv[++i],&end); if(*end || !isfinite(scale) || scale<0.5f || scale>8) return -1; app->dpiOverride=scale; }
        else if (!strcmp(argv[i], "--size") && i + 2 < argc) { char* end; long width=strtol(argv[++i],&end,10); if(*end || width<640 || width>7680) return -1; long height=strtol(argv[++i],&end,10); if(*end || height<480 || height>4320) return -1; app->viewportWidth=(int)width; app->viewportHeight=(int)height; app->windowSizeExplicit=1; }
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) {
            char* end; long frames = strtol(argv[++i], &end, 10);
            if (*end || frames < 1 || frames > 10000) return -1;
            app->maxFrames = (int)frames;
        } else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) app->screenshot = argv[++i];
        else if (!strcmp(argv[i], "--diagnostic-root") && i + 1 < argc) app->diagnosticRoot=argv[++i];
        else if (!strcmp(argv[i], "--workspace") && i + 1 < argc) app->workspacePath=argv[++i];
        else if (!strcmp(argv[i], "--project") && i + 1 < argc) app->projectPath=argv[++i];
        else if ((!strcmp(argv[i], "--open-file") || !strcmp(argv[i], "--preview-file")) && i + 1 < argc) app->initialFile=argv[++i];
        else if (!strcmp(argv[i], "--select-project") && i + 1 < argc) app->initialSelectedProject=argv[++i];
        else if (!strcmp(argv[i], "--catalog") && i + 1 < argc) app->catalogPath=argv[++i];
        else if (!strcmp(argv[i], "--command") && i + 1 < argc) app->initialCommand=argv[++i];
        else if (!strcmp(argv[i], "--command-search") && i + 1 < argc) app->initialCommandSearch=argv[++i];
        else if (!strcmp(argv[i], "--help-chapter") && i + 1 < argc) { char* end; long chapter=strtol(argv[++i],&end,10); if(*end || chapter<0 || chapter>4096) return -1; app->initialChapter=(int)chapter; app->initialChapterRequested=1; }

#if XIDE_ENABLE_C_LSP
 else if (!strcmp(argv[i], "--c-server") && i + 1 < argc) app->cServerPath=argv[++i];
#endif

        else if (!strcmp(argv[i], "--compiler") && i + 1 < argc) app->compilerPath=argv[++i];
        else if (!strcmp(argv[i], "--session-root") && i + 1 < argc) app->sessionRoot=argv[++i];
        else if (!strcmp(argv[i], "--no-session")) app->noSession=1;
        else if (!strcmp(argv[i], "--no-auto-diagnostics")) app->disableAutomaticDiagnostics=1;
        else if (!strcmp(argv[i], "--settings") && i + 1 < argc) app->settingsPath=argv[++i];
        else if (!strcmp(argv[i], "--configuration") && i + 1 < argc) app->configurationId=argv[++i];
        else if (!strcmp(argv[i], "--recovery-manager")) app->initialRecovery=1;
        else if (!strcmp(argv[i], "--ui-font-settings")) app->initialUiFontSettings=1;
        else if (!strcmp(argv[i], "--about")) app->initialAbout=1;
        else if (!strcmp(argv[i], "--show-settings")) app->initialSettings=1;
        else if (!strcmp(argv[i], "--font-settings")) app->initialFontSettings=1;
        else if (!strcmp(argv[i], "--edit-configurations")) app->initialConfigurations=1;
        else if (!strcmp(argv[i], "--wait-task")) app->waitTask=1;
        else if (!strcmp(argv[i], "--task") && i + 1 < argc) { const char* task=argv[++i]; if(!strcmp(task,"build")) app->initialTask=XIDE_ACTION_BUILD; else if(!strcmp(task,"run")) app->initialTask=XIDE_ACTION_RUN; else if(!strcmp(task,"build-file")) app->initialTask=XIDE_ACTION_BUILD_FILE; else if(!strcmp(task,"run-file")) app->initialTask=XIDE_ACTION_RUN_FILE; else if(!strcmp(task,"test")) app->initialTask=XIDE_ACTION_TEST; else return -1; }
        else if (!strcmp(argv[i], "--theme") && i + 1 < argc) {
            int theme = ideThemeFind(argv[++i]); if (theme < 0) return -1; app->theme = theme; app->themeExplicit=1;
        } else if(argv[i][0]!='-' && !positional) {
            const char* path=argv[i]; positional=1;
            if(xidePathHasExtension(path,".xlw") && !app->workspacePath && !app->projectPath) app->workspacePath=path;
            else if(xidePathHasExtension(path,".xlp") && !app->workspacePath && !app->projectPath) app->projectPath=path;
            else if((xidePathHasExtension(path,".c") || xidePathHasExtension(path,".xl") || xideFormViewPath(path)) && !app->initialFile) app->initialFile=path;
            else return -1;
        } else return -1;
    }
    if ((app->hidden || app->screenshot) && app->maxFrames == 0) return -1;
    if(app->packageSmoke && (!app->hidden || !app->maxFrames || !app->projectPath || !app->noSession || app->profileSmoke || app->debugSmoke || app->initialTask)) return -1;
    if(app->profileSmoke && (!app->hidden || !app->maxFrames || !app->initialFile || !app->noSession || app->debugSmoke)) return -1;
    if(app->debugSmoke && (!app->hidden || !app->maxFrames || !app->initialFile || !app->noSession)) return -1;
    if(app->workspacePath && app->projectPath) return -1;
    if(app->waitTask && (!app->initialTask || !app->maxFrames)) return -1;
    return 0;
}
static char** utf8Arguments(int* count)
{
    wchar_t** wide=CommandLineToArgvW(GetCommandLineW(),count); if(!wide) return NULL;
    char** args=calloc((size_t)*count,sizeof(*args));
    for(int i=0;args && i<*count;++i) {
        int size=WideCharToMultiByte(CP_UTF8,0,wide[i],-1,NULL,0,NULL,NULL); args[i]=size ? malloc((size_t)size) : NULL;
        if(!args[i]) { for(int j=0;j<i;++j) free(args[j]); free(args); args=NULL; break; }
        WideCharToMultiByte(CP_UTF8,0,wide[i],-1,args[i],size,NULL,NULL);
    }
    LocalFree(wide); return args;
}
static void graphicsFailure(const xge_error_info_t* error,void* user)
{
    xide_app* app=user;
    if(!app || !error || error->bRecoverable || !error->sSubsystem || strcmp(error->sSubsystem,"graphics") || !error->sOperation || strcmp(error->sOperation,"sapp/wgl"))return;
    xideFailureSet(&app->failure,app->frames ? XIDE_FAILURE_RENDER : XIDE_FAILURE_WINDOW,"graphics",error->iCode,error->sMessage,error->sOperation);
}
/* Update clients from iterations 1-3 can install the language server only
   under its former name. Finish that one rename at first launch. Never
   replace an existing server or promote an unrelated old executable. */
static void finishServerRename(void)
{
    wchar_t module[32768];
    char path[131072];
    DWORD n=GetModuleFileNameW(NULL,module,32768);
    if(!n || n>=32768 || !WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,
        xideStartupResourceModule(module),-1,path,sizeof(path),NULL,NULL))return;
    xerror* previous=xrtTakeError();
    char* root=xidePathDirectory(path);
    char* target=root ? xidePathResolveLexical(root,"xlangs.exe") : NULL;
    char* source=root ? xidePathResolveLexical(root,"xlang-ls.exe") : NULL;
    if(source && target && !xideIoExists(target) && xideIoExists(source)){
        wchar_t* native=xidePathNativeWide(source);
        DWORD attr=native ? GetFileAttributesW(native) : INVALID_FILE_ATTRIBUTES;
        free(native);
        char* stamp=xidePathResolveLexical(root,"data/release.json");
        size_t size=0;
        unsigned char* bytes=stamp ? xideIoReadAllLimit(stamp,16384,&size) : NULL;
        xvalue* data=bytes ? xrtJsonParse((xstrview){(const char*)bytes,size}) : NULL;
        xrtFree(bytes);free(stamp);
        static const char key[]="windowsLanguageServerSha256";
        xvalue* hash=data ? xrtValueObjectGet(data,(xstrview){key,sizeof(key)-1}) : NULL;
        xstrview expected={0};
        if(!(attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) &&
           hash && xrtValueGetString(hash,&expected) && expected.Size==64){
            char digest[65];
            bytes=xideIoReadAllLimit(source,128u*1024u*1024u,&size);
            if(bytes && xideCatalogDigest(bytes,size,digest) && !memcmp(expected.Data,digest,64))
                (void)xideIoMove(source,target,0);
            xrtFree(bytes);
        }
        xrtValueRelease(data);
    }
    free(source);free(target);free(root);
    xrtErrorFree(xrtTakeError());xrtSetErrorTake(previous);
}
int main(void)
{
    xide_app app = {0};int argc=0,automated=0,exitCode=0;char** argv=utf8Arguments(&argc);
    if(!argv) { xideFailureSet(&app.failure,XIDE_FAILURE_ARGUMENTS,"Win32",ERROR_NOT_ENOUGH_MEMORY,"Unable to read UTF-8 startup arguments.","utf8Arguments"); exitCode=1;goto report; }
    int preview=xideFormPreviewCommand(argc,argv);
    if(preview>=0) { exitCode=preview; goto report; }
    /* Detect automation and its isolated log directory even when parsing stops
       at an earlier invalid argument. No dialog is allowed to stall a gate. */
    for(int i=1;i<argc;++i) {
        if(!strcmp(argv[i],"--hidden") || !strcmp(argv[i],"--frames"))automated=1;
        if(!strcmp(argv[i],"--diagnostic-root") && i+1<argc)app.diagnosticRoot=argv[++i];
    }
    int arguments = parseArguments(&app, argc, argv);
    if(arguments!=0) {
        if(arguments<0) { xideFailureSet(&app.failure,XIDE_FAILURE_ARGUMENTS,"arguments",2,"Invalid arguments; use --help.","parseArguments"); fputs("Invalid arguments; use --help.\n",stderr); exitCode=2; }
    } else {
        int aliasExit=0;unsigned long aliasError=0;int alias=xideStartupAliasMaybe(&aliasExit,&aliasError);
        if(alias>0) {exitCode=aliasExit;goto report;}
        if(alias<0) {xideFailureSet(&app.failure,XIDE_FAILURE_WINDOW,"Win32",(int)aliasError,"Unable to prepare a verified short startup path for the IDE.","startupAlias");exitCode=1;goto report;}
        finishServerRename();
        xge_desc_t desc = {0}; desc.iWidth = app.viewportWidth ? app.viewportWidth : 1280; desc.iHeight = app.viewportHeight ? app.viewportHeight : 800; desc.sTitle = "xlang IDE";
        desc.iFlags = XGE_INIT_WINDOW | XGE_INIT_VSYNC | XGE_INIT_HIGHDPI;
        app.highDpi=1;
        if (!app.maxFrames) desc.iFlags |= XGE_INIT_ON_DEMAND;
        desc.iRunMode = XGE_RUN_GAME_LOOP; desc.iTargetFPS = app.maxFrames ? 60 : 30;
        int result = xgeInit(&desc);
        if(result!=XGE_OK)xideFailureSet(&app.failure,XIDE_FAILURE_WINDOW,"XGE",result,"Unable to initialize the window and graphics environment.","xgeInit");
        if (result == XGE_OK) { xgeSetErrorCallback(graphicsFailure,&app); xideWindowSetApplicationIcon(xgePlatformNativeHandle()); xgeRenderRequest(); result = xgeRun(xideAppFrame, &app); }
        if (app.frameError) result = app.frameError;
        if (result == XGE_OK && (app.frames == 0 || (app.maxFrames && app.frames < app.maxFrames))) result = XGE_ERROR;
        if (result != XGE_OK) {
            xideFailureSet(&app.failure,app.frames ? XIDE_FAILURE_RENDER : XIDE_FAILURE_STARTUP,"XGE",result,"The IDE stopped before rendering completed.","xgeRun");
            xideAppFailureRecovery(&app);fprintf(stderr, "xlang IDE startup/render failed: %d\n", result);
        }
        xideAppDestroy(&app); xgeSetQuitRequestCallback(NULL,NULL); xgeSetErrorCallback(NULL,NULL); xgeUnit(); exitCode=result==XGE_OK && !app.taskExit ? 0 : 1;
    }
report:
    if(app.failure.kind) {
        if(app.noSession)xideFailureRecovery(&app.failure,XIDE_FAILURE_RECOVERY_DISABLED,NULL);
        fprintf(stderr,"xlang IDE failure: stage=%d domain=%s code=%d recovery=%d detail=%s\n",app.failure.kind,app.failure.domain,app.failure.code,app.failure.recovery,app.failure.detail);
        xide_failure_report diagnostic={0};
        if(!automated || app.diagnosticRoot) {
            if(xideFailureWrite(&app.failure,app.diagnosticRoot,app.frames,&diagnostic))fprintf(stderr,"xlang IDE diagnostic: %s\n",diagnostic.path);
            else fprintf(stderr,"xlang IDE diagnostic could not be written: %lu\n",diagnostic.error);
        }
#ifdef XIDE_GUI
        if(!automated)xideFailureShow(&app.failure,&diagnostic);
#endif
    }
    for(int i=0;argv && i<argc;++i) free(argv[i]);
    free(argv);
    return exitCode;
}
