#include "xui.h"
#include "xge.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(v) do { if(!(v)) { fprintf(stderr,"dpi_text_paint_test:%d: %s\n",__LINE__,#v);return 1; } } while(0)
typedef struct attempt { xui_text_shape_t* shape;int status; } attempt;
static DWORD WINAPI foreignThread(void* data)
{ attempt* a=data;a->status=xuiTextShapeFreeChecked(a->shape);return 0; }
int main(int argc,char** argv)
{
    CHECK(argc==1 || argc==2);
    char path[MAX_PATH+40];
    UINT size=GetWindowsDirectoryA(path,MAX_PATH);
    CHECK(size && size<MAX_PATH);
    strcat(path,"/Fonts/segoeui.ttf");
    xge_desc_t desc={.iWidth=100,.iHeight=40,.iRunMode=XGE_RUN_MANUAL,.iFlags=XGE_INIT_OFFSCREEN};
    xge_graphics_context graphics=NULL;
    CHECK(xgeInit(&desc)==XGE_OK);
    CHECK(xgeGraphicsContextCreateOffscreenOwned(&graphics,100,40,NULL)==XGE_OK);
    const float scales[]={1,1.25f,2};
    for(size_t i=0;i<3;++i) {
        xui_context ui=NULL;
        xui_font font=NULL;
        CHECK(xuiCreate(&ui)==XUI_OK && xuiSetRenderScale(ui,scales[i])==XUI_OK);
        CHECK(xuiContextXgeLoadFont(ui,&font,argc==2 ? argv[1]:path,14,0)==XUI_OK);
        xui_text_item_t item={.iSize=sizeof(item),.pFont=font,.sText="office 中文",.iTextSize=-1,
            .iFlags=XUI_TEXT_SHAPE_DEFAULT|XUI_TEXT_SHAPE_RETAIN_PAINT};
        xui_text_shape_t logical={.iSize=sizeof(logical)};
        CHECK(xuiTextShape(ui,&item,&logical)==XUI_OK && logical.pPaint);
        CHECK(logical.pPaintOwnership && logical.pPaintOwnership->DropReady(logical.pPaint));
        void* paint=logical.pPaint;
        attempt at={&logical,XUI_OK};
        HANDLE thread=CreateThread(NULL,0,foreignThread,&at,0,NULL);
        CHECK(thread && WaitForSingleObject(thread,10000)==WAIT_OBJECT_0);
        CloseHandle(thread);
        CHECK(at.status!=XUI_OK && logical.pPaint==paint);
        CHECK(xuiFontReleaseChecked(font)==XUI_OK);
        CHECK(xuiDestroyChecked(ui)==XUI_OK);
        CHECK(xuiTextShapeFreeChecked(&logical)==XUI_OK && !logical.pPaint);
        CHECK(!logical.pClusters && !logical.pCarets && !xrtGetError());
    }
    CHECK(xgeGraphicsContextReleaseChecked(graphics)==XGE_OK);
    CHECK(xgeUnitChecked()==XGE_OK);
    puts("DPI retained text ownership, thread affinity and cleanup passed");
    return 0;
}
