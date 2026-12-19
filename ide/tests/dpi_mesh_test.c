#include "xge.h"
#include "xui.h"
#include <stdio.h>
#include <string.h>

#define CHECK(e) do { if(!(e)) { fprintf(stderr,"dpi_mesh_test:%d: %s\n",__LINE__,#e); return 1; } } while(0)

int main(void)
{
    xge_desc_t desc={.iWidth=80,.iHeight=80,.iRunMode=XGE_RUN_MANUAL,.iFlags=XGE_INIT_OFFSCREEN};
    xge_graphics_context graphics=NULL;
    CHECK(xgeInit(&desc)==XGE_OK);
    CHECK(xgeGraphicsContextCreateOffscreenOwned(&graphics,80,80,NULL)==XGE_OK);
    xui_context ui=NULL;
    CHECK(xuiCreate(&ui)==XUI_OK && xgeBegin()==XGE_OK);
    const float scales[]={1,1.25f,2};
    const uint32_t indices[]={0,1,2,0,2,3};
    const xui_mesh_vertex_t original[]={{4,4,0xff0000ff},{20,4,0xff0000ff},
        {20,20,0xff0000ff},{4,20,0xff0000ff}};
    xui_mesh_vertex_t vertices[512]={0};
    memcpy(vertices,original,sizeof(original));
    for (int i=0;i<3;++i) {
        CHECK(xuiSetRenderScale(ui,scales[i])==XUI_OK);
        xui_surface target=NULL;
        xui_surface_desc_t spec={.iWidth=32,.iHeight=32,.iFlags=XUI_SURFACE_USAGE_TARGET};
        CHECK(xuiSurfaceCreate(ui,&target,&spec)==XUI_OK);
        for (int count=4;count<=512;count*=128) {
            xui_draw_context draw=NULL;
            CHECK(xuiSurfaceClear(target,0)==XUI_OK);
            CHECK(xuiDrawBegin(target,&draw)==XUI_OK);
            CHECK(xuiDrawMeshTriangles(draw,vertices,count,indices,6,0)==XUI_OK);
            CHECK(xuiDrawReleaseChecked(draw)==XUI_OK);
            CHECK(!memcmp(vertices,original,sizeof(original)));
            unsigned char pixels[64][64][4];
            xui_surface_read_extent_t extent={0};
            CHECK(xuiSurfaceReadPixels(target,pixels,sizeof(pixels[0]),&extent)==XUI_OK);
            CHECK(extent.iWidth==32*scales[i] && extent.iHeight==extent.iWidth);
            int left=(int)(4*scales[i]),right=(int)(20*scales[i]);
            for (int x=0;x<extent.iWidth;++x) {
                CHECK(pixels[10][x][0]==(x>=left && x<right ? 255 : 0));
            }
        }
        CHECK(xuiSurfaceReleaseChecked(target)==XUI_OK);
    }
    CHECK(xuiDestroyChecked(ui)==XUI_OK && xgeEnd()==XGE_OK);
    CHECK(xgeGraphicsContextReleaseChecked(graphics)==XGE_OK && xgeUnitChecked()==XGE_OK);
    puts("DPI mesh preserves inputs and physical bounds");
    return 0;
}
