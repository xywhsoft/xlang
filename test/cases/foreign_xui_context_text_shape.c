#include "test/cases/foreign_xui_context_text_shape.h"
#include "test/cases/foreign_xui_render_backend.c"

int fixtureShapeContextResources(xui_context* output)
{
    return fixtureRenderResources(output);
}

int fixtureShapeContextOtherResources(xui_context* output)
{
    return fixtureRenderSecondaryResources(output);
}

void fixtureShapeContextCompare(xui_context context, xui_font font)
{
    static const char content[] = "a\0\xe6\x96\x87";
    const xui_text_item_t item = {
        .iSize = sizeof(item), .pFont = font, .sText = content,
        .iTextSize = sizeof(content) - 1, .iFlags = 11
    };
    xui_text_shape_t raw = {0};
    const xui_text_shape_t* owned = NULL;
    assert(xuiTextShape(context, &item, &raw) == XUI_OK);
    assert(xuiContextTextShapeCreateOwned(context, &item, &owned) == XUI_OK);
    assert(raw.iTextSize == owned->iTextSize && raw.fWidth == owned->fWidth);
    assert(raw.iClusterCount == 3 && raw.iClusterCount == owned->iClusterCount);
    for (int index = 0; index < raw.iClusterCount; ++index) {
        assert(raw.pClusters[index].iTextStart == owned->pClusters[index].iTextStart);
        assert(raw.pClusters[index].iTextEnd == owned->pClusters[index].iTextEnd);
    }
    assert(xuiTextShapeFreeChecked(&raw) == XUI_OK);
    assert(xuiTextShapeReleaseChecked(owned) == XUI_OK);
}
