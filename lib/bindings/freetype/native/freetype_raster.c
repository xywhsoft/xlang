#include "../include/freetype_raster_abi.h"

#include <limits.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

static FT_Error set_target(FT_Bitmap *target, xl_ft_raster_layout layout, void *pixels)
{
    if (layout.width < 0 || layout.rows < 0 || layout.pitch == INT_MIN) return FT_Err_Invalid_Argument;

    FT_Int row_bytes = layout.width;
    switch (layout.pixelMode) {
        case FT_PIXEL_MODE_MONO:
            row_bytes = layout.width / 8 + (layout.width % 8 != 0);
            break;
        case FT_PIXEL_MODE_GRAY:
        case FT_PIXEL_MODE_LCD:
        case FT_PIXEL_MODE_LCD_V:
            break;
        default:
            return FT_Err_Invalid_Argument;
    }

    FT_Int stride = layout.pitch < 0 ? -layout.pitch : layout.pitch;
    if (layout.rowBytes != row_bytes || layout.stride != stride || stride < row_bytes) {
        return FT_Err_Invalid_Argument;
    }
    if (layout.width && layout.rows) {
        if (!pixels) return FT_Err_Invalid_Argument;
        // The packaged rasterizers use signed int row offsets and dimensions.
        if (layout.rows - 1 > INT_MAX / stride || layout.width - 1 > INT_MAX - (layout.rows - 1)) {
            return FT_Err_Array_Too_Large;
        }
    }

    target->width = (FT_UInt)layout.width;
    target->rows = (FT_UInt)layout.rows;
    target->pitch = layout.pitch;
    target->buffer = pixels;
    target->pixel_mode = (FT_Byte)layout.pixelMode;
    target->num_grays = layout.pixelMode == FT_PIXEL_MODE_MONO ? 2 : 256;

    // FT_Outline_Render rejects outlines beyond 0x1000000 in 26.6 coordinates.
    // Limit larger targets to the drawable pixels while keeping the caller's origin.
    const FT_UInt raster_extent = 0x1000000L / 64;
    if (target->width > raster_extent) target->width = raster_extent;
    if (target->rows > raster_extent) {
        if (target->buffer && target->pitch > 0) {
            target->buffer += (size_t)(target->rows - raster_extent) * stride;
        }
        target->rows = raster_extent;
    }
    return FT_Err_Ok;
}

API FT_Error xl_ft_outline_get_bitmap(FT_Glyph glyph, xl_ft_raster_layout layout, void *pixels)
{
    FT_Outline *outline = xl_ft_outline(glyph);
    if (!outline) return FT_Err_Invalid_Glyph_Format;
    FT_Bitmap target = {0};
    FT_Error status = set_target(&target, layout, pixels);
    if (status) return status;
    return FT_Outline_Get_Bitmap(glyph->library, outline, &target);
}

API FT_Error xl_ft_outline_render_bitmap(FT_Glyph glyph, xl_ft_raster_layout layout, void *pixels, FT_Int flags)
{
    FT_Outline *outline = xl_ft_outline(glyph);
    if (!outline) return FT_Err_Invalid_Glyph_Format;
    int antialias = (flags & FT_RASTER_FLAG_AA) != 0;
    int monochrome = layout.pixelMode == FT_PIXEL_MODE_MONO;
    if ((flags & ~(FT_RASTER_FLAG_AA | FT_RASTER_FLAG_CLIP)) || antialias == monochrome) {
        return FT_Err_Invalid_Argument;
    }
    FT_Bitmap target = {0};
    FT_Error status = set_target(&target, layout, pixels);
    if (status) return status;
    FT_Raster_Params params = {0};
    params.target = &target;
    params.flags = flags;
    return FT_Outline_Render(glyph->library, outline, &params);
}

struct span_visitor {
    xl_ft_span_visitor visit;
    void *user;
};

static void render_spans(int y, int count, const FT_Span *spans, void *context)
{
    const struct span_visitor *visitor = context;
    visitor->visit(y, spans, count, visitor->user);
}

static FT_Pos pixel_floor(FT_Pos value) { return value / 64 - (value % 64 < 0); }
static FT_Pos pixel_ceil(FT_Pos value) { return value / 64 + (value % 64 > 0); }

static FT_BBox intersect_clip(const FT_Outline *outline, const FT_BBox *clip)
{
    FT_BBox box;
    FT_Outline_Get_CBox(outline, &box);
    box.xMin = pixel_floor(box.xMin);
    box.yMin = pixel_floor(box.yMin);
    box.xMax = pixel_ceil(box.xMax);
    box.yMax = pixel_ceil(box.yMax);
    if (clip->xMin > box.xMin) box.xMin = clip->xMin;
    if (clip->yMin > box.yMin) box.yMin = clip->yMin;
    if (clip->xMax < box.xMax) box.xMax = clip->xMax;
    if (clip->yMax < box.yMax) box.yMax = clip->yMax;
    return box;
}

API FT_Error xl_ft_outline_render_spans(FT_Glyph glyph, const FT_BBox *clip, FT_Int use_clip,
                                        xl_ft_span_visitor visit, void *user)
{
    FT_Outline *outline = xl_ft_outline(glyph);
    if (!outline) return FT_Err_Invalid_Glyph_Format;
    if (!visit || (use_clip && !clip)) return FT_Err_Invalid_Argument;

    struct span_visitor visitor = {visit, user};
    FT_Raster_Params params = {0};
    params.flags = FT_RASTER_FLAG_AA | FT_RASTER_FLAG_DIRECT;
    params.gray_spans = render_spans;
    params.user = &visitor;
    if (use_clip) {
        params.flags |= FT_RASTER_FLAG_CLIP;
        params.clip_box = intersect_clip(outline, clip);
    }
    return FT_Outline_Render(glyph->library, outline, &params);
}
