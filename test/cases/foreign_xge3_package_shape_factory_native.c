/* Owned text and retained paint in the XGE test recorder. */
#include "test/cases/foreign_xge3_package_shape_factory.h"
#include <__xl_runtime/xl6_foreign_view.h>
#include "tests/xui/xui_test_recorder.h"
#include <assert.h>
#include <string.h>
typedef struct Paint {xui_font font;} Paint;
static bool paintReady,armed;
static int partialStatus;
static unsigned shapes,paintDrops;
static xui_test_recorder_t recording;
static int fontMetrics(xui_test_hooks hooks,xui_font font,xui_font_metrics_t* output)
{(void)hooks;assert(font);*output=(xui_font_metrics_t){.fSize=16,.fAscent=12,.fDescent=4,.fLineHeight=16};return XUI_OK;}
static int measure(xui_test_hooks hooks,const xui_text_item_t* item,xui_vec2_t* output)
{(void)hooks;*output=(xui_vec2_t){item->iTextSize*8,16};return XUI_OK;}
static bool readyPaint(const void* raw){(void)raw;return paintReady;}
static bool tracePaint(const void* raw,xrtownershipvisitor visit,void* user)
{return visit(xuiFontOwnership(((const Paint*)raw)->font),user);}
static int dropPaint(void* raw)
{Paint* paint=raw;++paintDrops;int status=xuiFontReleaseChecked(paint->font);xrtFree(paint);return status;}
static const xui_text_paint_ownership_v1_t paintOps={sizeof(paintOps),XUI_TEXT_PAINT_OWNERSHIP_V1_TAG,readyPaint,tracePaint,dropPaint};
static int shapeText(xui_test_hooks hooks,const xui_text_item_t* item,xui_text_shape_t* output)
{
 (void)hooks;assert(armed && item->iTextSize==3 && !memcmp(item->sText,"a\0b",3));
 *output=(xui_text_shape_t){.iSize=sizeof(*output),.iTextSize=3,.iFlags=item->iFlags,.iClusterCount=3,.fLineHeight=16,.fWidth=24,.fHeight=16};
 output->pClusters=xrtCalloc(3,sizeof(*output->pClusters));if(!output->pClusters)return XUI_ERROR_OUT_OF_MEMORY;
 Paint* paint=xrtMalloc(sizeof(*paint));if(!paint){xuiTextShapeFree(output);return XUI_ERROR_OUT_OF_MEMORY;}
 int result=xuiFontAddRef(item->pFont);if(result!=XUI_OK){xrtFree(paint);xuiTextShapeFree(output);return result;}
 paint->font=item->pFont;output->pPaint=paint;output->pPaintOwnership=&paintOps;++shapes;
 /* Native already allocated the actual result and all its payload here.
  * Any subsequent language root allocation would now fail. */
 assert(xrtMemDebugFailAfter(0));armed=false;return partialStatus;
}
int shape_cpu_context(xui_context* out)
{
 xuiTestRecorderInit(&recording);
 recording.hooks.fontGetMetrics=fontMetrics;
 recording.hooks.textMeasure=measure;
 recording.hooks.textShape=shapeText;
 xui_context_desc_t desc={.iSize=sizeof(desc),.iSystemFontPolicy=XUI_SYSTEM_FONT_DISABLED};
 return xuiTestCreate(&recording.hooks,&desc,out);
}
int shape_cpu_font(xui_context context,xui_font* output)
{
 xui_test_hooks hooks=xuiTestContextHooks(context);
 assert(hooks);
 return hooks->fontLoadMemory(hooks,output,"cpu",3,16,0);
}
int shape_cpu_retained(void) { return !paintReady && shapes==paintDrops+1; }
void shape_cpu_arm(int partial)
{assert(!armed);partialStatus=partial ? XUI_ERROR_BACKEND_FAILED:XUI_OK;paintReady=false;armed=true;}
int shape_cpu_observed(void){return (int)shapes;}
int shape_cpu_clear_oom(void)
{bool triggered=xrtMemDebugFailTriggered();xrtMemDebugFailClear();return triggered;}
void shape_cpu_ready(void){paintReady=true;}
int shape_cpu_finish(void)
{assert(xl6ForeignViewDrainV1() && !xl6ForeignViewPendingV1(0));return paintDrops==shapes ? XUI_OK:XUI_ERROR_INVALID_STATE;}
int shape_cpu_verify(void)
{return shapes==2 && paintDrops==2 && recording.iFontDestroyCount==1 && !recording.hooks.group && !xl6ForeignViewPendingV1(0);}
