/* Test-only entry points for recording handles used by the language fixtures.
 * XUI's internal calls use the native test suite's GNU ld --wrap hooks.
 * The public API and the XGE payload checks live in a single object, so
 * unrecorded calls still go directly to the original definitions. */
#include "tests/xui/xui_test_recorder.h"

extern int original_xuiContextXgeCreateSurfaceRGBA(xui_context ui,xui_surface* output,int w,int h,const void* pixels,int stride,uint32_t flags);
int xuiContextXgeCreateSurfaceRGBA(xui_context ui,xui_surface* output,int w,int h,const void* pixels,int stride,uint32_t flags)
{
    xui_test_hooks hooks=xuiTestContextHooks(ui);
    if (!hooks) return original_xuiContextXgeCreateSurfaceRGBA(ui,output,w,h,pixels,stride,flags);
    return hooks->surfaceCreateRGBA(hooks,output,w,h,pixels,stride,flags);
}

extern int original_xuiContextXgeClearSurface(xui_context ui,xui_surface surface,uint32_t color);
int xuiContextXgeClearSurface(xui_context ui,xui_surface surface,uint32_t color)
{
    xui_test_hooks hooks=xuiTestContextHooks(ui);
    if (!hooks) return original_xuiContextXgeClearSurface(ui,surface,color);
    return hooks->surfaceClear(hooks,surface,color);
}

extern int original_xuiSurfaceGetDesc(xui_surface surface,xui_surface_desc_t* output);
int xuiSurfaceGetDesc(xui_surface surface,xui_surface_desc_t* output)
{
    xui_test_hooks hooks=xuiTestGroupHooks(xuiInternalSurfaceGroup(surface));
    if (!hooks) return original_xuiSurfaceGetDesc(surface,output);
    return hooks->surfaceGetDesc(hooks,surface,output);
}

extern int original_xuiSurfaceReadRGBA(xui_surface surface,void* pixels,int stride);
int xuiSurfaceReadRGBA(xui_surface surface,void* pixels,int stride)
{
    xui_test_hooks hooks=xuiTestGroupHooks(xuiInternalSurfaceGroup(surface));
    if (!hooks) return original_xuiSurfaceReadRGBA(surface,pixels,stride);
    return hooks->surfaceReadRGBA(hooks,surface,pixels,stride);
}

extern int original_xuiSurfaceUpdateRGBA(xui_surface surface,xui_rect_i_t rect,const void* pixels,int stride);
int xuiSurfaceUpdateRGBA(xui_surface surface,xui_rect_i_t rect,const void* pixels,int stride)
{
    xui_test_hooks hooks=xuiTestGroupHooks(xuiInternalSurfaceGroup(surface));
    if (!hooks) return original_xuiSurfaceUpdateRGBA(surface,rect,pixels,stride);
    return hooks->surfaceUpdateRGBA(hooks,surface,rect,pixels,stride);
}

extern int original_xuiFontLoadMemory(xui_context ui,xui_font* output,const void* pixels,int size,float height,uint32_t flags);
int xuiFontLoadMemory(xui_context ui,xui_font* output,const void* pixels,int size,float height,uint32_t flags)
{
    xui_test_hooks hooks=xuiTestContextHooks(ui);
    if (!hooks) return original_xuiFontLoadMemory(ui,output,pixels,size,height,flags);
    return hooks->fontLoadMemory(hooks,output,pixels,size,height,flags);
}

extern int original_xuiFontLoadSystem(xui_context ui,xui_font* output,const xui_system_font_desc_t* desc);
int xuiFontLoadSystem(xui_context ui,xui_font* output,const xui_system_font_desc_t* desc)
{
    xui_test_hooks hooks=xuiTestContextHooks(ui);
    if (!hooks) return original_xuiFontLoadSystem(ui,output,desc);
    return hooks->fontLoadSystem(hooks,output,desc);
}

extern int original_xuiFontGetMetrics(xui_font font,xui_font_metrics_t* metrics);
int xuiFontGetMetrics(xui_font font,xui_font_metrics_t* metrics)
{
    xui_test_hooks hooks=xuiTestGroupHooks(xuiInternalFontGroup(font));
    if (!hooks) return original_xuiFontGetMetrics(font,metrics);
    return hooks->fontGetMetrics(hooks,font,metrics);
}

extern int original_xuiDrawBegin(xui_surface target,xui_draw_context* output);
int xuiDrawBegin(xui_surface target,xui_draw_context* output)
{
    xui_test_hooks hooks=xuiTestGroupHooks(xuiInternalSurfaceGroup(target));
    if (!hooks) return original_xuiDrawBegin(target,output);
    return hooks->drawBegin(hooks,output,target);
}

extern int original_xuiDrawPoint(xui_draw_context draw,float x,float y,float size,uint32_t color);
int xuiDrawPoint(xui_draw_context draw,float x,float y,float size,uint32_t color)
{
    xui_test_hooks hooks=xuiTestGroupHooks(xuiInternalDrawGroup(draw));
    if (!hooks) return original_xuiDrawPoint(draw,x,y,size,color);
    return hooks->drawPoint(hooks,draw,x,y,size,color);
}

extern int original_xuiDrawRectFill(xui_draw_context draw,xui_rect_t rect,uint32_t color);
int xuiDrawRectFill(xui_draw_context draw,xui_rect_t rect,uint32_t color)
{
    xui_test_hooks hooks=xuiTestGroupHooks(xuiInternalDrawGroup(draw));
    if (!hooks) return original_xuiDrawRectFill(draw,rect,color);
    return hooks->drawRectFill(hooks,draw,rect,color);
}
