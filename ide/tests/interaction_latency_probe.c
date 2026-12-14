/* Bounded workbench probe. Timings include the next frame, not OS input or display latency. */
#include "app/xide_app.h"
#include "ui/catalog_view.h"
#include "ui/editor_view.h"
#include "ui/form_view.h"
#include "ui/language_view.h"
#include "theme/theme.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

enum { SAMPLES=32 };
typedef struct {
    xide_app app;
    LARGE_INTEGER frequency;
    const char *file;
    int step, done, form, startLength, middle, tabs, queued, continuous, fine;
    int verify, pixelWidth, pixelHeight;
    xui_surface reference;
    unsigned char *pixels;
    float scrollStart;
} probe;

/* Optional correctness pass, separate from latency measurements. Recompose
   the same frame onto a fresh background, leaving the live target intact. */
static int compareFrame(probe *p)
{
    xide_app *a=&p->app;
    int w=0,h=0;
    if(xideDpiSurfaceReadPixels(a->dpiProxy,a->target,NULL,0,&w,&h)!=XUI_OK ||
       w<=0 || h<=0 || w>8192 || h>8192) return 0;
    size_t bytes=(size_t)w*h*4;
    if(!p->reference) {
        xui_surface_desc_t desc={0};
        if(a->proxy.surfaceGetDesc(&a->proxy,a->target,&desc)!=XUI_OK ||
           a->proxy.surfaceCreate(&a->proxy,&p->reference,&desc)!=XUI_OK) return 0;
        p->pixels=malloc(2*bytes);
        p->pixelWidth=w;
        p->pixelHeight=h;
    }
    xui_rect_i_t all={0,0,a->viewportWidth,a->viewportHeight};
    if(!p->pixels || p->pixelWidth!=w || p->pixelHeight!=h ||
       xideDpiSurfaceReadPixels(a->dpiProxy,a->target,p->pixels,w*4,&w,&h)!=XUI_OK ||
       a->proxy.surfaceClear(&a->proxy,p->reference,ideThemeColor(a->theme,IDE_BG))!=XUI_OK ||
       xuiRender(a->context,p->reference,&all,1)!=XUI_OK ||
       xideDpiSurfaceReadPixels(a->dpiProxy,p->reference,p->pixels+bytes,w*4,&w,&h)!=XUI_OK) return 0;
    if(!memcmp(p->pixels,p->pixels+bytes,bytes)) return 1;
    for(size_t i=0;i<bytes;++i) if(p->pixels[i]!=p->pixels[bytes+i]) {
        fprintf(stderr,"First pixel difference at (%zu,%zu)\n",i/4%w,i/4/w);
        break;
    }
    return 0;
}

static double nowMs(const probe *p)
{
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);
    return counter.QuadPart*1000.0/p->frequency.QuadPart;
}

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"step %d line %d: %s\n",p->step,__LINE__,#expr); xgeQuit(); return XGE_OK; } } while (0)

static int postInput(int type,float x,float y)
{
    xge_input_event_t event={.iSize=sizeof(event),.iFlags=XGE_INPUT_EVENT_FLAG_SYNTHETIC,.iType=type};
    if(type==XGE_EVENT_TEXT)event.iCodepoint='x';
    else if(type==XGE_EVENT_MOUSE_WHEEL){
        event.fX=x;
        event.fY=y;
        event.fDY=1;
    } else event.iKey=XGE_KEY_BACKSPACE;
    return xgeInputEventPost(&event)==XGE_OK;
}

static int tick(void *user)
{
    probe *p=user;
    xide_app *app=&p->app;
    if (!app->context) CHECK(xideAppCreate(app)==XUI_OK);
    if (app->frames<8 || !xideCatalogViewSettled(app)) {
        CHECK(app->frames<300 && xideAppFrame(app)==XGE_OK && !app->frameError);
        return XGE_OK;
    }
    if (!app->activeDocument) {
        xide_model_error error={0};
        if (p->tabs) {
            for (int n=0;n<23;++n) {
                xide_document *other=xideDocumentNew(&app->documents,n%2 ? "xlang" : "c",&error);
                CHECK(other && xideEditorShow(app,other)==XUI_OK);
            }
        }
        CHECK(xideEditorOpen(app,p->file,&error));
        CHECK(!p->tabs || app->documents.count==24);
        p->form=xideFormViewIsDesign(app->activeDocument);
    }
    xide_document *doc=app->activeDocument;
    xui_widget view=p->form ? xideFormViewFocus(doc) : doc->editor;
    xui_code_document core=xuiCodeEditGetDocument(doc->editor);
    xui_context ui=app->context;
    int i=p->step;
    if (i==-8) {
        CHECK(!app->compilerPath || !app->disableAutomaticDiagnostics);
        p->startLength=xuiCodeDocumentGetLength(core);
        CHECK(xuiSetFocusWidget(ui,view)==XUI_OK);
        if (!p->form) {
            int at=p->startLength;
            if (p->middle) {
                int line=xuiCodeDocumentGetLineCount(core)/2+2;
                int end=0;
                CHECK(xuiCodeDocumentGetLineRange(core,line,&at,&end)==XUI_OK && at+16<end);
                at+=16; /* After the v in "        return v * 2 + ..." */
            }
            CHECK(xuiCodeSelectionGotoOffset(xuiCodeEditGetSelection(view),core,at,0)==XUI_OK);
            CHECK(xuiCodeEditEnsureCaretVisible(view)==XUI_OK);
        }
    }
    xui_rect_t rect=xuiWidgetGetWorldRect(view);
    int x=rect.fX+20,y=rect.fY+18;
    const char *phase="idle";
    int priority=p->queued ? GetThreadPriority(GetCurrentThread()) : 0;
    double start=nowMs(p);
    if (i>=0 && i<2*SAMPLES) {
        if (p->form) {
            x+=((i/2)%10)*50;
            y+=((i/2)/10)*30;
            CHECK(xuiHitTest(ui,x,y,0)==view);
            if (!(i%2)) {
                phase="select";
                CHECK(xuiInputPointerDown(ui,x,y,XUI_POINTER_BUTTON_LEFT,XUI_POINTER_BUTTON_LEFT)==XUI_OK);
            } else {
                phase="release";
                CHECK(xuiInputPointerUp(ui,x,y,XUI_POINTER_BUTTON_LEFT,0)==XUI_OK);
            }
        } else if (p->continuous ? i<SAMPLES : !(i%2)) {
            phase="type";
            if(p->queued)CHECK(postInput(XGE_EVENT_TEXT,0,0));
            else CHECK(xuiInputText(ui,'x')==XUI_OK);
        } else {
            phase="delete";
            if(p->queued)CHECK(postInput(XGE_EVENT_KEY_DOWN,0,0) && postInput(XGE_EVENT_KEY_UP,0,0));
            else CHECK(xuiInputKeyDown(ui,XUI_KEY_BACKSPACE,0)==XUI_OK && xuiInputKeyUp(ui,XUI_KEY_BACKSPACE,0)==XUI_OK);
        }
    } else if (i>=2*SAMPLES && i<=3*SAMPLES+1) {
        int j=i-2*SAMPLES;
        if (p->form) {
            if (!j) {
                phase="begin";
                CHECK(xuiInputPointerDown(ui,x,y,XUI_POINTER_BUTTON_LEFT,XUI_POINTER_BUTTON_LEFT)==XUI_OK);
            } else if (j<=SAMPLES) {
                phase="drag";
                CHECK(xuiInputPointerMove(ui,x+j*(p->fine ? 1 : 8),y+8,XUI_POINTER_BUTTON_LEFT)==XUI_OK);
            } else {
                phase="drop";
                CHECK(xuiInputPointerUp(ui,x+SAMPLES*(p->fine ? 1 : 8),y+8,XUI_POINTER_BUTTON_LEFT,0)==XUI_OK);
            }
        } else if (j<SAMPLES) {
            phase="wheel";
            if (!j) CHECK(xuiCodeEditGetScroll(view,NULL,&p->scrollStart)==XUI_OK);
            if(p->queued)CHECK(postInput(XGE_EVENT_MOUSE_WHEEL,rect.fX+180,rect.fY+90));
            else CHECK(xuiInputPointerWheel(ui,rect.fX+180,rect.fY+90,0,1,0)==XUI_OK);
        }
    }
    if(!p->queued)CHECK(xuiDispatchPendingEvents(ui)==XUI_OK);
    else if(i>=0 && i<3*SAMPLES)CHECK(xgeInputEventPendingCount()>0);
    double dispatched=nowMs(p);
    CHECK(xideAppFrame(app)==XGE_OK && !app->frameError);
    double end=nowMs(p);
    if(p->queued)CHECK(GetThreadPriority(GetCurrentThread())==priority && xgeInputEventPendingCount()==0);
    if(p->verify && i>=0) CHECK(compareFrame(p));
    if (i>=0) printf("%s %d %.4f %.4f %.4f\n",phase,i,dispatched-start,end-dispatched,end-start);
    if (i>=0 && i<2*SAMPLES && !p->form) {
        int extra=p->continuous ? (i<SAMPLES ? i+1 : 2*SAMPLES-i-1) : 1-i%2;
        CHECK(xuiCodeDocumentGetLength(core)==p->startLength+extra);
        CHECK(!!doc->dirty==!!extra);
    }
    if (++p->step==3*SAMPLES+12) {
        if (p->form) {
            CHECK(doc->dirty);
            xui_widget root=xuiWidgetGetFirstChild(xuiWidgetGetParent(view));
            xui_rect_t moved=xuiWidgetGetRect(xuiWidgetGetFirstChild(root));
            CHECK(moved.fX==4+SAMPLES*(p->fine ? 1 : 8) && moved.fY==12);
        } else {
            float scroll=0;
            CHECK(xuiCodeEditGetScroll(view,NULL,&scroll)==XUI_OK && scroll<p->scrollStart);
            if (app->compilerPath) {
                const char *message=xideLanguageViewMessage(app);
                fprintf(stderr,"Automatic diagnostics enabled, status: %s\n",message ? message : "");
            }
        }
        p->done=1;
        xgeQuit();
    }
    return XGE_OK;
}

int main(int argc,char **argv)
{
    int queued=argc>=5 && !strncmp(argv[4],"queued-",7);
    const char* mode=argc>=5 ? argv[4]+(queued ? 7 : 0) : "";
    int continuous=queued && !strncmp(mode,"continuous-",11);
    if(continuous)mode+=11;
    int tabs=!strcmp(mode,"tabs"),fine=!queued && !strcmp(mode,"fine");
    if (argc<4 || argc>6 || (argc>=5 && !tabs && !fine && strcmp(mode,"middle"))) return 2;
    probe p={.file=argv[1],.step=-8,.middle=argc>=5,.tabs=tabs,.queued=queued,
        .continuous=continuous,.fine=fine,.verify=getenv("XIDE_PROBE_PIXELS")!=NULL};
    p.app.hidden=1;
    p.app.noSession=1;
    p.app.dpiOverride=1;
    p.app.disableAutomaticDiagnostics=argc!=6;
    if (argc==6) p.app.compilerPath=argv[5];
    p.app.settingsPath=argv[2];
    p.app.diagnosticRoot=argv[3];
    QueryPerformanceFrequency(&p.frequency);
    xge_desc_t desc={.iWidth=1600,.iHeight=900,.sTitle="IDE interaction probe",
        .iFlags=XGE_INIT_WINDOW,.iRunMode=XGE_RUN_GAME_LOOP};
    int result=xgeInit(&desc);
    if (result==XGE_OK) result=xgeRun(tick,&p);
    if(p.reference)p.app.proxy.surfaceDestroy(&p.app.proxy,p.reference);
    free(p.pixels);
    xideAppDestroy(&p.app);
    xgeUnit();
    return result==XGE_OK && p.done ? 0 : 1;
}
