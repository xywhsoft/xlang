/* Owned text and retained paint in the XGE test recorder. */
#include "test/cases/foreign_xge3_package_native_sequence.h"
#include "tests/xui/xui_test_recorder.h"
#include <assert.h>
#include <string.h>
typedef struct Paint { xui_font font; } Paint;
static unsigned shapes,shapeDrops;
static xui_test_recorder_t recording;
static int metrics(xui_test_hooks hooks,xui_font font,xui_font_metrics_t* out)
{ (void)hooks;assert(font);*out=(xui_font_metrics_t){.fSize=16,.fAscent=12,.fDescent=4,.fLineHeight=16};return XUI_OK; }
static int measure(xui_test_hooks hooks,const xui_text_item_t* item,xui_vec2_t* out)
{ (void)hooks;*out=(xui_vec2_t){item->iTextSize*8,16};return XUI_OK; }
static bool paintReady(const void* raw) { return raw!=NULL; }
static bool paintTrace(const void* raw,xrtownershipvisitor visit,void* user)
{ return visit(xuiFontOwnership(((const Paint*)raw)->font),user); }
static int paintDrop(void* raw)
{ Paint* paint=raw;++shapeDrops;int status=xuiFontReleaseChecked(paint->font);xrtFree(paint);return status; }
static const xui_text_paint_ownership_v1_t paintOps={sizeof(paintOps),XUI_TEXT_PAINT_OWNERSHIP_V1_TAG,paintReady,paintTrace,paintDrop};
static int shape(xui_test_hooks hooks,const xui_text_item_t* item,xui_text_shape_t* out)
{
 (void)hooks;assert(item && item->iTextSize>=0);
 bool empty=item->iTextSize==0;
 if(!empty)assert(item->iTextSize==4 && !memcmp(item->sText,"a\0bc",4));
 *out=(xui_text_shape_t){.iSize=sizeof(*out),.iTextSize=item->iTextSize,.iFlags=item->iFlags,
  .iClusterCount=empty ? 0:2,.iCaretCount=empty ? 0:2,.fWidth=empty ? 0:32,.fHeight=16,.fLineHeight=16};
 if(!empty){
  out->pClusters=xrtCalloc(2,sizeof(*out->pClusters));if(!out->pClusters)return XUI_ERROR_OUT_OF_MEMORY;
  out->pCarets=xrtCalloc(2,sizeof(*out->pCarets));if(!out->pCarets){xuiTextShapeFree(out);return XUI_ERROR_OUT_OF_MEMORY;}
  for(int i=0;i<2;++i){
   out->pClusters[i]=(xui_text_cluster_t){.iSize=sizeof(xui_text_cluster_t),.iTextStart=i*2,.iTextEnd=i*2+2,.fAdvance=16};
   out->pCarets[i]=(xui_text_caret_t){.iSize=sizeof(xui_text_caret_t),.iTextOffset=i*2+1,.fAdvance=8};
  }
 }
 Paint* paint=xrtMalloc(sizeof(*paint));if(!paint){xuiTextShapeFree(out);return XUI_ERROR_OUT_OF_MEMORY;}
 int status=xuiFontAddRef(item->pFont);if(status!=XUI_OK){xrtFree(paint);xuiTextShapeFree(out);return status;}
 paint->font=item->pFont;out->pPaint=paint;out->pPaintOwnership=&paintOps;++shapes;return XUI_OK;
}
int sequence_cpu_context(xui_context* out)
{
 xuiTestRecorderInit(&recording);
 recording.hooks.fontGetMetrics=metrics;
 recording.hooks.textMeasure=measure;
 recording.hooks.textShape=shape;
 xui_context_desc_t desc={.iSize=sizeof(desc),.iSystemFontPolicy=XUI_SYSTEM_FONT_DISABLED};
 return xuiTestCreate(&recording.hooks,&desc,out);
}
int sequence_cpu_font(xui_context context,xui_font* output)
{
 xui_test_hooks hooks=xuiTestContextHooks(context);
 assert(hooks);
 return hooks->fontLoadMemory(hooks,output,"cpu",3,16,0);
}
int sequence_cpu_shape_drops(void) { return (int)shapeDrops; }
int sequence_cpu_font_drops(void) { return (int)recording.iFontDestroyCount; }
void sequence_cpu_no_alloc(void) { assert(xrtMemDebugFailAfter(0)); }
int sequence_cpu_reset_alloc(void) { bool hit=xrtMemDebugFailTriggered();assert(xrtMemDebugFailAfter(-1));return hit; }
int sequence_cpu_verify(void) { return shapes==2 && shapeDrops==2 && recording.iFontDestroyCount==1 && !recording.hooks.group && !xl6ForeignViewPendingV1(0); }
