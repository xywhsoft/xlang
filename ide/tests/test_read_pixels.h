#pragma once
#include "xui.h"

static inline int readTestPixels(xui_surface target,void *pixels,int stride,int *width,int *height)
{
    xui_surface_read_extent_t extent={0};
    int result=xuiSurfaceReadPixels(target,pixels,stride,&extent);
    if (result==XUI_OK) {
        *width=extent.iWidth;
        *height=extent.iHeight;
    }
    return result;
}
