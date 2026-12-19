/* White-box fixtures use the XGE test build with GNU ld recording.
 * Native contexts and handles keep their real resource-group lifetimes. */
#include "test/cases/foreign_xui_render_backend.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "tests/xui/xui_test_recorder.h"

static xui_test_recorder_t backend, secondary;
static size_t references=1;
static char observed[64][256];static unsigned observedCount;
static void observe(const xui_text_item_t* item)
{
    if(!item || !item->sText || observedCount>=64)return;
    size_t size=item->iTextSize<0 ? strlen(item->sText):(size_t)item->iTextSize;
    if(size>=256)size=255;
    memcpy(observed[observedCount],item->sText,size);observed[observedCount++][size]=0;
}

static xui_draw_text_proc originalText;
static xui_draw_text_spans_proc originalSpans;
static xui_text_draw_proc originalSurfaceText;
static int recordText(xui_test_hooks hooks,xui_draw_context draw,const xui_text_item_t* item,
    xui_rect_t rect,uint32_t color,uint32_t flags)
{
    observe(item);
    return originalText(hooks,draw,item,rect,color,flags);
}
static int recordSpans(xui_test_hooks hooks,xui_draw_context draw,const xui_text_item_t* item,
    xui_rect_t rect,uint32_t color,uint32_t flags,const xui_text_paint_span_t* spans,int count)
{
    observe(item);
    return originalSpans(hooks,draw,item,rect,color,flags,spans,count);
}
static int recordSurfaceText(xui_test_hooks hooks,xui_surface target,const xui_text_item_t* item,
    xui_rect_t rect,uint32_t color,uint32_t flags)
{
    observe(item);
    return originalSurfaceText(hooks,target,item,rect,color,flags);
}

static bool hold(const void* raw){assert(raw==&references);++references;return true;}
static bool drop(const void* raw){assert(raw==&references && references>1);--references;return true;}
static bool count(const void* raw,size_t* output){assert(raw==&references);*output=references;return true;}
static bool trace(const void* raw,xrtownershipvisitor visit,void* user)
{assert(raw==&references);(void)visit;(void)user;return true;}
static const xrtownershipops operations={count,trace};
static int createRecordedContext(xui_test_recorder_t* state,xui_context* output)
{
    assert(!state->hooks.group);
    xuiTestRecorderInit(state);
    originalText=state->hooks.drawText;
    originalSpans=state->hooks.drawTextSpans;
    originalSurfaceText=state->hooks.textDraw;
    state->hooks.drawText=recordText;
    if(originalSpans)state->hooks.drawTextSpans=recordSpans;
    state->hooks.textDraw=recordSurfaceText;
    xui_context_desc_t desc={0};
    desc.iSize=sizeof(desc);
    desc.iSystemFontPolicy=XUI_SYSTEM_FONT_DISABLED;
    return xuiTestCreate(&state->hooks,&desc,output);
}
int fixtureRenderResources(xui_context* output)
{
    assert(fixtureRenderBalanced());
    fixtureRenderResetText();
    return createRecordedContext(&backend,output);
}
int fixtureRenderSecondaryResources(xui_context* output)
{
    assert(backend.hooks.group);
    return createRecordedContext(&secondary,output);
}
int fixtureRenderFont(xui_context context,xui_font* output)
{
    xui_test_hooks hooks=xuiTestContextHooks(context);
    assert(hooks);
    return hooks->fontLoadMemory(hooks,output,"cpu",3,16,0);
}
int fixtureRenderSurface(xui_context context,xui_surface* output)
{
    xui_test_hooks hooks=xuiTestContextHooks(context);
    assert(hooks);
    return hooks->surfaceCreateRGBA(hooks,output,640,480,NULL,0,XUI_SURFACE_USAGE_TARGET);
}
int fixtureRenderBalanced(void)
{
    return references==1 && !backend.hooks.group && !secondary.hooks.group;
}
int fixtureRenderSawText(const char* text)
{for(unsigned i=0;i<observedCount;++i)if(!strcmp(observed[i],text))return 1;return 0;}
void fixtureRenderResetText(void){observedCount=0;}
void fixtureRenderBudget(int allowance)
{
    if(allowance<0)xrtMemDebugFailClear();
    else {assert(xrtMemDebugEnabled() || xrtMemDebugEnable(true));assert(xrtMemDebugFailAfter(allowance));}
}
static xstrview nativeText(xui_widget widget,xui_icon icon,void* user)
{
    (void)widget;(void)icon;(void)user;char* text=xrtMalloc(6);
    if(!text){xrtSetErrorKind(XERR_MEMORY);return (xstrview){0};}
    memcpy(text,"owned",6);return (xstrview){text,5};
}
int fixtureRenderNativeFormatter(xui_widget picker)
{
    const xui_callback_owner_t owner={{&references,&operations},hold,drop};
    return xuiIconPickerSetFormatterOwned(picker,nativeText,NULL,&owner);
}
static xmemdebugsnapshot heapBefore;
void fixtureRenderHeapBegin(void)
{assert(xrtMemDebugEnabled() || xrtMemDebugEnable(true));xrtMemDebugSnapshot(&heapBefore);}
void fixtureRenderHeapResult(int native)
{
    xmemdebugsnapshot now;xrtMemDebugSnapshot(&now);
    printf("Formatter frame heap %s: alloc=%llu free=%llu realloc=%llu\n",native?"native":"language",
        (unsigned long long)(now.AllocCount-heapBefore.AllocCount),
        (unsigned long long)(now.FreeCount-heapBefore.FreeCount),
        (unsigned long long)(now.ReallocCount-heapBefore.ReallocCount));
}
