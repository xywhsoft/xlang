#include "ui/debug_view.h"
#include "ui/profile_view.h"
#include "ui/native_edit_view.h"
#include "ui/symbol_rename_view.h"
#include "ui/association_view.h"
#include "ui/about_view.h"
#include "ui/home_view.h"
#include "ui/import_view.h"
#include "ui/template_view.h"
#include "ui/rename_view.h"
#include "ui/file_changes_view.h"
#include "app/xide_app.h"
#include "services/file_sync.h"
#include "services/file_rebind.h"
#include "theme/theme.h"
#include "ui/workspace_view.h"
#include "ui/editor_view.h"
#include "ui/form_view.h"
#include "designer/uid/uidesign_xui.h"
#include "ui/task_view.h"
#include "ui/main_toolbar.h"
#include "services/execution_target.h"
#include "ui/configuration_view.h"
#include "ui/references_view.h"
#include "ui/resource_view.h"
#include "ui/toolchain_view.h"
#include "ui/package_view.h"
#include "ui/language_view.h"
#if XIDE_ENABLE_C_LSP
#include "ui/c_language_view.h"
#endif
#include "ui/catalog_view.h"
#include "ui/completion_view.h"
#if XIDE_ENABLE_C_LSP
#include "ui/c_completion_view.h"
#endif
#include "services/session.h"
#include "services/editor_font.h"
#include "services/ui_font.h"
#include "ui/font_view.h"
#include "ui/settings_view.h"
#include "services/preferences.h"
#include "ui/goto_view.h"
#include "ui/recovery_view.h"
#include "platform/path.h"
#include "platform/window_state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "services/update_client.h"
#include <math.h>
#define TRY_DOMAIN(call,domain_) do { int result_ = (call); if (result_ != 0) { xideFailureSet(&app->failure,app->frames ? XIDE_FAILURE_RENDER : XIDE_FAILURE_STARTUP,domain_,result_,"The interface could not create or render a required resource.",#call); fprintf(stderr, "workbench call failed at %s:%d: %s -> %d\n", __FILE__, __LINE__, #call, result_); return result_; } } while (0)
#define TRY(call) TRY_DOMAIN(call,"XUI")
#define TRY_XGE(call) TRY_DOMAIN(call,"XGE")
static void reportError(xui_context context, const xui_error_info_t* error, void* user)
{
    (void)context; xide_app* app=user;
    if(app->maxFrames) { app->frameError=error->iCode; xideFailureSet(&app->failure,XIDE_FAILURE_RENDER,"XUI",error->iCode,error->sMessage,error->sOperation); }
    int panel=-1; for(xui_widget widget=error->pWidget;widget && panel<0;widget=xuiWidgetGetParent(widget)) for(int i=0;i<XIDE_WINDOW_COUNT;++i) if(app->panels[i]==widget) { panel=i; break; }
    xui_rect_t rect=error->pWidget ? xuiWidgetGetWorldRect(error->pWidget) : (xui_rect_t){0};
    const char* type=error->pWidget ? xuiWidgetTypeGetName(xuiWidgetGetType(error->pWidget)) : "context";
    fprintf(stderr, "XUI %d: %s: %s (panel=%d, widget=%s, rect=%d,%d,%d,%d, cache=%d)\n", error->iCode, error->sOperation, error->sMessage,panel,type,rect.fX,rect.fY,rect.fW,rect.fH,error->pWidget ? xuiWidgetGetCachePolicy(error->pWidget).iPolicy : -1);
}
static int createTarget(xide_app* app, int width, int height)
{
    xui_surface_desc_t desc = {0};
    desc.iKind = XUI_SURFACE_KIND_TEXTURE; desc.iWidth = width; desc.iHeight = height;
    desc.iFormat = XUI_SURFACE_FORMAT_RGBA8;
    desc.iFlags = XUI_SURFACE_USAGE_TARGET | XUI_SURFACE_ALPHA_PREMULTIPLIED;
    xui_surface target = NULL;
    TRY(xuiSurfaceCreate(app->context,&target,&desc));
    if (app->target) xuiSurfaceReleaseChecked(app->target);
    app->target = target; return XUI_OK;
}
static int quitRequest(void* user)
{
    xide_app* app=user;int native=xideSymbolRenameBeforeQuit(app);if(!native)return 0;
    if(xideActionsHasModal(app) || xideAssociationViewBusy(app)) return 0;
    if(native==2)return xideUpdateOnQuit(app);
    xideMessageBeginQuit(app);
    if(!xideWorkspaceQuitRequest(app)) { xideMessageEndOperation(app);return 0; }
    xideMessageEndOperation(app);
    xide_model_error error={0};
    if(!xideSessionSave(app,1,&error)) fprintf(stderr,"session on exit: %s\n",error.message);
    return xideUpdateOnQuit(app);
}
void xideAppLoadSettings(xide_app* app)
{
    if(app->preferencesInitialized) return;
    app->preferencesInitialized=1;
    char* path=app->settingsPath ? xidePathResolve(NULL,app->settingsPath) : app->hidden ? NULL : xideSettingsDefaultPath();
    if(path) { xide_model_error error={0}; if(!xideSettingsLoad(&app->preferences,path,&error)) fprintf(stderr,"preferences: %s\n",error.message); free(path); }
}
static float effectiveScale(xide_app* app)
{
    if(app->dpiOverride>0) return app->dpiOverride;
    /* The SDK resize ratio uses rounded integer window dimensions. Native DPI
       stays constant across those resizes; low-DPI test hosts keep the SDK ratio. */
    if(app->highDpi && xgePlatformNativeHandle()) return xideWindowDpi(xgePlatformNativeHandle())/96.0f;
    xge_platform_runtime_t runtime={0};
    return xgePlatformRuntimeGet(&runtime)==XGE_OK && isfinite(runtime.fDpiScale) && runtime.fDpiScale>=0.5f && runtime.fDpiScale<=8 ? runtime.fDpiScale : 1;
}
int xideAppCreate(xide_app* app)
{
    xideAppLoadSettings(app);
    const xide_settings_options* options=xideSettingsOptions(&app->preferences);
    if(!app->themeExplicit && options->theme>=0)app->theme=options->theme;
    if(!options->automaticDiagnostics)app->disableAutomaticDiagnostics=1;
    if (app->hidden) ShowWindow((HWND)xgePlatformNativeHandle(), SW_HIDE);
    app->dpiScale=effectiveScale(app);
    app->viewportWidth=(int)lroundf(xgeGetWidth()/app->dpiScale); app->viewportHeight=(int)lroundf(xgeGetHeight()/app->dpiScale);
    TRY(xuiSetDefaultLanguage(XUI_LANGUAGE_ZH));
    TRY(xuiCreate(&app->context)); TRY(xuiSetRenderScale(app->context,app->dpiScale));
    TRY(xuiSetLanguage(app->context, XUI_LANGUAGE_ZH)); TRY(xuiSetErrorCallback(app->context, reportError, app));
    TRY(xuiInputViewport(app->context,app->viewportWidth,app->viewportHeight));
    TRY(xuiInputDpi(app->context,app->dpiScale));
    TRY(ideThemeInit(app->context, app->theme));
    TRY(createTarget(app, app->viewportWidth, app->viewportHeight));
    TRY(xideUiFontStart(app));
    TRY(xideEditorFontStart(app));
    TRY(xidePreferencesStartDocument(app));
    TRY(xuiSetDefaultFont(app->context, app->uiFont));
    app->startupAsync=1;
    TRY(xideWorkbenchCreate(app)); TRY(xideUiFontInitialize(app));
    TRY(xideCatalogViewDocumentFont(app));
    /* Draw composition inline; the operating system retains candidate UI. */
    int result=xgeImeSetMode(XGE_IME_MODE_COMPOSITION);
    if(result==XGE_ERROR_UNSUPPORTED) result=xgeImeSetMode(XGE_IME_MODE_NATIVE);
    if(result!=XGE_OK) { xideFailureSet(&app->failure,XIDE_FAILURE_STARTUP,"XGE",result,"Unable to initialize the text input interface.","xgeImeSetMode"); return result; }
    xgeSetQuitRequestCallback(quitRequest,app);
    if((app->workspacePath || app->projectPath) && (app->noSession || (app->hidden && !app->sessionRoot))) {
        xide_model_error error={0};
        if(!xideWorkspaceOpen(app,app->workspacePath ? app->workspacePath : app->projectPath,app->projectPath!=NULL,&error)) {
            xideFailureSet(&app->failure,XIDE_FAILURE_WORKSPACE,"model",error.code,error.message,"xideWorkspaceOpen");
            fprintf(stderr,"workspace startup failed: %s\n",error.message); return XUI_ERROR;
        }
    }
    if(!xideSessionStart(app)) { xideFailureSet(&app->failure,XIDE_FAILURE_STARTUP,"XUI",XUI_ERROR_OUT_OF_MEMORY,"Unable to initialize the session and recovery interface.","xideSessionStart"); return XUI_ERROR_OUT_OF_MEMORY; }
    if(app->initialSelectedProject) {
        if(!xideWorkspaceViewSelectProject(app,app->initialSelectedProject)) {
            xideFailureSet(&app->failure,XIDE_FAILURE_WORKSPACE,"XUI",XUI_ERROR,"Selected project ID not found.","xideWorkspaceViewSelectProject");
            fputs("Selected project ID not found.\n",stderr); return XUI_ERROR;
        }
    }
    if(app->initialFile && !xideWorkspaceOpenFile(app,app->initialFile)) { xideFailureSet(&app->failure,XIDE_FAILURE_DOCUMENT,"XUI",XUI_ERROR,app->initialFile,"xideWorkspaceOpenFile"); return XUI_ERROR; }
    if(app->initialCommandSearch && xideCatalogViewSearch(app,app->initialCommandSearch)!=XUI_OK) { xideFailureSet(&app->failure,XIDE_FAILURE_COMMAND,"XUI",XUI_ERROR,"Unable to filter the command catalog.","xideCatalogViewSearch"); return XUI_ERROR; }
    if(app->initialCommand && xideCatalogViewSettled(app)) { const xide_command* command=xideCatalogFind(&app->catalog,app->initialCommand); if(!command) { xideFailureSet(&app->failure,XIDE_FAILURE_COMMAND,"XUI",XUI_ERROR,app->initialCommand,"xideCatalogFind"); return XUI_ERROR; } xideWorkbenchShowHelp(app,(int)(command-app->catalog.entries));app->initialCommand=NULL; }
    if(app->initialTask) { app->taskStartMs=GetTickCount64(); xideDispatchAction(app,app->initialTask); }
    if(app->initialConfigurations && !xideConfigurationViewOpen(app)) return XUI_ERROR;
    if(app->initialFontSettings && !xideFontViewOpen(app)) return XUI_ERROR;
    if(app->initialRecovery && !xideRecoveryViewOpen(app)) return XUI_ERROR;
    if(app->initialUiFontSettings && !xideFontViewOpenUi(app)) return XUI_ERROR;
    if(app->initialAbout && !xideAboutViewOpen(app)) return XUI_ERROR;
    if(app->initialSettings && !xideSettingsViewOpen(app,app->initialSettings-1))return XUI_ERROR;
    xide_model_error syncError={0}; if(!xideFileSyncStart(app,&syncError)) { xideFailureSet(&app->failure,XIDE_FAILURE_STARTUP,"model",syncError.code,syncError.message,"xideFileSyncStart"); fprintf(stderr,"file monitor startup: %s\n",syncError.message); return XUI_ERROR; }
    return xideWorkbenchApplyTheme(app, app->theme);
}
void xideAppDestroy(xide_app* app)
{
    if(xideLanguageEditApplyShutdown(app)!=XUI_OK)return;
    xideUpdateDestroy(app);xideAssociationViewDestroy(app);

#if XIDE_ENABLE_C_LSP
 xideCLanguageViewStop(app); xideCCompletionViewStop(app);
#endif
 xideCompletionViewStop(app); xideLanguageViewStop(app);
    xidePackageStop(app);
    xideToolchainViewStop(app);
    if(app->context) xideFileDialogDestroy(app);
    xideFileSyncStop(app);
    xideFileRebindDestroy(app->fileRebind); app->fileRebind=NULL; xrtValueRelease(app->fileRebindReading); app->fileRebindReading=NULL;
    xideRecoveryViewStop(app);
    xideSettingsViewStop(app);
    free(app->documentFontPath);app->documentFontPath=NULL;
    xideSettingsClear(&app->preferences); free(app->codeFontPath); app->codeFontPath=NULL; free(app->uiFontPath); app->uiFontPath=NULL;
    xideSessionDestroy(app); free(app->projectSessionPath); app->projectSessionPath=NULL;
    for(int i=0;i<XIDE_LAYOUT_MODE_COUNT;++i) {
        xrtValueRelease(app->workbenchLayouts[i]); app->workbenchLayouts[i]=NULL;
    }
    xideTasksDestroy(app->tasks); app->tasks=NULL;
    xideImportViewDestroy(app);
    xuiCodeFindScopeDestroy(app->editorFindScope); app->editorFindScope=NULL;
    if (app->context) {
        for(size_t i=0;i<app->documents.count;++i) xideFormViewClose(app,app->documents.items[i]);
        xideMessageDestroy(app); xideDialogDestroyAll(app); xideDocumentsClear(&app->documents); xuiDestroy(app->context);
    }
    uidClipboardDestroy(app->formClipboard); app->formClipboard=NULL;
    xideSettingsViewDestroy(app);
    xideActionsDestroy(app);
    xideAboutViewDestroy(app);
    xideMainToolbarDestroy(app);xideExecutionReset(app);
    xideHomeDestroy(app);
    xideCatalogViewDestroy(app); xideCatalogClear(&app->catalog);

#if XIDE_ENABLE_C_LSP
 xideCLanguageViewDestroy(app); xideCCompletionViewDestroy(app);
#endif
 xideCompletionViewDestroy(app); xideLanguageViewDestroy(app); xidePackageDestroy(app); xideToolchainViewDestroy(app); xideFileChangesViewDestroy(app); xideRecoveryViewDestroy(app); xideFontViewDestroy(app); xideGotoViewDestroy(app); xideTemplateViewDestroy(app); xideRenameViewDestroy(app); xideResourceViewDestroy(app); xideReferencesViewDestroy(app); xideConfigurationViewDestroy(app); xideProfileDestroy(app); xideDebugDestroy(app); xideTaskViewDestroy(app); xideWorkspaceViewDestroy(app); xideWorkspaceClear(&app->workspaceModel); free(app->selectedProject); app->selectedProject=NULL;
    if (app->codeFont && app->codeFont != app->uiFont) xuiFontReleaseChecked(app->codeFont);
    if (app->documentFont && app->documentFont!=app->uiFont && app->documentFont!=app->codeFont) xuiFontReleaseChecked(app->documentFont);
    if (app->uiFont) xuiFontReleaseChecked(app->uiFont);
    if (app->target) xuiSurfaceReleaseChecked(app->target);
    app->context = NULL; app->target = NULL; app->codeFont = app->uiFont = NULL;
}
int xideAppCapture(xide_app* app,const char* path)
{
    xui_surface_read_extent_t extent={0};
    int result=xuiSurfaceReadPixels(app->target,NULL,0,&extent); if(result!=XUI_OK) return result;
    int width=extent.iWidth,height=extent.iHeight;
    size_t size=(size_t)width*(size_t)height*4; unsigned char* pixels=malloc(size); if(!pixels) return XUI_ERROR_OUT_OF_MEMORY;
    result=xuiSurfaceReadPixels(app->target,pixels,width*4,&extent);
    if(result==XUI_OK) {
        result=xgeImageSavePNG(path,width,height,pixels,width*4);
        if(result!=XGE_OK)xideFailureSet(&app->failure,XIDE_FAILURE_RENDER,"XGE",result,"Unable to save the requested rendered image.","xgeImageSavePNG");
    }
    free(pixels); return result;
}
/* The first layout always runs, including IME positioning. The two catalog
   passes may change sizes or open a popup. Re-enter layout only if necessary. */
static int pendingWork(xui_context context,uint32_t flags)
{
    xui_widget roots[]={xuiGetRootWidget(context),xuiOverlayRoot(context)};
    for(int i=0;i<2;++i) if(roots[i]) {
        xui_debug_widget_info_t info={.iSize=sizeof(info)};
        if(xuiDebugWidgetInspect(roots[i],&info)!=XUI_OK ||
           (info.iSubtreeDirtyFlags & flags)) return 1;
    }
    return 0;
}

/* Compose into the retained viewport texture. Keep the normal full present
   because the window backbuffer need not preserve its previous contents. */
static int paintWorkbench(xide_app* app,int width,int height,int reset)
{
    xui_context context=app->context;
    xui_rect_i_t full={0,0,width,height},damage[4];
    uint32_t background=ideThemeColor(app->theme,IDE_BG);
    int n=xuiGetDamageRects(context,damage,4);
    /* A stationary pointer or a snapped drag can request another frame
       without changing any pixels. Hidden widgets may keep style/cache flags
       until shown. A visible invalidation also records damage in XUI. */
    uint32_t structural=XUI_WIDGET_DIRTY_LAYOUT|XUI_WIDGET_DIRTY_TREE;
    if(!reset && n==0 && !pendingWork(context,structural|XUI_WIDGET_DIRTY_RENDER))
        return XUI_OK;
    if(!reset && n>0 && n<=4 &&
       app->dpiScale==floorf(app->dpiScale) && !pendingWork(context,structural)) {
        int64_t area=0;
        for(int i=0;i<n;++i) {
            xui_rect_i_t r=damage[i];
            if(r.iX<0 || r.iY<0 || r.iW<=0 || r.iH<=0 ||
               r.iX>width-r.iW || r.iY>height-r.iH) goto repaint;
            area+=(int64_t)r.iW*r.iH;
        }
        if(area<=(int64_t)width*height/3*2) {
            for(int i=0;i<n;++i) {
                xui_rect_i_t r=damage[i];
                xui_rect_t box={r.iX,r.iY,r.iW,r.iH};
                TRY(xuiSurfaceClearRect(app->target,box,background));
            }
            TRY(xuiRender(context,app->target,damage,n));
            return XUI_OK;
        }
    }
repaint:
    TRY(xuiSurfaceClear(app->target,background));
    TRY(xuiRender(context,app->target,&full,1));
    return XUI_OK;
}

static int frame(void* user)
{
    xide_app* app = user;
    if (!app->context) TRY(xideAppCreate(app));
    TRY_XGE(xgeBegin());
    float scale=effectiveScale(app);
    int reset=!app->frames || scale!=app->dpiScale;
    if(scale!=app->dpiScale) {
        /* Scale and viewport/font changes invalidate these bitmaps. Release them
           before recreating resources so old layouts do not amplify the peak. */
        TRY(xuiPurgeCaches(app->context,0));
        TRY(xuiSetRenderScale(app->context,scale)); app->dpiScale=scale;
        TRY(xuiInputDpi(app->context,scale));
    }
    int width=(int)lroundf(xgeGetWidth()/scale),height=(int)lroundf(xgeGetHeight()/scale);
    if (width != app->viewportWidth || height != app->viewportHeight) {
        /* Release old-layout caches before allocating the new viewport target. */
        TRY(xuiPurgeCaches(app->context,0));
        reset=1;
        TRY(createTarget(app, width, height));
        app->viewportWidth = width; app->viewportHeight = height;
        TRY(xuiInputViewport(app->context, (float)width, (float)height));
    }
    TRY(xidePlatformHandleInput(app)); TRY(xuiDispatchPendingEvents(app->context)); xideFormViewsPoll(app); xideFileDialogPoll(app); xideMessagePoll(app); xideSettingsViewPoll(app); xideEditorPoll(app); xideFileSyncPoll(app); xideFileChangesViewPoll(app); xideTaskViewPoll(app); xideDebugPoll(app); xideProfilePoll(app); xideLanguageViewPoll(app);
#if XIDE_ENABLE_C_LSP
 xideCLanguageViewPoll(app);
#endif
 xideToolchainViewPoll(app); xidePackagePoll(app); xideRecoveryViewPoll(app);
    xideAssociationViewPoll(app);xideUpdatePoll(app);
    if(app->frameError)return app->frameError;
    xideWorkbenchLayout(app); TRY(xuiLayout(app->context));
    xideCatalogViewLayout(app);
    if(pendingWork(app->context,XUI_WIDGET_DIRTY_LAYOUT)) TRY(xuiLayout(app->context));
    TRY(xuiTerminalFit(app->panels[XIDE_TERMINAL]));
    if(app->initialChapterRequested && xideCatalogViewSettled(app)) {
        if(!xideHelpJump(xideCatalogHelpDocument(app),(size_t)app->initialChapter)) return XUI_ERROR_INVALID_ARGUMENT;
        app->initialChapterRequested=0;
    }
    xideCatalogViewAfterLayout(app);
    if(pendingWork(app->context,XUI_WIDGET_DIRTY_LAYOUT)) TRY(xuiLayout(app->context));
    xideFormViewsAfterLayout(app); xideSessionAfterLayout(app); xideSessionPoll(app);
    TRY(xuiUpdate(app->context, xgeGetDelta()));
    /* Workers can finish while layout/update runs. Take already-ready work
       before drawing instead of adding a display interval to each handoff.
       Poll never waits; layout also includes a newly opened completion popup. */
    if(xideCompletionViewActive(app)) {
        xideCompletionViewPoll(app); TRY(xuiLayout(app->context));
    }
    TRY(xideCatalogViewPrepareRender(app));
    int painted=paintWorkbench(app,width,height,reset);
    if(painted!=XUI_OK) return painted;
    xgeClear(ideThemeColor(app->theme, IDE_BG));
    TRY(xuiContextXgeDrawSurface(app->context,app->target,(xui_rect_t){0},
        (xui_rect_t){0,0,xgeGetWidth(),xgeGetHeight()},XUI_COLOR_WHITE,XUI_SURFACE_DRAW_SCREEN_SPACE));
    ++app->frames;
    int taskDone=(!app->waitTask || xideTaskViewSettled(app)) && !xideRecoveryViewBusy(app) && xideFileSyncSettled(app) && xideCatalogViewSettled(app);
    if(app->profileSmoke && !xideProfileSmokeFrame(app))taskDone=0;
    if(app->packageSmoke && !xidePackageSmokeFrame(app))taskDone=0;
    if(app->debugSmoke && !xideDebugSmokeFrame(app))taskDone=0;
    if(app->waitTask && app->taskStartMs && GetTickCount64()-app->taskStartMs>30000) { app->taskExit=1; taskDone=1; }
    if (app->maxFrames > 0 && app->frames >= app->maxFrames && taskDone && app->screenshot) TRY(xideAppCapture(app,app->screenshot));
    TRY_XGE(xgeEnd());
    if (app->maxFrames > 0 && app->frames >= app->maxFrames && taskDone) {
    if(app->initialTask) { xide_task_info info={0}; xideTaskInfo(xideTaskViewSelected(app),&info); if(info.state!=XIDE_TASK_SUCCEEDED) app->taskExit=1; printf("Task #%llu: state=%d built=%d ran=%d code=%d tested=%d kind=%d %s\n",(unsigned long long)info.id,info.state,info.built,info.ran,info.exit.Code,info.tested,info.kind,info.error); printf("Task target: %s\n",xideTaskProjectName(xideTaskViewSelected(app))); }
        printf("xlang IDE: rendered %d frames; windows=%d panes=%d; C and xlang registered\n", app->frames,
               xuiDockPanelGetWindowCount(app->dock), xuiDockPanelGetPaneCount(app->dock));
        if(app->sessionRoot && !app->noSession) { xide_model_error error={0}; if(!xideSessionSave(app,0,&error)) { fprintf(stderr,"session snapshot failed: %s\n",error.message); app->frameError=XUI_ERROR; } }
        xgeQuit();
    }
    return XGE_OK;
}
static int validWglProc(PROC proc)
{
    return (UINT_PTR)proc>3 && proc!=(PROC)(INT_PTR)-1;
}

/* Sokol waits for buffer swaps between application callbacks. Allow the owner
   to take a ready completion sooner, while retaining on-demand rendering and
   restoring the driver's original interval before the completed popup swaps. */
static void completionSwap(xide_app* app,int waiting)
{
    if(app->maxFrames || app->completionSwapUnavailable) return;
    if(!waiting) app->completionSwapExpired=0;
    if(!app->completionSwapDeadline && (!waiting || app->completionSwapExpired)) return;

    uint64_t now=GetTickCount64();
    if(app->completionSwapDeadline && waiting && now<app->completionSwapDeadline) {
        xgeRenderRequestAfter((float)(app->completionSwapDeadline-now)/1000.f);
        return;
    }

    /* XGE owns the context and already loaded OpenGL. Keep this optimization
       optional even at executable load time. */
    HMODULE gl=GetModuleHandleW(L"opengl32.dll");
    if(!gl) return;
    union { FARPROC raw; PROC (WINAPI *call)(LPCSTR); } resolve={.raw=GetProcAddress(gl,"wglGetProcAddress")};
    union { FARPROC raw; HGLRC (WINAPI *call)(void); } current={.raw=GetProcAddress(gl,"wglGetCurrentContext")};
    if(!resolve.raw || !current.raw || !current.call()) return;
    union { PROC raw; BOOL (WINAPI *call)(int); } set={.raw=resolve.call("wglSwapIntervalEXT")};
    if(app->completionSwapDeadline) {
        if(validWglProc(set.raw) && set.call(app->completionSwapInterval)) {
            app->completionSwapDeadline=0;
            app->completionSwapExpired=waiting;
        }
        return;
    }
    union { PROC raw; int (WINAPI *call)(void); } get={.raw=resolve.call("wglGetSwapIntervalEXT")};
    if(!validWglProc(set.raw) || !validWglProc(get.raw) || (app->completionSwapInterval=get.call())<=0 || !set.call(0)) {
        app->completionSwapUnavailable=1;
        return;
    }
    app->completionSwapDeadline=now+75;
    xgeRenderRequestAfter(.075f);
}

int xideAppFrame(void* user)
{
    xide_app* app = user;
    /* Give queued input through presentation a short scheduling preference
       under CPU contention. Respect any non-default thread priority, and
       restore before idle work, recovery or a failed frame can return. */
    HANDLE thread=GetCurrentThread();
    int raised=app->context && xgeInputEventPendingCount()>0 &&
               GetThreadPriority(thread)==THREAD_PRIORITY_NORMAL &&
               SetThreadPriority(thread,THREAD_PRIORITY_ABOVE_NORMAL);
    int result = frame(user);
    if(raised)SetThreadPriority(thread,THREAD_PRIORITY_NORMAL);
    completionSwap(app,result==XGE_OK && xideCompletionViewWaiting(app));
    if (result != XGE_OK) {
        app->frameError = result;
        /* A handled frame failure bypasses the normal quit callback. Preserve
           edits still inside the periodic checkpoint debounce before teardown. */
        xideFailureSet(&app->failure,app->frames ? XIDE_FAILURE_RENDER : XIDE_FAILURE_STARTUP,"XGE",result,"Unable to continue the IDE interface.","xideAppFrame");
        xideAppFailureRecovery(app);
        xgeQuit();
    }
    return result;
}
void xideAppFailureRecovery(xide_app* app)
{
    if(app->failure.recovery!=XIDE_FAILURE_RECOVERY_UNAVAILABLE)return;
    if(app->noSession) { xideFailureRecovery(&app->failure,XIDE_FAILURE_RECOVERY_DISABLED,NULL);return; }
    if(xideSessionCanAttemptCheckpoint(app)) {
        xide_model_error error={0};
        if(xideSessionSave(app,0,&error))xideFailureRecovery(&app->failure,XIDE_FAILURE_RECOVERY_SAVED,NULL);
        else { xideFailureRecovery(&app->failure,XIDE_FAILURE_RECOVERY_FAILED,error.message);fprintf(stderr,"recovery checkpoint after frame failure: %s\n",error.message); }
    }
}
